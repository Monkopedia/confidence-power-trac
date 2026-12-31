# confidence-power-trac

ESP32-C6 replacement for the display on a Confidence Power Trac treadmill (NHCFT-1602).

It sends the motor board the same signal the display does, over [ESPHome](https://esphome.io). Home Assistant gets
start, stop and speed controls, plus the belt's speed, its state and the magnet. It runs on Thread, with Wi-Fi off,
and updates over the air.

**Status:** it works. An ESP32-C6 powered from the treadmill's own 5 V runs the belt from Home Assistant over Thread.
Updates over the air, and what the belt does when the signal stops, haven't been tested yet.

## Protocol

There is one data wire, 5 V, idling high. Only the display was seen sending. Decoded from a display board marked
`B101A01047`, running on a bench supply.

A bit is a low pulse followed by about 1.5 ms high. The low lasts about 0.5 ms for a 0 and about 1.5 ms for a 1. A
frame is six bytes, most significant bit first. Frames repeat for as long as the display is on, with about 10 ms of
extra idle between them, so one goes out about every 120 ms.

| Byte | Value |
| --- | --- |
| 1, 2 | `EB 90` |
| 3 | State: `01` stopped, `03` running, `04` magnet off, `05` stopping |
| 4 | Speed in tenths of a km/h |
| 5 | `00` in every capture |
| 6 | Low byte of the sum of the first five |

`EB 90 03 32 00 B0` is running at 5.0 km/h.

- **Stop button:** the display goes to `05` and drops the speed by 1 km/h per second.
- **Magnet pulled while running:** it goes straight to `04` with speed 0.

The motor board needs no start-up sequence: it accepts `01` frames from power-on, then `03` when the belt starts.

Not known:

- What state `02` and the fifth byte mean.
- What the display sends while it speeds up. This firmware uses state `03` and 0.5 km/h per second.
- What it sends after a stop reaches 0. This firmware goes to `01`.
- What the motor board does when frames stop coming.

## How it behaves

- It always starts up stopped. Only the Start button in Home Assistant moves the belt.
- Every start begins at 1.0 km/h and works up to the speed that's set. Stopping sets that back to 1.0.
- The top speed is 6 km/h. Change `max_speed` in `treadmill.yaml` for up to 10.
- Pulling the magnet sends `04` within about a quarter of a second. Putting it back doesn't restart the belt.
- The belt ramps to a stop 10 seconds after Home Assistant disconnects. If the connection dies silently, noticing
  can take another two and a half minutes.
- The belt also ramps to a stop when an update starts.
- The BOOT button on the board stops the belt too.

## Wiring

For an ESP32-C6-DevKitC-1, one 2N2222 and two 10k resistors. The three pins sit together at the end of the header.

```
 5V ----+------------ treadmill 5 V
        |
       10k
        |
        +------------ treadmill data
        |
        C
 3 -10k-B  2N2222
        E
        |
 G -----+------------ treadmill ground

 2 ---- magnet switch ---- G
```

- Find the three wires at the display board: ground, 5 V, and data, which goes to pin 7 of the 24-pin chip.
- The board's USB and 5V pins must not both have power. **Unplug the treadmill's cable before plugging in USB.**
- The magnet switch has to be closed while the magnet is on, such as a normally open reed switch. If it comes loose,
  the belt stops.
- It isn't known whether the treadmill's low-voltage side is isolated from the mains. Until you've measured it, treat
  the board as live while the treadmill is plugged in: put it in a plastic box and don't touch or probe it.
- The build that works has three 10k resistors side by side from 5V to the collector. One may be enough, but it hasn't
  been tried with the belt running.

A 74AHCT125 powered from 5 V works in place of the transistor: set `data_inverted` to `"false"` and add 10k from pin 3
to 3V3, so that the line stays high while the board boots.

## Setup

Install ESPHome, copy `secrets.yaml.example` to `secrets.yaml` and fill it in. Then, with the board on USB:

```
esphome run treadmill.yaml
```

Home Assistant should then discover it and ask for the API key. Later updates use the same command without USB, from a
computer that can reach the Thread network through the border router.

If the board keeps restarting on USB as the Thread radio starts, with "Brownout detector was triggered" in the log, the
USB port is too weak. Skip the hub and plug straight into the computer.

To check it before it goes near the treadmill, bridge pin 2 to G in place of the magnet switch and put a scope on
pin 3. It shows the frames upside down, because the transistor inverts them.

For the first run, keep everyone off the belt. Start it at 1.0 km/h, then unplug the cable to see whether the belt
stops without a signal.

## Test

Checks the frames and timing against every capture, and the start, stop and magnet rules. It runs on a PC:

```
g++ -std=c++17 -Wall -Wextra -o test/protocol_test test/protocol_test.cpp && test/protocol_test
```
