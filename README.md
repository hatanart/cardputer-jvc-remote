# cardputer-jvc-remote

<p align="center">
  <img src="docs/cardputer.jpg" alt="An M5Stack Cardputer sending 43-59 to a JVC HR-J674, which shows 11:F4:46" width="560">
</p>
<p align="center"><em>43-59 sent to a JVC HR-J674, now showing the second page of its fault information.</em></p>

A **JVC service remote** on an M5Stack Cardputer. JVC's service manuals tell you to send
two-byte codes with a special service remote, the **"Jig RCU" PTU94023B**, for example to read
the fault codes that a video recorder has stored. This sends the same kind of codes with the
Cardputer's built-in infrared LED. No extra hardware is needed.

It only sends the codes you type. The original may have other functions that are not here.

## Install

Copy `cardputer-jvc-remote-0.1.4.bin` from the
[releases](https://github.com/hatanart/cardputer-jvc-remote/releases) to the SD card and install it
with [M5Launcher](https://github.com/bmorcelli/Launcher).

The file is the app alone, without a bootloader, so do not flash it to address 0x0.

## Use

It starts with `43-59`, the fault display. Point the Cardputer at the recorder and press Enter.

| Key | |
|---|---|
| 0-9, A-F | type a digit of the second byte |
| `,` and `/` (left and right arrows) | move to another digit, also in the first byte |
| Enter | send |

The screen says what a code does, if it is one of these from the HR-J670MS manual:

| Code | |
|---|---|
| `43-59` | show the fault codes, one page per press |
| `43-08`, `43-D0` | slow motion forward, reverse |
| `43-36` | **clear** the fault history (while it is on the display) |
| `43-50` | set the standard tracking (alignment tape playing, sent twice) |
| `43-58` | initial setting of the automatic picture control (cassette in) |
| `43-5A` | set the head switching point (alignment tape playing) |
| `43-71`, `43-72` | adjust the slow motion tracking (in slow motion) |

Only `43-59` has been tried. The first three are shown in white. The others change something and
are shown in red. Any other code is sent just the same, but without a description.

The first byte is the recorder's remote code: 43 is A, the usual one, and 53 is B. JVC has two so
that two recorders in the same room can have their own remotes. If yours does not react to 43, it
may be set to B: try 53.

One press sends the code three times, like a short press on an ordinary remote. The bottom of
the screen shows the last four codes and how many times each was sent.

> **Careful:** other service codes can change the recorder's stored settings, and some clear its
> fault history. Only send codes you have looked up in the service manual of your model, and write
> the fault codes down first.

## Reading the fault codes

This is what an HR-J674 showed after its loading mechanism had jammed. Each press of Enter gives
the next page.

| Page | Shown | Meaning |
|---|---|---|
| 1 | `E:02:02` | the latest fault and the one before it: 02, unloading failed |
| 2 | `11:F4:46` | at that moment: 11 cassette ejected; F4 releasing the pinch roller; 4 both tape sensors on and record tab present; 6 mechanism in the play position |
| 3 | `00:FF:00` | tape type and position: not identified |

The fault numbers in the HR-J670MS manual:

| Code | Fault |
|---|---|
| 01 | loading: the motor ran for 4 seconds, but the mechanism did not change position |
| 02 | unloading: the same in the other direction |
| 03 | no pulses from the take-up reel |
| 04 | no pulses from the head drum |
| 05 | the cassette did not go in or come out in 3 seconds |
| 06 | no pulses from the capstan |
| 07 | short circuit in a power supply |
| 0A | no pulses from the supply reel |
| U1 | dirty video heads |

The last digit of page 2 is the position the recorder believes the mechanism is in: 0 eject,
1 cassette in, 2 loading, 3 fast winding, 4 stop, 5 reverse, 6 play, 7 between two positions.
If it does not match what you see inside, suspect the rotary encoder (mode switch).

**The codes differ between models**, and some use another numbering altogether. Look in your own
service manual for "emergency display function" or "EMG".

## Tested on

- The first Cardputer (ESP32-S3) and a JVC HR-J674.
- The Cardputer ADV has a different keyboard chip. The program supports it, but this is
  **untested**.

## Build

ESP-IDF 5.5: `idf.py build`

The signal is a 38 kHz carrier, 8 address bits and 8 command bits, lowest bit first
(`main/jvc.h`). A test on the PC decodes all 65536 codes again:

    cc -Wall -o /tmp/test_jvc test/test_jvc.c && /tmp/test_jvc

## Licence

[CC0 1.0](LICENSE): do what you like with it. The font is Daniel Hepper's public domain
[font8x8](https://github.com/dhepper/font8x8).

The JVC timings are from [IRremoteESP8266](https://github.com/crankyoldgit/IRremoteESP8266), and
the Cardputer's pins and key order from M5Stack's
[M5Cardputer](https://github.com/m5stack/M5Cardputer) and
[M5GFX](https://github.com/m5stack/M5GFX). No code from them is used.

Not made or endorsed by JVC.
