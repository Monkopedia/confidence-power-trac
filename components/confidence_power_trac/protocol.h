// What the original display sends to the motor board. No ESP dependencies, so test/ can run it on a PC.
#pragma once

#include <array>
#include <cstdint>

namespace confidence_power_trac {

enum class State : uint8_t {
  STOPPED = 0x01,
  // 0x02 has never been seen.
  RUNNING = 0x03,
  MAGNET_OFF = 0x04,
  STOPPING = 0x05,
};

using Frame = std::array<uint8_t, 6>;

// Speed is in tenths of a km/h.
inline Frame make_frame(State state, uint8_t speed) {
  // The fifth byte was 0 in every capture; its meaning is unknown.
  Frame frame{0xEB, 0x90, static_cast<uint8_t>(state), speed, 0x00, 0x00};
  for (int i = 0; i < 5; i++)
    frame[5] += frame[i];
  return frame;
}

// The line idles high. Each bit is a low pulse, whose length is the value, then a fixed high.
constexpr uint16_t LOW_0_US = 500;
constexpr uint16_t LOW_1_US = 1500;
constexpr uint16_t HIGH_US = 1500;
constexpr uint16_t GAP_US = 10000;  // extra idle between frames

struct Pulse {
  uint16_t low_us;
  uint16_t high_us;
};

using Pulses = std::array<Pulse, 48>;

// Most significant bit first. The gap is part of the last pulse, so the hardware times it too.
inline Pulses make_pulses(const Frame &frame) {
  Pulses pulses{};
  for (int i = 0; i < 48; i++) {
    bool bit = frame[i / 8] & (0x80 >> (i % 8));
    pulses[i] = {bit ? LOW_1_US : LOW_0_US, HIGH_US};
  }
  pulses[47].high_us += GAP_US;
  return pulses;
}

}  // namespace confidence_power_trac
