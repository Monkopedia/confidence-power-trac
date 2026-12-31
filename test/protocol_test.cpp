// Runs on a PC: g++ -std=c++17 -Wall -Wextra -o test/protocol_test test/protocol_test.cpp && test/protocol_test
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

#include "../components/confidence_power_trac/belt.h"

using namespace confidence_power_trac;

#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      printf("FAILED line %d: %s\n", __LINE__, #cond); \
      exit(1); \
    } \
  } while (0)

// Reads a frame back the way the scope photos were read: by the length of each low pulse.
static Frame decode(const Pulses &pulses) {
  Frame frame{};
  for (int i = 0; i < 48; i++)
    frame[i / 8] = frame[i / 8] << 1 | (pulses[i].low_us > 1000);
  return frame;
}

static uint32_t total_us(const Pulses &pulses) {
  uint32_t total = 0;
  for (auto &p : pulses)
    total += p.low_us + p.high_us;
  return total;
}

// Every distinct frame captured from the original display.
static void captured_frames() {
  struct {
    const char *what;
    State state;
    uint8_t speed;
    Frame sent;
  } captures[] = {
      {"stopped", State::STOPPED, 0, {0xEB, 0x90, 0x01, 0x00, 0x00, 0x7C}},
      {"running 1.0", State::RUNNING, 10, {0xEB, 0x90, 0x03, 0x0A, 0x00, 0x88}},
      {"running 1.3", State::RUNNING, 13, {0xEB, 0x90, 0x03, 0x0D, 0x00, 0x8B}},
      {"running 5.0", State::RUNNING, 50, {0xEB, 0x90, 0x03, 0x32, 0x00, 0xB0}},
      {"running 8.0", State::RUNNING, 80, {0xEB, 0x90, 0x03, 0x50, 0x00, 0xCE}},
      {"magnet off", State::MAGNET_OFF, 0, {0xEB, 0x90, 0x04, 0x00, 0x00, 0x7F}},
      {"stopping 0.7", State::STOPPING, 7, {0xEB, 0x90, 0x05, 0x07, 0x00, 0x87}},
  };
  for (auto &c : captures) {
    Frame frame = make_frame(c.state, c.speed);
    CHECK(frame == c.sent);
    CHECK(decode(make_pulses(frame)) == c.sent);
    printf("ok  %-13s", c.what);
    for (uint8_t b : frame)
      printf(" %02X", b);
    printf("  %.1f ms\n", total_us(make_pulses(frame)) / 1000.0);
  }
}

static void timing() {
  // EB starts 1 1 1 0.
  Pulses p = make_pulses(make_frame(State::RUNNING, 80));
  CHECK(p[0].low_us == 1500 && p[2].low_us == 1500 && p[3].low_us == 500);
  for (int i = 0; i < 47; i++)
    CHECK(p[i].high_us == 1500);
  // Measured at 8.0: about 11.5 ms high between frames, and about 123 ms from one frame to the next.
  CHECK(p[47].high_us == 11500);
  CHECK(total_us(p) == 123000);
}

static void boots_stopped() {
  Belt belt(60);
  belt.set_target(50);
  for (uint32_t t = 0; t < 60000; t += 100)
    belt.tick(t, true);
  CHECK(belt.state() == State::STOPPED && belt.speed() == 0);
}

static void run_and_stop() {
  Belt belt(60);
  uint32_t t = 0xFFFFF000;  // the millisecond clock wraps partway through
  belt.tick(t, true);
  belt.set_target(200);
  CHECK(belt.target() == 60);
  belt.set_target(0);
  CHECK(belt.target() == 10);
  belt.set_target(53);
  belt.start(t);
  CHECK(belt.state() == State::RUNNING && belt.speed() == 10);
  for (int i = 0; i < 43 * 2; i++)
    belt.tick(t += 100, true);
  CHECK(belt.speed() == 53);
  // The display took about 5.3 s from 5.3.
  belt.stop(t);
  for (int i = 1; i < 53; i++) {
    belt.tick(t += 100, true);
    CHECK(belt.state() == State::STOPPING && belt.speed() == 53 - i);
  }
  belt.tick(t += 100, true);
  CHECK(belt.state() == State::STOPPED && belt.speed() == 0 && belt.target() == 10);
}

static void start_waits_for_a_full_stop() {
  Belt belt(60);
  belt.start(0);
  belt.stop(0);
  belt.start(0);
  CHECK(belt.state() == State::STOPPING);
}

static void change_after_a_long_steady_walk() {
  Belt belt(60);
  belt.start(0);
  belt.tick(600000, true);
  belt.set_target(30);
  belt.tick(600100, true);
  CHECK(belt.speed() == 10);
  belt.tick(600200, true);
  CHECK(belt.speed() == 11);
}

static void magnet() {
  Belt belt(60);
  belt.set_target(50);
  belt.start(0);
  belt.tick(4000, true);
  CHECK(belt.speed() == 30);
  belt.tick(4001, false);
  CHECK(belt.state() == State::MAGNET_OFF && belt.speed() == 0);
  belt.start(4002);
  CHECK(belt.state() == State::MAGNET_OFF);
  belt.tick(5000, true);
  CHECK(belt.state() == State::STOPPED);
  belt.tick(9000, true);
  CHECK(belt.state() == State::STOPPED && belt.speed() == 0);
}

// A million random events: the belt only ever leaves "stopped" on start, and never jumps up or passes the limit.
static void random_events() {
  std::mt19937 rng(1);
  Belt belt(60);
  uint32_t t = 0;
  for (int i = 0; i < 1000000; i++) {
    State before = belt.state();
    uint8_t speed = belt.speed();
    int event = rng() % 40;
    if (event == 0) {
      belt.start(t);
    } else if (event == 1) {
      belt.stop(t);
    } else if (event == 2) {
      belt.set_target(rng() % 256);
    } else {
      belt.tick(t += rng() % 200, event != 3);
    }
    if (belt.state() == State::RUNNING && before != State::RUNNING)
      CHECK(event == 0 && before == State::STOPPED && belt.speed() == MIN_SPEED);
    else
      CHECK(belt.speed() <= speed + 1);
    CHECK(belt.speed() <= 60);
    CHECK((belt.speed() > 0) == (belt.state() == State::RUNNING || belt.state() == State::STOPPING));
  }
}

int main() {
  captured_frames();
  timing();
  boots_stopped();
  run_and_stop();
  start_waits_for_a_full_stop();
  change_after_a_long_steady_walk();
  magnet();
  random_events();
  printf("all passed\n");
}
