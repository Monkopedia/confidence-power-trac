#pragma once

#include <atomic>

#include <driver/rmt_tx.h>

#include "belt.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"

namespace confidence_power_trac {

// Sends frames from a task of its own, so they keep going, and a stop still ramps down, while the main loop is
// busy with an update.
class Treadmill : public esphome::Component {
 public:
  explicit Treadmill(uint8_t max_speed) : belt_(max_speed) {}

  void set_data_pin(esphome::InternalGPIOPin *pin) { this->data_pin_ = pin; }
  void set_magnet_pin(esphome::InternalGPIOPin *pin) { this->magnet_pin_ = pin; }
  void set_connection_timeout(uint32_t ms) { this->connection_timeout_ = ms; }
  template<typename F> void add_on_change_callback(F &&callback) { this->on_change_.add(std::forward<F>(callback)); }

  void start();
  void stop();
  void set_target(float kmh);

  float speed() { return this->snapshot_().speed() / 10.0f; }
  float target() { return this->snapshot_().target() / 10.0f; }
  bool magnet_on() { return this->snapshot_().state() != State::MAGNET_OFF; }
  const char *state();

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return esphome::setup_priority::HARDWARE; }

 protected:
  Belt snapshot_();
  bool read_magnet_();
  bool send_(const Frame &frame);
  void run_();

  esphome::InternalGPIOPin *data_pin_{nullptr};
  esphome::InternalGPIOPin *magnet_pin_{nullptr};
  rmt_channel_handle_t channel_{nullptr};
  rmt_encoder_handle_t encoder_{nullptr};

  esphome::Mutex mutex_;  // guards belt_
  Belt belt_;

  std::atomic<uint32_t> last_loop_{0};
  uint32_t connection_timeout_{0};
  uint32_t last_connected_{0};

  esphome::CallbackManager<void()> on_change_;
  uint32_t last_publish_{0};
  uint32_t published_{UINT32_MAX};
};

}  // namespace confidence_power_trac
