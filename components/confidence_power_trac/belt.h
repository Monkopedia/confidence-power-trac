// Decides what the belt should be doing. No ESP dependencies, so test/ can run it on a PC.
#pragma once

#include <algorithm>
#include <cstdint>

#include "protocol.h"

namespace confidence_power_trac {

constexpr uint8_t MIN_SPEED = 10;  // 1.0 km/h, the slowest the display offers

constexpr uint32_t SLOWER_STEP_MS = 100;  // 1 km/h per second, measured from the Stop button
constexpr uint32_t FASTER_STEP_MS = 200;  // 0.5 km/h per second, our choice: the display's rate wasn't captured

// Only start() can leave STOPPED, so a reboot, an update or a lost connection can't move the belt.
class Belt {
 public:
  explicit Belt(uint8_t max_speed) : max_speed_(max_speed) {}

  void start(uint32_t now) {
    if (this->state_ != State::STOPPED)
      return;
    this->state_ = State::RUNNING;
    this->speed_ = MIN_SPEED;
    this->last_step_ = now;
  }

  void stop(uint32_t now) {
    if (this->state_ != State::RUNNING)
      return;
    this->state_ = State::STOPPING;
    this->last_step_ = now;
  }

  // While stopped, this is the speed the next start works up to.
  void set_target(uint8_t speed) { this->target_ = std::clamp(speed, MIN_SPEED, this->max_speed_); }

  void tick(uint32_t now, bool magnet_on) {
    if (!magnet_on) {
      this->halt_(State::MAGNET_OFF);
      return;
    }
    if (this->state_ == State::MAGNET_OFF)
      this->state_ = State::STOPPED;

    while (this->state_ == State::RUNNING || this->state_ == State::STOPPING) {
      bool slower = this->state_ == State::STOPPING || this->speed_ > this->target_;
      if (!slower && this->speed_ == this->target_) {
        this->last_step_ = now;
        return;
      }
      uint32_t step = slower ? SLOWER_STEP_MS : FASTER_STEP_MS;
      if (now - this->last_step_ < step)
        return;
      this->last_step_ += step;
      this->speed_ += slower ? -1 : 1;
      if (this->speed_ == 0)
        this->halt_(State::STOPPED);
    }
  }

  State state() const { return this->state_; }
  uint8_t speed() const { return this->speed_; }
  uint8_t target() const { return this->target_; }

 private:
  void halt_(State state) {
    this->state_ = state;
    this->speed_ = 0;
    this->target_ = MIN_SPEED;  // every start begins slow
  }

  const uint8_t max_speed_;
  State state_{State::STOPPED};
  uint8_t speed_{0};
  uint8_t target_{MIN_SPEED};
  uint32_t last_step_{0};
};

}  // namespace confidence_power_trac
