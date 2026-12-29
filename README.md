# phd_countdown

An Arduino project counting down the weeks until the end of my PhD, on
1 September 2015. It shows the time left on two 8×8 RGB LED panels.

I lost the original source code. In December 2026 the compiled program was read
back from the board, which was still in the device, and the sketch in this
repository was reconstructed from it with the help of Claude Code.

![The display at three dates](docs/display.svg)

*Drawn from the reconstructed code, not a photo. The way the panels are mounted
in the device may turn or mirror the picture.*

## Reading the display

The panels form a grid of 8 rows × 7 weeks, so up to 56 weeks. Each week is a
block of 2 LEDs.

| Display | Meaning |
| --- | --- |
| Coloured blocks | Full weeks left. The last block is always green, and blocks shift towards red the more weeks follow them. They disappear as the weeks pass. |
| Blue marker, 1 LED | The week under way, with 4 to 6 days of it left |
| Blue marker, 2 LEDs | The week under way, with 0 to 3 days of it left |
| Only 2 blue LEDs, top left | The deadline has passed |

The display is meant to be redrawn every 10 seconds. Refreshing the LEDs slows down
the Arduino's own timer, so it really takes about 28 seconds in the original and
20 seconds in the reconstruction (measured in a simulator).

## Hardware

- **Board:** DFRobot Bluno V1.8 (ATmega328P, Arduino Uno compatible, with Bluetooth LE)
- **Display:** two DFRobot 8×8 RGB LED Matrix V1.2 panels ([DFR0202](https://wiki.dfrobot.com/dfr0202)), side by side on a home-made shield
- **Clock:** DS1307 real-time clock on I2C, on a small board with a battery

| Signal | Pin |
| --- | --- |
| Panel data (MOSI) | D11 |
| Panel clock (SCK) | D13 |
| Panel latch | D8 |
| DS1307 SDA / SCL | A4 / A5 |

The pins and the clock type were deduced from the compiled code, not checked
against the wiring. For each row, the program
sends blue, green and red bytes for the second panel, then for the first, then
one byte selecting the row.

## Building

```
arduino-cli core install arduino:avr
arduino-cli compile -b arduino:avr:uno week_countdown
```

Only the `SPI` and `Wire` libraries are needed, and both come with the core.

To count down to another date, change `deadline` in `setup()`. Its fields are
second, minute, hour, weekday, day, month and year. Only the date is used.

**Uploading has not been tested.** On this board `avrdude` could not reach the
bootloader ("not in sync"). It answered a script that waited about 0.4 s after
resetting the board; see `tools/read_flash.py`.

## How the code works

- `drawWeeks()` reads the clock, converts both dates to Julian day numbers and
  colours one block per week left.
- `refreshPanels()` runs from the Timer1 interrupt. It scans the 8 rows
  10 times per refresh and turns each LED on for part of them, which gives
  8 brightness levels per colour.
- `setup()` sets the clock to 8 October 2014, 9:15:01 if it reports a year before
  2014, meaning it has lost the time.
- `handleCommand()` handles messages received over USB or Bluetooth at 115200 baud,
  ending in CR LF. It echoes its 50-byte buffer, then a reply:

| Message | Reply |
| --- | --- |
| `BT+set_time` | `CMD SET` |
| `BT+get_time` | `CMD GET` |
| `BT+` and anything else | `UNKNOWN` |
| Anything else | `ERROR` |

The two time commands were never finished: they do not set or return the time.

## How faithful the reconstruction is

The logic comes from the disassembled program. Variable names, comments and
code layout are new, since compiled code does not contain them. The original
seems to have used separate libraries for the panels and the clock; here that code is
written directly in the sketch.

Both programs were run in an AVR simulator ([avr8js](https://github.com/wokwi/avr8js))
with a simulated DS1307, in 10 cases: dates before and after the deadline, a
clock that had lost its time, a date change while running, and serial commands.
LED colours, clock contents and serial replies were identical in all of them. The
date-change case was run again for 45 seconds, long enough for both to redraw.

Known differences: the reconstruction refreshes the panels about 40% faster, so
the brightness may differ slightly, and it redraws more often. In both, commands sent
at full speed are often missed, because refreshing the LEDs blocks reception; the
serial tests sent them slowly. It has not been run on the real device.

## Files

| Path | Content |
| --- | --- |
| `week_countdown/week_countdown.ino` | The reconstructed sketch |
| `firmware/original_flash.bin`, `.hex` | The chip's full 32 KB flash memory, as read from the board |
| `tools/read_flash.py` | The script that read it (read-only, Linux, expects `/dev/ttyACM0`) |
| `docs/display.svg` | The picture above |

The flash image holds the original program in its first 10 KB or so
(up to `0x26F0`), then remains of older, larger sketches, and the bootloader
at the end. The chip's EEPROM was not read.

## License

MIT, see [LICENSE](LICENSE). The flash image also contains compiled code from
the Arduino core, the bootloader and libraries, which have their own licenses.
