# StackChan M5 Tara

**An alternative firmware that turns the M5Stack StackChan into a voice assistant, a 3D print monitor, a Home Assistant
remote, a camera and a message display.** You set it up on the device and in a browser in your own Wi-Fi. There is no phone app to
install and no M5Stack account to create.

> [!NOTE]
> **Transparency disclosure:** The code, tests and documentation of this project were created with Claude, an AI model by
> Anthropic. LE-Tarantino decides what is built and tests it on a real device. The parts taken over from other projects are
> listed in [UPSTREAM.md](UPSTREAM.md).

![A conversation, a running print, the home, the camera, a message and the filaments](docs/images/overview.png)

For the StackChan K151 (CoreS3, ESP32-S3). A private project, not affiliated with M5Stack. MIT license.

**Contents:** [Highlights](#highlights) · [AI Assistant performance](#ai-assistant-performance) ·
[Compared with the factory firmware](#compared-with-the-factory-firmware) ·
[What you need](#what-you-need) · [Install](#install) · [First start](#first-start) · [The apps](#the-apps) ·
[Controls and settings](#controls-and-settings) · [LEDs and sounds](#leds-and-sounds) · [Security](#security) ·
[Problems](#problems) · [Development](#development) · [License and credits](#license-and-credits)

**The two guides:**

- [User guide](docs/USER_GUIDE.md): every page and setting in detail, with pictures
- [Flashing guide](docs/FLASHING.md): how to install or update the ready-made firmware, step by step

## Highlights

- **Talk to ChatGPT.** Say "Computer" or "Hi StackChan", or tap its head. The assistant looks things up on the internet,
  sets reminders, moves its head, and knows your printer, your home and your messages.
- **Watch your 3D print.** Progress, preview picture, temperatures and filaments, plus pause, resume and cancel. For
  printers with Klipper and Moonraker, with values you can choose yourself.
- **Control your home.** Up to 100 devices from Home Assistant, sorted by floor and room.
- **A lively face.** 16 expressions that follow the conversation and change by themselves while the StackChan waits.
- **Receive messages.** Any device in your network can send one with a simple HTTP request.
- **Take photos.** With a mirrored live view, self-timer and effects, by a tap on the display or the head. They are stored on a
  memory card that any PC can read.
- **Your data stays yours.** Keys, passwords, addresses, the device list and messages are encrypted with a phrase that only you know.
- **Six languages.** English, German, French, Spanish, and Portuguese as spoken in Portugal and in Brazil, and a dark and a light design.

## AI Assistant performance

The code responsible for AI processing and audio input/output has been completely rewritten to improve performance and enhance the overall user experience. The demo video showcases how the updated system handles user requests. It is an edited version of a longer conversation: one question and the waiting times during internet searches were cut. The rest runs at original speed.

https://github.com/user-attachments/assets/b2f54e80-e9b2-4b9b-8bb7-0d28bf5efabd

## Compared with the factory firmware

The factory firmware is made for exploring the robot with the phone app StackChan World. This firmware is made for everyday
use on a desk. It is based on version 1.6.2 of the [factory firmware](https://github.com/m5stack/StackChan), and the
comparison refers to that version and to the [M5Stack documentation](https://docs.m5stack.com/en/StackChan) as of December
2026.

| | Factory firmware | StackChan M5 Tara |
|---|---|---|
| Setting up | Phone app and M5Stack account | On the display and in the browser, no phone app, no M5Stack account |
| AI assistant | XiaoZhi service | OpenAI directly, with your own API key and a model of your choice |
| Internet search | – | A second model searches the web. Can be turned off |
| Wake word | "Hi StackChan" | "Computer", "Hi StackChan" or off, with adjustable sensitivity |
| 3D printer | – | Monitor and control for Klipper printers, adjustable to the printer |
| Home Assistant | By voice, through a separate MCP plugin | Built in: by touch and by voice |
| Camera | Picture in the phone app | Live view on the display, self-timer, effects, photos on a memory card |
| Messages from your network | – | Pop-up, list, sound, LEDs, read aloud |
| Menu languages | English | English, German, French, Spanish, Portuguese (Portugal and Brazil) |
| Stored Wi-Fi passwords and keys | Wi-Fi passwords are stored as plain text | Encrypted with AES-256-GCM and your phrase |
| Protection of the servos | Limits and stall detection | Also rests a hot servo and limits how long a position is held. Tilt from 5° to 85° |
| Status at a glance | LEDs for listening and speaking | LEDs also for errors, battery, messages and print progress |

### The advantages in practice

- **One device for the desk.** Assistant, 3D printer, home and messages share one display. A message pops up over every app,
  and the LEDs show the state of the device from across the room.
- **No middleman.** The assistant talks to OpenAI, the printer app to your printer and the home app to your Home Assistant.
  Each app works without the others. Printer, home and messages work inside your own network.
- **You know what it costs.** The StackChan uses your own OpenAI key. The settings show the price of every model, and you can
  switch the internet search off.
- **It fits your equipment.** You drag the values of your printer and the devices of your home into pages of your own. Apps
  that you do not use can be hidden.
- **Nothing dangerous by voice alone.** Before a garage door or gate moves, or a scene, script or automation runs, the
  display asks for a tap. After a web search nothing can be switched until you speak again, so no web page can do it.
- **Your keys are protected.** Everything secret is encrypted with your phrase. If the device asks for the phrase when it is
  switched on and the phrase is a good one, a stolen StackChan does not give your keys away.
- **Care for the hardware.** The servos stay within the range that M5Stack recommends, and a hot or blocked servo gets a rest.
- **Short waiting times.** The connection to OpenAI is opened before you need it. If it is not ready, your first words are kept
  and sent as soon as it is.
- **Less Wi-Fi interference from the audio lines.** The audio clock lines run at the lowest drive strength. In our few
  measurements on one device, replies from the router then took 9 to 21 ms instead of 61 to 315 ms. Short Wi-Fi dropouts
  can still occur during a conversation, and their cause is not known yet.

![A question before a door opens by voice, a second tap for the garage door, a question before a print stops](docs/images/confirm.png)

### What is missing here

Some things only the factory firmware can do. They were removed from this one:

- The phone app StackChan World, with avatar control, camera picture and motion control
- Remote control by ESP-NOW, the dance app and the App Center
- Bluetooth, infrared and NFC. Bluetooth and NFC already have a place in the settings, but no function yet
- Updates over the air. New versions are installed with a USB cable

You can [go back](#back-to-the-factory-firmware) at any time.

## What you need

- A StackChan K151 and a USB-C cable
- Wi-Fi with 2.4 GHz
- A PC for installing, with Chrome or Edge, or with ESP-IDF 6.1.x if you want to build the firmware yourself
- Depending on the app:
  - **AI assistant:** an [OpenAI API key](https://platform.openai.com/api-keys). OpenAI charges for its use, and a ChatGPT
    subscription is not enough
  - **3D print monitor:** a printer with Klipper and Moonraker
  - **Home Assistant:** its address and a long-lived access token
  - **Camera:** a microSD card. The StackChan can format it

## Install

### Flash the ready-made firmware

Download the firmware from the [releases](https://github.com/LE-tarantino/StackChan-M5-Tara/releases) and write it to the
StackChan, in the browser or with esptool. There are two ways, and the [flashing guide](docs/FLASHING.md) explains both step
by step:

- **Update:** `StackChan-M5-Tara-<version>.zip` with five files. Wi-Fi, settings and the zero positions of the servos are
  kept. Also right when you come from the factory firmware.
- **New installation:** `StackChan-M5-Tara-<version>-new-installation.bin`, one file. Everything on the device is erased, and
  you calibrate the servos at the first start.

### Build it yourself

1. Install [ESP-IDF 6.1.x](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/get-started/index.html) for the
   ESP32-S3.
2. Connect the StackChan with USB-C **at its base** and unplug other ESP32 boards.
3. Build and flash. On Windows, use a short path such as `C:\esp`.

   ```sh
   git clone https://github.com/LE-tarantino/StackChan-M5-Tara.git StackChan-M5-Tara
   cd StackChan-M5-Tara
   idf.py build
   idf.py -p PORT flash monitor
   ```

   `PORT` is for example `COM5`, `/dev/ttyACM0` or `/dev/cu.usbmodem101`. The first build downloads about 650 MB.

In VS Code with the ESP-IDF extension, open the folder, choose the port and click the flame symbol.

If the PC does not find the StackChan, hold its reset button for about 3 seconds until the green LED lights up, let go and
flash again. Then press reset briefly.

> [!WARNING]
> `idf.py erase-flash`, "Erase Flash", "Erase all" and "Flash Full Image" delete the zero positions of the servos, your Wi-Fi
> and all settings. Only use them for a new installation. The head then stays still until you have calibrated the servos.

> [!CAUTION]
> Do not turn the head by hand while the device is on, except on the page "Calibrate servos", and keep the area around it clear. There is no warranty.

### Back to the factory firmware

First choose Settings, System, Reset, "Erase all data", so that no keys stay behind. Then flash "StackChan" with
[M5Burner](https://docs.m5stack.com/en/uiflow/m5burner/intro), filter "Only Official".

## First start

![Choosing a phrase, connecting to Wi-Fi, scanning the QR code](docs/images/first_start.png)

1. **Choose a language and calibrate the servos,** if the device asks for it. The motors are off meanwhile: turn the head by
   hand until the display is vertical and faces the front (not up), centred between the feet. Until then the head does not
   move.
2. **Choose a phrase** with 8 to 64 characters. It encrypts your data and is stored nowhere, so nobody can recover it. You
   also decide whether the device asks for it when it is switched on or unlocks itself.
3. **Connect to Wi-Fi.**
4. **Scan the QR code.** It appears by itself after the Wi-Fi, and later under Settings, System, "Set up with your phone". On the page that opens, enter keys and addresses
   and pick your Home Assistant devices. Fill in only what you want to use. The other settings are there, too.
   If you leave out the port of an address, 7125 is used for the printer and 8123 for Home Assistant (443 with `https://`).
   Add your own port after a colon, for example `192.168.1.100:7126`.

<details>
<summary>What the setup page looks like</summary>

![Setup page in the browser: the areas with their tabs, here assistant, display and storage](docs/images/setup_page.png)

The page has the same five areas as the settings on the device: Apps, Interface, Connections, Sensors and System. Below
them, every topic has a tab of its own. A green dot marks the tabs with changes that are not saved yet, and both buttons at
the bottom save all tabs at once. "Save" keeps the page open and restarts its 10 minutes, "Save and finish" closes it. If
you choose another language, the page offers to save everything and then opens again in that language.

Three things only work on the device: choosing a Wi-Fi, changing the phrase, and restarting, turning off or erasing. The
page is not encrypted on its way, so the Wi-Fi password and the phrase do not belong there.

</details>

## The apps

![The tiles of the main menu and one in the light design](docs/images/menu.png)

The screenshots were rendered on a PC from the real screens of the firmware, with invented data. Only the face with the
speech bubble is redrawn.

### AI assistant

![The face waiting, a speech bubble, and a question on the display](docs/images/assistant.png)

![Fifteen of the faces, from happy to tired](docs/images/faces.png)

Say the wake word or tap the head on any of its three touch areas, wait for two soft tones and speak. The LEDs are green
while the microphone is on. Another tap ends the conversation, also in the middle of an answer. If you prefer to tap the
display, choose that in the settings under "Switch mic with". Then the head only reacts to stroking. If nobody speaks for
5 seconds, the conversation ends. You can change this time.

| Topic | Example |
|---|---|
| Questions | "Why is the sky blue?" |
| Internet | "What will the weather be like tomorrow?" |
| Device | "How full is the battery?", "Speak louder", "Look to the left" |
| Reminders | "Remind me about the pizza in 12 minutes" |
| Messages | "Read me my new messages" |
| 3D printer | "How long will the print take?" |
| Home Assistant | "Set the kitchen light to 30 percent", "Is the window open?" |

![Choosing the model with its price, the internet search and the wake word](docs/images/assistant_settings.png)

- **Models:** `gpt-realtime-2.1-mini` (default), `gpt-realtime-2.1` or `gpt-realtime-1.5` for speech, and a separate model
  for the internet search. The settings show the prices.
- **Adjustable:** ten voices, spoken language, volume, microphone sensitivity, wake word and how much the head moves.
- **Face:** it matches what you say and what the assistant answers, and it changes every few seconds while the StackChan
  waits. When the microphone opens, the head turns to its base position, unless you switch that off.
- **Touch:** a short tap on the head, or on the display if you chose that, starts and stops listening. Stroke the head and
  it is happy, shake it and it gets dizzy.
- **Good to know:** reminders run only while this app is open. Locks and sensors can be read but not switched by voice.

### Home Assistant

![Favourites, one room and the list of all rooms](docs/images/home.png)

- Shows lights, switches, blinds, fans, media players, scenes, scripts, sensors and more
- Names, rooms and floors come from Home Assistant, so you maintain them only there
- Swipe through favourites, one page per room and the list of all rooms. A page holds up to six devices
- Tap to switch, press long to dim. Violet means on
- A garage door or gate moves only after a second tap
- An access token of a user without administrator rights is enough

![Dimming a light and the devices of one room](docs/images/home_more.png)

![Dragging a lamp into an empty field on the setup page](docs/images/setup_home.png)

"Design the Home Assistant pages" on the setup page works like the one for the printer: choose a layout
with 1, 2, 3, 4 or 6 tiles for each page, drag devices into the fields, insert, remove and rearrange pages, up to 12, and give them a heading of your own. Tap a filled field to choose an icon for
its tile or to give it a caption of your own. Both designers have a search for the list, and "Remove all" empties the selection of devices.

![Pages with one, two, three and four tiles](docs/images/home_layouts.png)

### 3D print monitor

![Job, nozzles and case, filaments, actions, preview and a confirmation](docs/images/printer.png)

The app suggests pages that suit your printer:

1. **Current job:** preview picture, status, progress, layers, speed, time left and expected end
2. **Nozzles and case:** every nozzle, bed, fans and the chamber, with its target if it is heated
3. **Filaments:** colour, material, type, manufacturer and, if known, the remaining weight of each spool
4. **Actions:** light, start, pause and stop. Starting and stopping ask first

Up to four heads or spools fit on a page. If the printer has more, there are more pages, for up to 16 of each. When a print
ends, the StackChan raises its head, smiles and plays a tone. The printer is queried only while the app is open.

#### Design your own pages

![Dragging a humidity sensor into an empty field on the setup page](docs/images/setup_printer.png)

"Design the printer pages" on the setup page shows every page as a template with the current values of your printer:

- **Fill the fields:** drag any value that your printer reports into a field, or tap the value and then the field
- **Arrange the pages:** insert pages, remove them and drag them into another order, up to 12
- **Actions:** add up to 8 macros of your printer as keys. They ask first and are locked while printing
- **Icons:** choose one of 68 icons for every action key, or keep the usual one
- **Names and units:** give each field a name of its own and choose how its value is displayed
- **Changed your mind?** "Restore the suggestion" brings back the automatic pages

![Choosing an icon for an action key on the setup page](docs/images/setup_icons.png)

It works with the mouse and with a finger on the phone. Every kind of page has fixed fields, only their content changes.

#### Any printer with Klipper and Moonraker

![Fans with other names, a Happy Hare unit and AFC lanes](docs/images/printer_others.png)

The app asks Moonraker which objects the printer has and recognizes the usual ones by itself:

| Page | Recognized |
|---|---|
| Nozzles | `extruder`, `extruder1` and so on |
| Fans and readings | Bed, heater or sensor of the chamber, part fan, case fan |
| Filaments | Snapmaker U1, [Happy Hare](https://github.com/moggieuk/Happy-Hare), [AFC](https://github.com/ArmoredTurtle/AFC-Klipper-Add-On), tool macros `T0`, `T1` … with `spool_id` or `color`. Otherwise the active spool of [Spoolman](https://github.com/Donkie/Spoolman) |
| Light | An LED or output pin with a name such as `case_light` or `caselight` |

Does your printer use other names? Then drag the right values into the fields yourself, as described above.

**What has been tested:** on a real printer only the Snapmaker U1. All other printers were tested with simulated answers that
follow the documentation. Loading, unloading and reading RFID tags work only with the Snapmaker U1. With other printers the
filament page only displays.

### Camera

![Live view, countdown, effects, a photo and the settings](docs/images/camera.png)

- **Take a photo:** tap the display for a photo at once, stroke the head for the self-timer with a countdown of 1 to 30
  seconds. You can choose other triggers in the settings
- **Aim:** the live view is mirrored like a selfie camera, the photo is not. Two keys raise and lower the head
- **Adjust it in the live view:** brightness and the effects normal, black and white, sepia and negative
- **Look at your photos** on the display and delete them
- Photos have 640 x 480 pixels and are ordinary JPEG files on the memory card, not encrypted

The app is hidden until you turn it on under Settings, Apps, Camera. It is in the menu only while a
readable memory card is in the StackChan.

### Messages

![Pop-up, list by time, list by sender and settings](docs/images/messages.png)

The StackChan collects up to 100 messages, encrypted in the device or, if you like, on a memory card. Each one wakes the display. It can also play a tone, light up the LEDs and turn the
head to its base position.
Receiving is off by default. Turn it on under Settings, Apps, Messages. The setup page then shows the address and key.

    curl -H "Authorization: Bearer <key>" -d "The laundry is done." http://<address>:8080/notify

As JSON, a message can also have a title and a sender. Both are optional:

    {"sender": "Washing machine", "title": "Finished", "message": "The laundry is done."}

The list is sorted by time or by sender, with two buttons above it.

<details>
<summary>Sending from Home Assistant</summary>

In `configuration.yaml`:

```yaml
rest_command:
  stackchan:
    url: "http://<address>:8080/notify"
    method: post
    content_type: "application/json"
    headers:
      Authorization: "Bearer <key>"
    payload: '{{ {"sender": sender | default(""), "title": title, "message": message} | to_json }}'
```

In an automation, for example when a print is finished:

```yaml
automation:
  - alias: "StackChan: print finished"
    triggers:
      - trigger: state
        entity_id: sensor.<printer>_current_print_state
        to: "complete"
    actions:
      - action: rest_command.stackchan
        data:
          sender: "3D printer"
          title: "Print finished"
          message: "The 3D print is done."
```

</details>

## Controls and settings

![Quick controls, settings, settings of an app, base position, number pad and languages](docs/images/controls.png)

- **Swipe left or right** to change the app or the page.
- **Swipe in from the top or bottom edge** for the quick controls: volumes, brightness, main menu, settings and the
  position of the head.
- **Tap a value** to type it on a number pad.
- **Hide apps** you do not use under Settings, Apps. The first switch of every app takes it out of the main menu and hides
  its other settings.
- **Dim or turn off the display** when nobody uses it. You set the times once under Settings, Interface, Display. Every app
  has a group "Display" where you decide whether they apply there and whether the head turns to its base position.
- **Choose a design:** dark, as in most pictures here, or light.

![Home Assistant, messages and settings in the light design](docs/images/light.png)

The settings have five areas: **Apps**, **Interface** (display, language, time, system sounds), **Connections** (Wi-Fi,
Bluetooth, NFC), **Sensors** (proximity sensor) and **System** (security, storage, reset, servos, version, setup page).
Bluetooth, NFC and proximity sensor are only prepared, they have no function yet. You can change the settings in the browser on the
setup page, too. The time comes from time servers that you can choose, or you set it by hand.

The device restarts briefly when it enters or leaves the AI assistant. This is normal.

## LEDs and sounds

| LEDs | Meaning |
|---|---|
| Red | Error. Touch the display |
| Blue | The speaker is playing |
| Green | The microphone is recording for ChatGPT, or a print is finished |
| Yellow | Waiting for the wake word or the phrase, or the print is paused |
| Violet | New message. Pulsing in the main menu while something is unread |
| Orange or red, pulsing | Battery below 20 % or 10 % |
| White bar | Print progress |

While it waits for the wake word, the microphone listens on the device but sends nothing. The complete tables with
priorities and all sounds are in the [user guide](docs/USER_GUIDE.md#led-and-sound-signals).

## Security

![Choosing when the phrase is needed, the lock screen and the security settings](docs/images/protection.png)

- Wi-Fi names and passwords, keys, addresses, the device list and messages are encrypted, messages also on the memory card.
  Nothing is burned into the chip.
- Photos on the memory card are not encrypted.
- **If you let the device unlock itself, this protection is lost** for anyone who can read out its memory.
- The setup page and incoming messages are not encrypted on their way. Use them only in a Wi-Fi you trust, and never open
  their ports to the internet.
- What you say in a conversation goes to OpenAI.
- Whoever holds the device can install other firmware on it.

All limits, and what to do if the device is lost, are in [SECURITY.md](SECURITY.md).

## Problems

| Problem | Solution |
|---|---|
| Wi-Fi is missing from the list | Turn on 2.4 GHz in the router, or choose "Enter another network" |
| The setup page does not load | Phone and StackChan must be in the same Wi-Fi, and the QR code must still be on the display. It disappears after 10 minutes without saving |
| The assistant rejects the key | Test it under Settings, Apps, AI assistant, OpenAI key |
| The wake word is not recognised | Raise its sensitivity, or tap the head or the display, whichever you chose |
| The head stops moving | The servo protection has stepped in. A blocked direction is free again after 30 seconds, a hot servo once it has cooled down |
| The head does not move at all, or is crooked | Calibrate the servos under Settings, System |
| No message arrives | Check that receiving is on, the app Messages is visible, and address and key are right |
| Phrase forgotten | "Forgot" on the lock screen deletes the protected data. Then set it up again |
| The printer app shows wrong or no values | Fill the fields yourself on the setup page with "Design the printer pages" |
| The camera or the memory card does not work | Format the card under Settings, System, Storage. It needs FAT32, and formatting erases it |
| Settings cannot be saved | The memory is full. Select fewer Home Assistant devices |

## Development

| Folder | Content |
|---|---|
| `main/tara` | The application: menu, printer, home, messages, camera, settings, ChatGPT, audio, connections, encryption |
| `main/hal`, `main/stackchan` | Hardware, face and movement, from the factory firmware |
| `components` | Bundled libraries |
| `tests` | Tests that run on a PC, without the device |

    cmake -S tests -B build/tests && cmake --build build/tests -j
    ctest --test-dir build/tests --output-on-failure

The tests need Linux and `libmbedtls-dev`. They draw every screen, replay touches and run conversations against a simulated
server.

`partitions.csv` is the one of the factory firmware with one more area at the end. The others have to stay as they are. Your own `sdkconfig` does not follow later
changes in `sdkconfig.defaults`: if you changed nothing in it, delete it after an update and build again.

More: [user guide](docs/USER_GUIDE.md), [flashing guide](docs/FLASHING.md), [origin of the code](UPSTREAM.md).

## License and credits

**Authors:** [LE-Tarantino](https://github.com/LE-tarantino) (idea, decisions, tests on the device) and Claude by Anthropic
(code, tests, documentation).

The project is under the [MIT license](LICENSE). It is based on [m5stack/StackChan](https://github.com/m5stack/StackChan),
which is MIT as well. Versions up to 1.18.0 also contained parts of
[78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32). The icons for keys and tiles are from
[Material Design Icons](https://pictogrammers.com/library/mdi/) (Apache License 2.0). Thanks to their authors and to the
StackChan community. [THIRD_PARTY.md](THIRD_PARTY.md) lists all components. Some audio and wake word libraries may only be
used on Espressif chips.

M5Stack, Espressif, OpenAI, Anthropic, Home Assistant, Moonraker, Klipper and Snapmaker belong to their owners and are
not involved in this project.
