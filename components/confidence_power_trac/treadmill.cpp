#include "treadmill.h"

#include <cmath>

#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "esphome/components/api/api_server.h"
#include "esphome/components/network/util.h"
#include "esphome/core/log.h"

namespace confidence_power_trac {

using esphome::LockGuard;
using esphome::millis;

static const char *const TAG = "confidence_power_trac";

static constexpr uint32_t LOOP_TIMEOUT_MS = 2000;
static constexpr uint32_t PUBLISH_INTERVAL_MS = 500;
static constexpr size_t RMT_SYMBOLS = 96;  // a whole frame fits, so nothing has to be refilled halfway through

static bool home_assistant_connected() {
  return esphome::network::is_connected() && esphome::api::global_api_server != nullptr &&
         esphome::api::global_api_server->is_connected_with_state_subscription();
}

void Treadmill::start() {
  if (!home_assistant_connected()) {
    ESP_LOGW(TAG, "Not starting: Home Assistant isn't connected");
    return;
  }
  LockGuard lock(this->mutex_);
  this->belt_.start(millis());
}

void Treadmill::stop() {
  LockGuard lock(this->mutex_);
  this->belt_.stop(millis());
}

void Treadmill::set_target(float kmh) {
  if (std::isnan(kmh))
    return;
  LockGuard lock(this->mutex_);
  this->belt_.set_target(static_cast<uint8_t>(std::lround(std::clamp(kmh, 0.0f, 25.0f) * 10)));
}

Belt Treadmill::snapshot_() {
  LockGuard lock(this->mutex_);
  return this->belt_;
}

const char *Treadmill::state() {
  switch (this->snapshot_().state()) {
    case State::RUNNING:
      return "Running";
    case State::STOPPING:
      return "Stopping";
    case State::MAGNET_OFF:
      return "Magnet off";
    default:
      return "Stopped";
  }
}

void Treadmill::setup() {
  this->magnet_pin_->setup();

  bool idle = !this->data_pin_->is_inverted();
  rmt_tx_channel_config_t channel{};
  channel.gpio_num = static_cast<gpio_num_t>(this->data_pin_->get_pin());
  channel.clk_src = RMT_CLK_SRC_DEFAULT;
  channel.resolution_hz = 1000000;  // 1 us per tick
  channel.mem_block_symbols = RMT_SYMBOLS;
  channel.trans_queue_depth = 1;
  channel.flags.init_level = idle;
  rmt_copy_encoder_config_t encoder{};
  esp_err_t err = rmt_new_tx_channel(&channel, &this->channel_);
  if (err == ESP_OK)
    err = rmt_new_copy_encoder(&encoder, &this->encoder_);
  if (err == ESP_OK)
    err = rmt_enable(this->channel_);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "RMT setup failed: %s", esp_err_to_name(err));
    this->mark_failed();
    return;
  }

  this->last_loop_ = this->last_connected_ = millis();
  // Above the main loop, so a stuck main loop can't hold up the frames.
  if (xTaskCreate([](void *arg) { static_cast<Treadmill *>(arg)->run_(); }, "treadmill", 4096, this, 10, nullptr) !=
      pdPASS)
    this->mark_failed();
}

void Treadmill::run_() {
  esp_task_wdt_add(nullptr);
  while (true) {
    bool magnet_on = this->read_magnet_();
    Frame frame;
    {
      LockGuard lock(this->mutex_);
      uint32_t now = millis();
      // The main loop is where stop commands arrive. It pauses during an update and if it hangs.
      if (now - this->last_loop_ > LOOP_TIMEOUT_MS)
        this->belt_.stop(now);
      this->belt_.tick(now, magnet_on);
      frame = make_frame(this->belt_.state(), this->belt_.speed());
    }
    // If frames can't be sent, the watchdog restarts the chip.
    if (this->send_(frame)) {
      esp_task_wdt_reset();
    } else {
      vTaskDelay(pdMS_TO_TICKS(100));
    }
  }
}

// Off only if it reads off for 6 ms, so a bump doesn't stop the belt.
bool Treadmill::read_magnet_() {
  for (int i = 0; i < 4; i++) {
    if (this->magnet_pin_->digital_read())
      return true;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  return false;
}

// Returns once the frame and the gap after it have gone out.
bool Treadmill::send_(const Frame &frame) {
  bool high = !this->data_pin_->is_inverted();
  Pulses pulses = make_pulses(frame);
  rmt_symbol_word_t symbols[pulses.size()];
  for (size_t i = 0; i < pulses.size(); i++) {
    symbols[i].level0 = !high;
    symbols[i].duration0 = pulses[i].low_us;
    symbols[i].level1 = high;
    symbols[i].duration1 = pulses[i].high_us;
  }
  rmt_transmit_config_t config{};
  config.flags.eot_level = high;
  return rmt_transmit(this->channel_, this->encoder_, symbols, sizeof(symbols), &config) == ESP_OK &&
         rmt_tx_wait_all_done(this->channel_, 1000) == ESP_OK;
}

void Treadmill::loop() {
  uint32_t now = millis();
  this->last_loop_ = now;

  if (home_assistant_connected()) {
    this->last_connected_ = now;
  } else if (now - this->last_connected_ > this->connection_timeout_) {
    this->stop();
  }

  Belt belt = this->snapshot_();
  uint32_t current = static_cast<uint32_t>(belt.state()) << 16 | belt.speed() << 8 | belt.target();
  if (current != this->published_ && now - this->last_publish_ >= PUBLISH_INTERVAL_MS) {
    this->published_ = current;
    this->last_publish_ = now;
    this->on_change_.call();
  }
}

void Treadmill::dump_config() {
  ESP_LOGCONFIG(TAG, "Confidence Power Trac:");
  LOG_PIN("  Data pin: ", this->data_pin_);
  LOG_PIN("  Magnet pin: ", this->magnet_pin_);
  ESP_LOGCONFIG(TAG, "  Stops after %" PRIu32 " s without Home Assistant", this->connection_timeout_ / 1000);
}

}  // namespace confidence_power_trac
