# Parts taken over from other projects

This firmware is based on the factory firmware of the StackChan. Only what it needs was kept, and some of that was changed.
This page says where each part comes from, so that fixes from there can be compared and taken over. Licenses:
`THIRD_PARTY.md`.

In all parts the Chinese comments were translated to English (December 2026). Those files are not listed as changed
unless their code was changed, too.

| Part | Source | Version |
|---|---|---|
| `main/hal`, `main/stackchan`, `main/assets`, `partitions.csv` | [m5stack/StackChan](https://github.com/m5stack/StackChan), folder `firmware` | 1.6.2, commit `0ba4c6b` |
| `components/smooth_ui_toolkit` | [Forairaaaaa/smooth_ui_toolkit](https://github.com/Forairaaaaa/smooth_ui_toolkit) | 2.12.0 |
| `components/mooncake_log` | [Forairaaaaa/mooncake_log](https://github.com/Forairaaaaa/mooncake_log) | 1.5.0 (its `library.json` says 1.2.4) |
| `components/ArduinoJson` | [bblanchon/ArduinoJson](https://github.com/bblanchon/ArduinoJson) | 7.4.2 |
| `main/hal/drivers/bmi270/BMI270_SensorAPI` | [boschsensortec/BMI270_SensorAPI](https://github.com/boschsensortec/BMI270_SensorAPI), as in the StackChan firmware | |
| `main/tara/printer/u1_lodepng.*` | [lvandeve/lodepng](https://github.com/lvandeve/lodepng), renamed so that it does not collide with the one in LVGL | 20261207 |

`main/tara` was written for this project. The printer monitor in it is a port of an earlier Arduino project by the same
author.

## StackChan firmware

Removed: all apps, the servers of M5Stack and XiaoZhi, Bluetooth, ESP-NOW, camera (the camera app here is written anew), video, the update over the air and the
web page for setting up Wi-Fi.

Changed:

- `main/hal/board`: written anew for version 1.19.0. `board.cpp` replaces `stackchan.cc`.
- `main/hal/hal.*`, `hal_io_expander.cpp`, `hal_network.cpp`, `hal_rtc.cpp`: trimmed. `hal_mcp.cpp` is gone, the tools of the assistant are
  in `main/tara/ai`.
- `main/hal/hal_servo.cpp`: protection against blockage and heat (new: `servo_guard.h`). The zero positions that
  the factory firmware stored are still used, without them the head stays still (new: `servo_zero.h`). The page for the
  calibration is written anew in `main/tara/settings/calibrate_view.cpp`.
- `main/hal/hal_head_touch.cpp`: tells tapping from stroking (new: `head_gesture.h`). A setting decides whether a tap on
  the head or on the display switches the microphone.
- `main/hal/hal_wifi_setup.cpp`: new, leads to the Wi-Fi page of the settings.
- `main/hal/drivers/FTServo_Arduino/src/SCServo.h`: only the SCSCL series.
- `main/stackchan`: `avatar/decorators/dizzy.cpp`, `modifiable.h`, `modifiers/modifiers.h`, `motion/servo.h`, `stackchan.h`,
  almost only trimmed.
- `main/stackchan/modifiers/idle_expression.h`: shows the faces from `main/tara/ai/faces.cpp`. `blink.h` and
  `avatar/skins/default/*`: small corrections for them. `head_pet.h`: reports a tap on the head.
- `main/assets`: all sounds are new, `main/tara/tools/gen_sounds.py` creates them.

`partitions.csv` has one more area at the end, `apps`. The others are unchanged and have to stay like that, see the README.

## No longer included: xiaozhi-esp32, esp-wifi-connect and esp-ml307

Up to version 1.18.0 the firmware contained parts of [78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32),
[78/esp-wifi-connect](https://github.com/78/esp-wifi-connect) and
[78/esp-ml307](https://components.espressif.com/components/78/esp-ml307). In version 1.19.0 they were replaced by code written
for this project:

| Task | Now in |
|---|---|
| Sequence of a conversation, tools of the assistant | `main/tara/ai` |
| Microphone, speaker, wake word, sound files | `main/tara/audio` |
| Encrypted connections and WebSocket | `main/tara/net` |
| Connection to saved Wi-Fi networks | `main/tara/device/wlan.cpp`, `wlan_store.cpp` |
| Settings in the memory, power saving, resources | `main/tara/core/stored.*`, `main/tara/device` |
| Start of the board, display of the assistant | `main/hal/board` |

The new code was written with knowledge of the old one, not in a clean room. Values that the hardware dictates, such as pins,
register values and addresses, are the same, and the names of some stored settings were kept so that nothing gets lost on an
update. The wake word models come from ESP-SR. The font for the answers of the assistant still comes from the component
`78/xiaozhi-fonts`, which the build fetches.

## smooth_ui_toolkit, mooncake_log, ArduinoJson, BMI270 SensorAPI

Examples, tests and unused files were left out, for smooth_ui_toolkit also the folder `src/games`. The code itself is
unchanged.
