# StackChan M5 Tara: User guide

Firmware 1.30.0 · 2026-12-28

**Contents:** [At a glance](#at-a-glance) · [First-time setup](#first-time-setup) · [Everyday operation](#everyday-operation) · [AI assistant](#ai-assistant) ·
[Home Assistant](#home-assistant) · [3D printer](#3d-printer) · [Camera](#camera) · [Messages](#messages) · [Settings](#settings) ·
[LED and sound signals](#led-and-sound-signals) · [Security, troubleshooting and links](#security-troubleshooting-and-links) ·
[Technical details](#technical-details)

## At a glance

StackChan M5 Tara is a custom firmware for the
[M5Stack StackChan (K151)](https://docs.m5stack.com/en/products/sku/K151). It turns the robot into a voice assistant
with ChatGPT, a 3D print monitor, a remote control for Home Assistant, a camera and a message display.

| AI assistant | Home Assistant | 3D printer | Camera | Messages | Settings |
|---|---|---|---|---|---|
| Face | Favourites | Current job | Live view | By time or sender | Apps |
| Conversation | A page per room | Nozzles and case | Effect and brightness | One message | Interface |
| | All rooms | Filaments | Photos | Delete all | Connections |
| | | Actions | | | Sensors |
| | | | | | System |

The screenshots in this guide were rendered on a PC from the real screens of the firmware and contain invented example
data.

### Safety

- Never turn the head by hand while the device is on. This can damage the motors. The only exception is the page
  “Calibrate servos”, which switches the motors off for it.
- Keep the area around the head clear, because it moves by itself.
- The head tilts only between 5° and 85°. The firmware keeps to this range and switches a blocked or hot motor off.
- Keep your phrase in a safe place. Nobody can recover it.

## First-time setup

You need a 2.4 GHz Wi-Fi network and a phone or PC in the same network. Everything after step 4 is optional: set up only
the apps you want to use.

### 1. Turn it on

Connect USB-C to the port in the base, or press the power button on the left side once.

### 2. Language and motors

A new device first asks for the language. It then needs to know at which position of its motors the display faces the
front. The factory firmware stores this zero position, and it is kept when you install this firmware as an update. After
a new installation it is missing. The head then stays still until you have done this:

1. The page **Calibrate servos** opens and switches the motors off.
2. Slowly turn the head by hand into this position, and never use force:
   - The display is **vertical and faces the front**, like a picture on a wall. It must not face up to the ceiling.
   - The head points to the middle between the two feet, not to the left or right.
3. Tap **Position is right** and let go of the head. The display then faces the front and is tilted slightly up.
4. If that is right, tap **Yes, it is**. Otherwise tap **No, again**.

![A new device: language, calibrating the servos, check, question about an unusual position](images/guide/20_new_device.png)

**Later** leaves the head still, and the page opens again the next time you switch the device on. You can also open it
yourself under Settings, System, Calibrate servos.

### 3. Set a phrase

The phrase encrypts your Wi-Fi passwords, keys, addresses and device list on the StackChan. It is stored nowhere, so
nobody can recover it for you.

1. Read the introduction and tap **Enter phrase**.
2. Type 8 to 64 characters and tap **OK**.
3. Type the same phrase again and tap **OK**.
4. Choose what happens after turning on.

![Setting a phrase: introduction, typing, repeating, choice after turning on](images/guide/01_phrase.png)

| Choice | What it means |
|---|---|
| Ask when turned on | You type the phrase each time the device is switched on. Your data stays safe even if the device is stolen. |
| Unlock automatically | No typing, but the key lies in the device memory. Anyone who reads out the memory can get at your data. |

You can change this choice later under Settings, System, Security.

### 4. Connect to Wi-Fi

Without a stored network, the Wi-Fi page opens by itself after the phrase.

1. Tap your network. **Search** looks again, **Enter another network** lets you type a hidden name.
2. Type the password and tap **Connect**.
3. Wait for “Connected”. On a new device, the page with the QR code for the next step then opens by itself. Later, swipe
   in from the top or bottom edge and tap the house to reach the main menu.

![Connecting to Wi-Fi: network list, password, symbols, connected](images/guide/02_wifi.png)

The on-screen keyboard works the same everywhere: the arrow switches to capitals, **123** shows numbers and symbols, a
further tap on that key shows brackets and accented letters (those of Portuguese when the menus are in Portuguese), and
the key with the × deletes one character.

### 5. Enter keys and devices on your phone

Long keys are entered on a web page that the StackChan itself provides. The page also has almost all other settings, so
you can set up the whole device from a phone or PC.

1. On a new device this page is already open. Otherwise, on the StackChan open Settings, System, **Set up with your phone**. The same page also opens from the settings of the
   AI assistant, the printer and Home Assistant.
2. Scan the QR code with a phone in the same Wi-Fi, or type the address below the code into a browser. The page ends
   after 10 minutes without saving.
3. Fill in only what you need and tap **Save and finish**. It saves all tabs at once, and the StackChan shows “Saved”.
   **Save** also stores all tabs, but keeps the page open and starts the 10 minutes again. Use it in between when you
   need longer.

![QR code page and the notice Saved](images/guide/03_qr.png)

The page has the same five areas as the settings on the StackChan: Apps, Interface, Connections, Sensors and System.
Below them are the tabs of the area you are in. A green dot on a tab and its area means that something there is changed
but not saved yet. If you choose another language, the page asks before it changes: it saves everything and then opens
again in that language. The page is light or dark, as set on your phone.

Three things work only on the StackChan itself: choosing a Wi-Fi network, changing the phrase or when it is asked for,
and restarting, turning off or erasing. All other settings are explained with their app or under Settings. The tables
below show what you need to get started.

![Setup page on the phone with its five areas, the tabs under Apps, and the buttons Save and Save and finish](images/guide/04_page.png)

#### AI tab

| Field | What to enter |
|---|---|
| OpenAI key | An API key from [platform.openai.com/api-keys](https://platform.openai.com/api-keys). A ChatGPT subscription is not enough. |

#### Printer tab

| Field | What to enter |
|---|---|
| Address | The IP address or name of Moonraker, for example `192.168.1.100`. Without a port, 7125 is used. See “Your own ports” below. |
| API key | Only if [Moonraker asks for one](https://moonraker.readthedocs.io/en/latest/external_api/authorization/) |
| Design the printer pages | Optional. Choose what each page of the printer app shows, see “Design your own printer pages”. The printer must be switched on. |

#### Home Assistant tab

| Field | What to enter |
|---|---|
| Address | For example `http://homeassistant.local`. Without a port, 8123 is used, or 443 with `https://`. See “Your own ports” below. |
| Access token | A long-lived access token. Create it in Home Assistant in your [user profile, Security](https://www.home-assistant.io/docs/authentication/). A separate user without administrator rights is enough. |
| Load devices from Home Assistant | Fetches all devices, grouped by room. Tick what you want on the StackChan, 100 at most. |
| Select all lights, covers and locks | Ticks all of these at once |
| Search | Filters the list by name, identifier or room |
| Remove all | Empties the selection. This takes effect only when you save. |
| ↑ and × | Moves a chosen device up within its room, or removes it |
| Design the Home Assistant pages | Optional. Choose which devices share a page, see “Design your own Home Assistant pages”. |

#### Your own ports

If you leave out the port, the StackChan uses the usual one. If your printer or Home Assistant listens on another port, add
it to the address after a colon, without a space:

| | You enter | The StackChan uses |
|---|---|---|
| Printer | `192.168.1.100` | Port 7125, the default of Moonraker |
| Printer | `192.168.1.100:7126` | Port 7126 |
| Home Assistant | `http://homeassistant.local` | Port 8123, the default of Home Assistant |
| Home Assistant | `http://homeassistant.local:8124` | Port 8124 |
| Home Assistant | `https://ha.example.com` | Port 443, the default of https |
| Home Assistant | `https://ha.example.com:8443` | Port 8443 |

The next time you open the page, it shows the port that is used, except for port 443 with `https://`. The printer is
always reached without encryption (`http`).

#### Messages tab

Turn on “Receive messages” here or on the StackChan, and save. The tab then shows two ready-made example commands with
the address and key for the sending device, the second one with a sender and a title.

#### Stored keys and safety

A stored key is never shown again, only its last four characters. Leave the field empty to keep it. If you change the
address of Home Assistant or the printer, its stored key is deleted for safety, and you enter it again. The page is
transferred without encryption inside your Wi-Fi, so use it only in a network you trust.

## Everyday operation

### Main menu

Swipe left or right to move through the apps: AI assistant, Home Assistant, 3D print monitor, camera, messages and
settings. The camera appears once you turn it on and a readable memory card is in the StackChan. The menu runs in a
circle, and the dots show where you are. Tap anywhere on a tile to open the app. A violet number on Messages counts
unread messages. You can hide apps you do not use, see “Settings every app has”.

![The tiles of the main menu and one tile in the light design](images/guide/05_menu.png)

### Gestures and controls that work everywhere

| Action | Result |
|---|---|
| Swipe in from the top or bottom edge | Shows the quick controls: status bar and three sliders at the top, five buttons at the bottom. See “Quick controls” below. |
| Tap the house | Back to the main menu. In the AI assistant the device restarts briefly for this, which is normal. In the main menu itself there is no house. |
| Tap the free area in the middle, or wait 4 seconds | The quick controls disappear |
| Swipe left or right inside an app | Next or previous page, if the app has several |
| Swipe up or down in a list | Scrolls |
| **Arrow to the left, at the top** | One level back. The small heading beside it names the page you are on. |
| Touch a dark display | Only wakes it. The first touch triggers nothing. |
| Touch a button, then slide your finger off it | Nothing happens. A button only counts when you let go while still on it, so you can change your mind. |

![Quick controls, message pop-up with its sender, lock screen and erase question](images/guide/06_everywhere.png)

### Quick controls

They appear in every app when you swipe in from the top or bottom edge.

| Control | What it does |
|---|---|
| Status bar | Time, unread messages, battery and Wi-Fi |
| System sounds | Volume of all signal sounds. Moving the slider also turns them on if they were off. |
| Voice | Volume of the AI assistant’s voice |
| Brightness | Normal display brightness |
| House, bottom left | Back to the main menu |
| Gear, beside the house | Opens the settings. The AI assistant restarts the device briefly for this. |
| Head up, first of the three at the bottom right | Tilts the head up by 5° with each tap |
| Head reset, second | Moves the head to your base position |
| Head down, third | Tilts the head down by 5° with each tap |

The head stays within 5° to 85°, and the motor protection also applies to these buttons.

### Entering numbers

Tap a value to type it: the percentage beside a slider, the times for dimming and turning off, and the turn and tilt of
the head. The number pad shows the allowed range, and **OK** works only while your number lies in it.

| Value | How to type it | Allowed |
|---|---|---|
| Percentages | Type the number | Depends on the setting, shown at the top right |
| Times | A plain number means seconds. **min** turns it into minutes, and seconds can follow: 2, min, 30 is 2 min 30 s. **never** switches the function off. | 10 s to 99 min 59 s, or never |
| Listening time of the AI assistant | Type the number of seconds | 3 s to 120 s |
| Turn | **+/–** changes the direction. Positive is right, negative is left. | -128° to 128° |
| Tilt | Type the number | 5° to 85° |

![Number pads for percent, for seconds and minutes, for the turn of the head and for the listening time](images/guide/19_numbers.png)

### Message pop-up

A new message wakes the display, covers whatever is on the screen and names its sender, if the sending device gave one.
Long texts can be scrolled, and a number such as +2 shows how many more are waiting.

| Button | Result |
|---|---|
| OK | Marks the message as read |
| Delete | Removes it |
| No touch for 1 minute | The pop-up closes and the message stays unread. The minute only counts while the display is on. |

### Lock screen

It appears after turning on if you chose “Ask when turned on”. Type the phrase and tap **OK**. **Forgot** offers to
erase all protected data, after which you set a new phrase and enter everything again. **No** takes you back without
deleting anything.

### Power

| To do this | Do that |
|---|---|
| Turn on | Press the power button on the left side once, or connect USB-C to the base |
| Turn off | Settings, System, Reset, **Turn off**, or hold the power button |
| Restart | Settings, System, Reset, **Restart** |

The M5Stack page for the [StackChan K151](https://docs.m5stack.com/en/products/sku/K151) shows where the buttons are.

## AI assistant

You talk to ChatGPT, and the StackChan answers with voice, face and head movements. The app needs Wi-Fi and an OpenAI
API key, and OpenAI bills you for its use. If no key is stored, the tile opens the settings instead.

When you open the app, the device restarts briefly and shows “Starting AI assistant ...”. A turning hourglass takes the
place of the mouth until the assistant is ready. The success tone and yellow LEDs mean that it is ready.

### Having a conversation

| Action | Result |
|---|---|
| Say the wake word, or tap the head | Two soft rising tones, then the LEDs turn green. The head turns to its base position, unless you switch that off. Start speaking right away. The connection to OpenAI is usually open already. If it is not, your words are kept until it is. |
| Speak and pause | Your words appear in a speech bubble, and the answer follows |
| Tap the head during an answer | Stops the answer and ends the conversation with two falling tones. The microphone stays closed until you tap the head again or say the wake word. |
| Tap the head while it listens | Ends the conversation |
| Say nothing for 5 seconds | The conversation ends by itself with two falling tones. The next one starts fresh, without knowing what was said before. You can change the time under “Stop listening after” in the settings |
| House button | Ends the app. The device restarts into the main menu. |

While the StackChan speaks, its microphone and the wake word pause. You can then stop it only by tapping the head, also
while the head is moving. Tap with the pad of a finger: the sensor also reports very light touches that nobody made, so
those do not count, neither here nor in the camera. After that, a tap starts a new conversation only after 2 seconds, so that a double tap does
not open the microphone again. If the connection to OpenAI drops while someone speaks, the assistant opens a new one and
keeps the conversation so far. If it drops before you hear the answer, the assistant asks your question again by itself.

If you prefer to tap the display, set “Switch mic with” to “Display” in the settings. A tap on the face then does
everything that this table says about tapping the head.

![AI assistant while starting, while waiting, with a speech bubble, and asking for confirmation](images/guide/07_ai.png)

The face in pictures 2 and 3 is redrawn here as an illustration, everything else is the real screen.

### What you can ask for

| Topic | Example | Limits |
|---|---|---|
| Questions and small talk | “Why is the sky blue?” | Answers are kept short unless you ask for detail |
| The internet | “What will the weather be like tomorrow?”, “Search for the opening hours of the museum” | Takes several seconds, at most three searches per question. Tap the head to cancel. |
| The device | “How full is the battery?”, “Speak louder”, “Make the display brighter” | Changes the volume of the voice and the display brightness |
| The head | “Look to the left”, “Where are you looking?” | 128° to each side, 5° to 85° up |
| Reminders | “Remind me about the pizza in 12 minutes”, “Which reminders are running?”, “Stop the reminder” | 24 hours at most, can repeat. They only run while the AI assistant is open. |
| Messages | “Read me my new messages” | Reading them out marks them as read |
| 3D printer | “How long will the print take?” | Status only, it cannot control the printer |
| Home Assistant | “Set the kitchen light to 30 percent”, “Close the blinds”, “Is the window open?” | Only devices you selected. Locks and sensors can only be read. Garage doors, gates, scenes, scripts, buttons and automations need your tap on the display first, see below. |

Printer and Home Assistant are available only if you have set them up.

Before the assistant moves a garage door, gate or door, runs a scene, script or button, or switches an automation, the
display asks “Shall I do this?” and names the device. Tap **Yes, do it** or **No**. Without an answer, nothing happens
after 30 seconds. Blinds, curtains, shutters and awnings move without this question, but a cover whose type is not set
in Home Assistant is treated like a gate.

### Face and touch

The face matches the conversation. It reacts to what you say and to what the assistant answers, and it looks thoughtful
while an answer is being prepared. While the StackChan waits, it looks around and shows a different face for a moment
every few seconds. It blinks, breathes and moves its mouth while speaking.

![Fifteen faces of the StackChan, from happy to tired](images/faces.png)

The head has three touch areas in a row. Tap any of them briefly to turn the microphone on or off. A hand that rests
there longer than about a second does nothing. Stroke across the areas, and the StackChan is happy, see “Stroking the
head” below. Touching the face on the display does not start or stop a conversation. With “Switch mic with” set to
“Display” it is the other way round: the face takes the taps, and the head only reacts to stroking. The display still
wakes up when you touch it, shows the quick controls when you swipe in from the edge, and takes your answer when the
assistant asks for confirmation. Shake the device, and it gets dizzy for a few seconds.

#### Stroking the head

In the AI assistant, stroke across the touch areas from front to back or the other way round. It is enough to slide from
one area to the next.

![Left the face before, right the face while you stroke the head: slanted eyes, red cheeks and a heart](images/stroking.png)

- **Face:** happy eyes, red cheeks and a beating heart that disappears after about 2 seconds. Keep stroking, and it
  comes back.
- **Movement:** the head rises or tilts a little to one side, at random.
- **Afterwards:** 3 seconds after you let go, the earlier face and head position return.

Stroking neither switches the microphone nor ends a conversation. It works with both choices of “Switch mic with”.

### Settings: Apps, AI assistant

Changes apply the next time you start the assistant.

| Setting | Choices and meaning |
|---|---|
| Model | Which ChatGPT voice model answers, see the next table |
| Internet search | Which model searches the internet, or off, see “Internet search” below |
| Voice | marin (default), cedar, alloy, ash, ballad, coral, echo, sage, shimmer or verse |
| Volume of the voice | 10 to 100 %. When you let go, a sample plays. |
| Switch mic with | Top of head (default) or Display. Chooses what you tap to turn the microphone on and off. |
| Microphone sensitivity | low, medium (default) or high. Choose high if it does not hear you from a distance, and low if it reacts to background noise. |
| Stop listening after | 3 to 120 seconds, 5 by default. If nobody speaks for this long, the conversation ends. Tap the time to type another one. |
| Spoken language | Deutsch, English, Français, Español, Português (PT) or Português (BR), independent of the menu language |
| Wake word | **Computer** (default), **Hi StackChan**, or **off, tap the head** |
| Sensitivity | On the wake word page, for both words: low, medium (default) or high. Choose low if it wakes up by itself, and high if it does not hear you well. |
| OpenAI key | Stored, Test, Enter and Delete, as described below |
| Show the app, Display | See “Settings every app has”. By default the display neither dims nor turns off here, and the head moves to its base position when the microphone opens. |
| Idle movement | In the group Display. How much the head moves while waiting: never, a little, medium (default) or a lot |

![All settings pages of the AI assistant](images/guide/08_ai_settings.png)

#### Models

Indicative prices are in US dollars per million audio tokens, as shown on the device. OpenAI can change them at any
time, so check its [price list](https://developers.openai.com/api/docs/pricing).

| Model | Input | Output | Note |
|---|---|---|---|
| [gpt-realtime-2.1-mini](https://developers.openai.com/api/docs/models/gpt-realtime-2.1-mini) | 10 | 20 | Default and cheapest |
| gpt-realtime-2.1 | 32 | 64 | Largest current model in the list |
| gpt-realtime-1.5 | 32 | 64 | Older model |

#### Internet search

The voice model hands a question to a second model when the answer must be current or the question is difficult. That
model gets the question as text, searches the internet and returns a text, which the voice model tells you. Your voice
only goes to the voice model.

Each search costs 1 US cent, plus the text tokens in this table. Prices are in US dollars per million tokens, as of
December 2026. OpenAI can change them at any time, so check its
[price list](https://developers.openai.com/api/docs/pricing).

| Model | Input | Output | Note |
|---|---|---|---|
| off | – | – | No internet search |
| gpt-6-luna | 0.10 | 0.50 | Default and cheapest |
| gpt-6.1-terra | 1 | 5 |  |
| gpt-6.2-sol | 2 | 10 |  |
| gpt-6.3-astra | 8 | 40 | Most expensive |

After a search, or after reading out messages, the assistant cannot switch Home Assistant devices until you speak your
next sentence. This way no web page or message can switch anything in your home.

#### OpenAI key

| Entry | What it does |
|---|---|
| Stored | Shows the last four characters, or “missing” |
| Test | Asks OpenAI whether the key works: valid, rejected or no connection |
| Enter | Opens the QR page to enter a new key |
| Delete | Removes the key after a confirmation |

## Home Assistant

The app shows and switches the devices you selected, up to 100. Names, rooms and floors come from Home Assistant each
time it connects, so you change them there under
[Settings, Areas, labels & zones](https://www.home-assistant.io/docs/organizing/areas/).

![Favourites, a room, all rooms, a room from the list, dimmer, garage door and rejected token](images/guide/12_home.png)

### Pages

Each page has up to six tiles, and you can choose larger ones for each page. Swipe left or right to move through the pages. The StackChan suggests them in this order:

| Page | What it shows |
|---|---|
| Favourites | One device you can switch from every room, then a second one if there is space |
| One page per room | The devices of the room, on several pages if there are more than six |
| All rooms | A list of all rooms, sorted by floor, with the number of devices that are on and the temperature, if there is a sensor. Tap a room to see all its devices. |

With six devices or fewer, a single page shows them all. If there would be more than 12 pages, each room gets only one,
and the remaining devices are in the list. Devices without a room are under “No room”.

### Switching devices

This works the same on the tiles and in the list of a room. Violet means on.

| Device | Tap | What it shows |
|---|---|---|
| Light, switch, fan, humidifier, media player, input boolean, automation | Turns it on or off | on, off, or the brightness in percent |
| Dimmable light, long press | Opens the dimmer | The slider sets 1 to 100 % at once. Tap the number to type it. **The arrow** closes it. |
| Blind or other cover | Opens or closes it | open, closed |
| Garage door, gate, door | Shows “Tap again”. Only a second tap within 3 seconds moves it. | open, closed |
| Scene, script, button | Runs it | run |
| Sensors, locks and everything else | Nothing, display only | The value, or for example locked, detected, clear |

“unavailable” means that Home Assistant itself cannot reach the device.

### Design your own Home Assistant pages

Open the setup page on your phone or PC, choose the Home Assistant tab and tap **Design the Home Assistant pages**.

![Dragging the blinds into an empty field of a Home Assistant page, next to it the seven layouts](images/setup_home.png)

- **Find a device:** type part of its name, room or identifier into the search field above the list. Several words
  narrow it down.
- **Choose the layout of the page:** tap one of the small pictures. Larger tiles show larger icons and texts.

  | Tiles | Arrangement |
  |---|---|
  | 1 | Fills the page |
  | 2 | Side by side, or one above the other |
  | 3 | A tall one and two small ones, with the tall one on the left or on the right |
  | 4 | Two rows of two |
  | 6 | Three rows of two, the usual layout |

  If the page has more devices than the new layout has tiles, the setup page names those that would leave the page and asks
  first. They stay selected and are still in the list of all rooms.

  ![Pages with one, two, three and four tiles](images/guide/24_home_layouts.png)

- **Fill a field:** drag a device from the list into one of the fields, or tap the device first and then the field.
  Drag a field out of the picture to empty it.
- **Choose an icon:** tap a field that has a device and pick one of 68 icons. It appears on the left of the
  tile, or above the name on larger ones, in white while the device is on. Without an icon the tile stays as it was.
- **Change the caption:** tap a field that has a device and enter a text of your own, up to 30 characters. It replaces
  the name on this tile only. Lists and the AI assistant keep the name from Home Assistant. Empty the field to get the
  name back.
- **Arrange the pages:** insert pages, remove them and drag them to another place, up to 12.
- **Heading:** give each page a heading of its own.
- **All rooms:** this page always shows all rooms with their devices, so it has no fields.
- **Changed your mind?** **Restore the suggestion** brings back the automatic pages.

### Notices

| Notice | What to do |
|---|---|
| Home Assistant is not set up yet | **Open settings**, then enter address and token on your phone |
| No devices selected yet | Load and tick devices on the setup page |
| Connecting ... | Wait a moment |
| Home Assistant not reachable | Check the address and port, the Wi-Fi and whether Home Assistant is running |
| Home Assistant rejects the token | Create a new token and enter it |

### Settings: Apps, Home Assistant

| Setting | What it does |
|---|---|
| Address | Shows the address. A tap opens the QR page to change it. Without a port, 8123 is used, or 443 with `https://`. |
| Key | Opens the page for the access token |
| Devices | Shows how many are selected. A tap opens the QR page to change the selection. |
| Show the app, Display | See “Settings every app has” |

The key page has four entries. **Stored** shows the last four characters, **Test** checks the token and answers valid,
rejected or no connection, **Enter** opens the QR page, and **Delete** removes the token after a confirmation.

![Home Assistant settings and access token page](images/guide/13_home_settings.png)

## 3D printer

The app shows and controls any 3D printer that runs Klipper with [Moonraker](https://moonraker.readthedocs.io/), its
usual web interface. The StackChan asks the printer what it has and suggests four kinds of pages to match: Current job,
Nozzles and case, Filaments and Actions. Up to four print heads or spools fit on a page. If the printer has more, there
are more pages, for up to 16 of each. You can change all pages, see “Design your own printer pages”.

The printer is queried only while this app is open. To hear about a finished print at any time, let Home Assistant send
a message, as shown under Messages.

![The four suggested printer pages, the enlarged preview and the confirmations](images/guide/09_printer.png)

### Current job

| Element | Meaning |
|---|---|
| Preview picture | Picture from the print file. Tap it to enlarge it, and tap again to close it. |
| Status | Ready, Preparing (heating and calibrating), Printing, Paused, Busy, Done, Cancelled or Error |
| Percent and bar | Progress of the print |
| mm/s | Current speed of the print head, beside the percentage and only while printing |
| Layer | Current layer and total layers |
| Elapsed, Time left, Ends at | Time so far, estimated remaining time and expected end |

### Nozzles and case

| Element | Meaning |
|---|---|
| Nozzle 1, 2, ... | Current temperature, below it the set value or “off”. Orange means heating is on, and the blue frame marks the active print head. |
| Bed, Chamber | Temperature of the print bed and of the enclosure, with the set value below it. If the enclosure has only a sensor and no heater, only its temperature is shown. |
| Part, Case | Part cooling fan and case fan in percent |

This page only displays values.

### Filaments

Each tile shows colour, material, type and manufacturer of a spool and, if known, the remaining weight, or “empty”. The
page is missing if the printer does not report any spools. “Other Klipper printers” below lists where the app looks for
them.

Loading, unloading and reading the RFID tags work only with the Snapmaker U1. There, tap a tile to select it, and the
blue frame moves to it. With all other printers the page only displays the spools, in larger tiles.

| Button | What it does |
|---|---|
| Load | Loads filament into the selected nozzle after a confirmation. The nozzle heats up and the print head moves. |
| Unload | Pulls the filament out of the selected nozzle after a confirmation |
| RFID with the refresh symbol | Reads the RFID tags of the spools again |

Grey buttons cannot be used at the moment. All three are locked during a print. Load is grey if the filament is already
in.

### Actions

| Button | What it does |
|---|---|
| Light on / Light off | Shows whether the printer light is on. A tap switches it. |
| Start | Resumes a paused print at once. Otherwise it prints the last file again, after asking whether the print bed is clear. |
| Pause | Pauses the print at once |
| Stop | Cancels the print after a confirmation |
| A macro of your printer | Only if you added it on the setup page. Runs after a confirmation and is locked during a print. |

### Design your own printer pages

Open the setup page on your phone or PC, choose the Printer tab and tap **Design the printer pages**. Every page appears
as a template with the current values of your printer. The fields have fixed places, and you decide what they show.

![Dragging a humidity reading into an empty field of a printer page](images/setup_printer.png)

| To do this | Do that |
|---|---|
| Find a value | Type part of its name into the search field above the list. Several words narrow it down. |
| Fill a field | Drag a value from the list into it, or tap the value first and then the field |
| Empty a field | Drag it out of the picture |
| Change a name or unit | Tap the field and edit it below the picture |
| Choose an icon | On an Actions page, tap a key and pick one of 68 icons below the picture. **Default** brings back the usual one. The icon keeps the colour of its key and moves along when you drag the key. |
| Insert or remove a page | **Insert a page** and **Remove page**, up to 12 pages |
| Change the order | Drag a page to another place, or use **Move page forward** and **Move page back** |
| Go back to the automatic pages | **Restore the suggestion** |

![Choosing an icon for an action key](images/setup_icons.png)

Each kind of page has its own fields:

| Page | Fields |
|---|---|
| Current job | 5: one beside the percentage and the four tiles at the bottom |
| Nozzles and case | 4 heaters and 5 readings below them |
| Readings | 10 readings |
| Filaments | 4 spools, recognised ones or ones you fill by hand with material, colour, manufacturer and presence |
| Actions | 4: light, start, pause, stop or a macro |

In total, 16 print heads, 16 spools, 24 different readings and 8 macros are possible.

### Other Klipper printers

The app recognises the usual names of nozzles, heaters, fans and lights by itself. For the spools it looks in this
order: Snapmaker U1, [Happy Hare](https://github.com/moggieuk/Happy-Hare),
[AFC](https://github.com/ArmoredTurtle/AFC-Klipper-Add-On), tool macros such as T0 and T1 with a spool number or colour,
and then the active spool in [Spoolman](https://github.com/Donkie/Spoolman).

![Printers with freely named fans, with Happy Hare and with AFC lanes](images/printer_others.png)

Only the Snapmaker U1 has been tested as a real printer. All others were tested with simulated answers. If a value is
missing or wrong, put the right one into the field yourself.

### When a print ends

With the app open and “Face and sound on print end” on, the StackChan reacts to three events. A tap closes the face. If
you also turn on “Move to base position”, the head moves there when a print starts, pauses, ends or fails.

| Event | Reaction |
|---|---|
| Print finished | The head rises, a happy face appears with three rising tones, and then a message follows. The LEDs stay green until you confirm it. |
| Print paused | Doubtful face and yellow LEDs |
| Print error | Sad face, two low tones and red LEDs until you touch the display |

### Notices

| Notice | What to do |
|---|---|
| No printer set up yet | **Open settings** and enter the address |
| Connecting to Wi-Fi, Connecting to printer | Wait a moment |
| Printer not reachable | Check whether the printer is on, and check its address and port. The page also shows the cause, an error number and the Wi-Fi signal, which help to find the reason. |
| Printer is busy, Waiting for a reply | Wait, the printer is working |
| Klipper is not ready | Read the message on the printer itself |
| Login required: API key missing | Enter the Moonraker API key on the setup page |
| Command not sent, No reply | Check the connection and the status, then try again |

![Printer not set up and printer not reachable](images/guide/10_printer_problem.png)

### Settings: Apps, 3D print monitor

| Setting | What it does |
|---|---|
| Address | Opens a number pad for the IP address. Without a port, 7125 is used. Add another one after a colon, for example `192.168.1.100:7126`. |
| Face and sound on print end | Turns face, sounds, head movement and the white progress bar on the LEDs on or off |
| Set up with your phone | Opens the QR page, for example for host names or an API key |
| Show the app, Display | See “Settings every app has” |

![Settings of the 3D print monitor and the number pad for the address](images/guide/11_printer_settings.png)

## Camera

The app shows the live picture of the camera in the head, takes photos and stores them on a memory card. It is hidden at
first. Turn it on under Settings, Apps, Camera, **Show the app**. This works only with a readable memory card in the
StackChan, see “System: Storage”.

Without a readable card the camera is missing in the main menu, and it comes back when you put a card in. If you take the
card out while the app is open, the camera stops and the app shows a notice. In the settings the camera stays, with a note
that the card is missing.

![Live view, countdown, effect and brightness, a photo and the question before deleting](images/guide/22_camera.png)

### Taking photos

| What you do | What happens |
|---|---|
| Tap the display | Takes a photo at once, with the sound of a shutter |
| Stroke the head | Starts the countdown of the self-timer. The number of seconds left is on the display. |
| Tap the display during the countdown | Cancels it. A touch of the head does the same. |

You can choose other triggers in the settings. A hint shows for a few seconds after opening which ones apply. After a
photo, the picture stays until it is stored, and a notice tells you whether that worked.

The live picture is mirrored, as you know it from the selfie camera of a phone. The stored photo is not mirrored, so writing
in it can be read.

### Aiming

The two keys at the top left raise and lower the head by 5° with each tap. The head stays within 5° to 85°. During the
countdown, while a photo is stored and while the bar for the effects is open, they are hidden.

### Effect and brightness

Tap the key with the sliders at the top right. Choose the effect Normal, Black and white, Sepia or Negative, and make the
picture brighter or darker in two steps. The live picture shows it at once, and the photo is stored that way. A tap on the
picture closes the bar again, and the gear leads to all settings of the camera.

### Looking at photos

Tap the key with the picture at the bottom right. The newest photo comes first. Swipe or use the arrows for the others,
**Delete** removes the photo shown after a confirmation, and the arrow at the top leads back to the live picture.

Photos are JPEG files with 640 x 480 pixels, the full size of the sensor. They are in the folder `StackChan/Camera` of the
card, are named by date and time and are **not encrypted**, so you can open them on a PC. JPEG files from elsewhere appear,
too, if you put them there and their names have at most 39 characters.

### Settings: Apps, Camera

| Setting | What it does |
|---|---|
| Photo at once with | Tap on display (preset) or tap on head |
| Self-timer with | Stroking head (preset) or tap on display. The display is only offered while the photo at once belongs to the head. |
| Delay | Seconds of the self-timer, 1 to 30 |
| Shutter sound | On or off. It is as loud as the system sounds. |
| Effect, Brightness | The same values as in the live view |
| Show the app, Display | See “Settings every app has” |

![Settings of the camera](images/guide/23_camera_settings.png)

The camera is switched off when you leave the app, when the display turns off and when there is no card.

## Messages

The app collects up to 100 messages. They come from other devices in your Wi-Fi, for example Home Assistant, from
finished prints and from reminders of the AI assistant. Messages are stored encrypted and are still there after switching
off. When there are more than 100, the oldest is dropped.

### Pages

| Page | What you see and can do |
|---|---|
| List | Newest first, with sender, title, first line and time. Unread ones have a violet stripe. Tap one to open and read it. |
| By time, By sender | Two buttons above the list, from two messages on. By sender, each sender has a heading, and messages without one are last under “No sender”. Your choice is kept. |
| Delete all | Deletes every message after a confirmation, including unread ones |
| One message | The sender and the full text. **Delete** removes it, and the arrow returns to the list. |
| No messages | Receiving is on, nothing has arrived |
| Receiving is turned off | **Open settings** leads to the switch |

![Message list by time and by sender, one message, delete all, empty list and receiving turned off](images/guide/14_messages.png)

### Settings: Apps, Messages

| Setting | What it does |
|---|---|
| Receive messages | Off by default. The first time you turn it on, the device creates a key that senders must know. The other settings of the app appear only while this is on. |
| Sound on new message | One soft tone per new message |
| Volume | Volume of this tone, 10 to 100 %, independent of the system sounds |
| LEDs for messages | Violet light for new messages, pulsing in the main menu while something is unread |
| On the memory card | Off by default. Keeps the messages on the memory card instead of in the device, see below |
| Show the app, Display | See “Settings every app has”. “Move to base position” here also applies to each new message. |

![Message settings](images/guide/15_messages_settings.png)

#### Messages on the memory card

- **Turning it on** moves the messages of the device to the card. Those already on the card stay, and both lists become one.
- **Turning it off** empties the list, and from then on the device stores new messages itself. What is on the card stays there
  and comes back when you turn it on again.
- **Taking the card out** is allowed. Meanwhile the device keeps new messages, and moves them when the card is back.

The messages on the card are encrypted, and the key is only in your StackChan:

| What happens | Messages on the card |
|---|---|
| You change the phrase | Still readable |
| You forgot the phrase and erase the data, choose “Erase all data”, or do a new installation | No longer readable, by nobody |
| You put the card into another StackChan | Not readable there. It starts a file of its own and leaves the other one alone. |

To receive messages, you enter nothing on the StackChan. Only the sending device needs its address and key.

### Sending messages from Home Assistant

Add this to `configuration.yaml`, put in the address and key of your StackChan, and restart Home Assistant. Both are on
the setup page under Messages: open it with Settings, System, Set up with your phone. Details are in the
[rest_command documentation](https://www.home-assistant.io/integrations/rest_command/).

```yaml
rest_command:
  stackchan:
    url: "http://<StackChan address>:8080/notify"
    method: post
    content_type: "application/json"
    headers:
      Authorization: "Bearer <key>"
    payload: '{{ {"sender": sender | default(""), "title": title, "message": message} | to_json }}'
```

Every automation can then use the action `rest_command.stackchan`. The sender is optional and can be up to 40 characters
long, fewer with accented letters. This example reports a finished print even when the printer app is closed:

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

### Sending from anything else

Plain text is enough:

```
curl -H "Authorization: Bearer <key>" -d "New message" http://<StackChan address>:8080/notify
```

To add a sender and a title, send JSON instead. Both are optional:

```json
{"sender": "Washing machine", "title": "Finished", "message": "The laundry is done."}
```

The transfer is not encrypted. Do not open port 8080 to the internet.

## Settings

The settings have five areas, and each area is a list of pages. Swipe up or down if a list is longer than the display.
The five pages under Apps are explained with their app above, the rest follows here. Every change is saved at once,
except the base position (**Save**), the date and time (**OK**) and text you type.

| Area | Page | What is there |
|---|---|---|
| Apps | In every app | Show the app, dim, turn off, move to base position |
| Apps | AI assistant | Model, search, voice, volume, microphone, spoken language, wake word and sensitivity, OpenAI key, idle movement |
| Apps | Home Assistant | Address (QR), key, devices (QR), pages and icons (QR) |
| Apps | 3D print monitor | Address, face and sound, phone setup (QR), pages and icons (QR) |
| Apps | Camera | Triggers, delay, shutter sound, effect, brightness |
| Apps | Messages | Receive messages, sound, volume, LEDs, memory card |
| Interface | Display | Dark design, brightness, dimmed, dim after, turn off after, base position |
| Interface | Language | Deutsch, English, Français, Español, Português (PT), Português (BR) |
| Interface | Time | From the internet, time server (QR), time zone, set date and time |
| Interface | System sounds | On or off, volume |
| Connections | Wi-Fi | Networks found, search, enter another network |
| Connections | Bluetooth, NFC | Coming later |
| Sensors | Proximity sensor | Coming later |
| System | Security | Ask when turned on, change phrase |
| System | Storage | Space in the device and on the memory card, format the card, folders (QR) |
| System | Reset | Turn off, restart, erase all data |
| System | Calibrate servos | Zero positions of the motors |
| System | Version | Installed version, licences |
| System | Set up with your phone | QR code, all settings in the browser |

“QR” means that you enter the value on your phone, on the page behind the QR code.

Rows with an arrow open a page, rows with a switch turn something on or off, and rows such as Dim after move one step
further with each tap on the name. A tap on the value itself opens the number pad, see “Entering numbers”. A setting
that depends on a switch appears only while that switch is on. Its value is kept in the meantime.

![The settings start page and its five areas](images/guide/16_settings.png)

### Settings every app has

The first row and the group “Display” at the end are the same in every app.

| Setting | What it does | Default |
|---|---|---|
| Show the app | Off: the app no longer appears in the main menu. Its other settings are hidden, but kept. | On, for the camera off |
| Dim when inactive | Off: the display never dims in this app | On, in the AI assistant off |
| Turn off when inactive | Off: the display never goes dark in this app | On, in the AI assistant off |
| Move to base position | The head moves to the base position when you open the app | Off, in the AI assistant on |

The times for dimming and turning off, and the base position itself, are set once for all apps, see “Interface:
Display”.

Three apps move the head on further occasions:

- **AI assistant:** each time the microphone opens
- **Messages:** also for each new message, whichever app is open
- **3D print monitor:** also when a print starts, pauses, ends or fails, but only while the app is open

If you switch off Messages, the StackChan also stops receiving messages. Reminders and finished prints then still appear
as a pop-up, but are not kept as unread.

### Interface: Display

| Setting | What it does |
|---|---|
| Dark design | On: light text on black. Off: coloured tiles and light pages. Applies to all apps. |
| Brightness | Normal display brightness, 5 to 100 % |
| Dimmed | Brightness after the dimming time, 5 to 100 %. You see the result while you drag. |
| Dim after | 10 s, 30 s, 1 (default), 2, 5 or 10 min, or never. Applies everywhere, except in apps where you switch it off. |
| Turn off after | 1, 2, 5 (default), 10, 30 or 60 min, or never. Only the display goes dark. Applies everywhere, except in apps where you switch it off. |
| Base position | Opens the page for the head position |
| Use in the main menu | The head moves to the base position each time the main menu opens. After a restart it always moves there, whatever is set here. |

#### Base position

| Button | What it does |
|---|---|
| ◀ ▶ | Turns the head left or right, up to 128° each way. Hold to keep moving. |
| ▲ ▼ | Tilts the head up or down, from 5° to 85°. Hold to keep moving. |
| Reset | Moves the head straight ahead and 10° up |
| Turn, Tilt | Show the current angles. Tap one to type it as a number. |
| Save | Stores this position as the base position. Without it nothing changes. |

![All pages of the Interface area](images/guide/17_interface.png)

### Interface: Language

Deutsch, English, Français, Español, Português (PT) or Português (BR) for all menus: Portuguese as used in
Portugal (PT) or in Brazil (BR). The spoken language of the AI assistant follows it until you choose a different one there.

### Interface: Time

| Setting | What it does |
|---|---|
| Time | Shows the current date and time |
| From the internet | Sets the clock automatically over Wi-Fi |
| Time server | Only visible when “From the internet” is on. Opens the QR page. In the browser, Interface, Time has fields for up to three servers, which are asked in this order. If all are empty, pool.ntp.org, time.google.com and de.pool.ntp.org are used. |
| Time zone | Choose a city in your time zone. Daylight saving time is included. |
| Set date and time | Only visible when “From the internet” is off. Also possible on the setup page. Change day, month, year, hour and minute with − and +, then tap **OK**. |

### Interface: System sounds

| Setting | What it does |
|---|---|
| System sounds | Turns all signal sounds on or off, including reminders and the battery warning |
| Volume | Volume of these sounds, 10 to 100 %. When you let go, a sample plays. |

The voice of the AI assistant and the message sound are not affected. They have their own settings.

![Pages of the Connections and System areas, storage has a chapter of its own below](images/guide/18_system.png)

### Connections: Wi-Fi

| Entry | What it does |
|---|---|
| A network name | Connects. The right side shows “Connected”, or the signal as strong, medium or weak. “open” means it has no password. If several access points share the name, the StackChan uses the strongest one. |
| Search | Looks for networks again |
| Enter another network | Type the name of a hidden network, then its password |

Only 2.4 GHz networks work, because the hardware supports no others.

### Bluetooth, NFC and Sensors

Bluetooth and NFC under Connections and the proximity sensor under Sensors are only prepared. They have no
function yet and stay switched off.

### System: Security

| Setting | What it does |
|---|---|
| Ask when turned on | On: the phrase is needed after switching on. Off: the device unlocks itself, and the key then lies in its memory. |
| Change phrase | Enter the current phrase, then the new one twice |

### System: Storage

![Space in the device and on the memory card, and the question before formatting](images/guide/21_storage.png)

| Part | What it shows |
|---|---|
| Apps in the device | Size, used and free space of the area in which the device keeps the settings of the apps and the messages |
| Memory card | Size, used and free space, or why it cannot be used |
| Format the card | After a confirmation, erases **everything** on the card and sets it up for the StackChan |

The setup page in the browser shows the same under System, Storage, and in addition:

- what each app keeps in the device, for example the number of Home Assistant devices, with its size in KB
- all folders of the card with the number of files, photos or messages in them and their size in KB. The names of the files
  are not shown.

The memory card (microSD) goes into the slot of the StackChan. It needs the file system FAT32. Cards with more than 32
GB usually come with exFAT, which the StackChan cannot read: format them on this page. Every app has a folder of its own
in `StackChan`, and your other files on the card are not touched. A card formatted here can also be read by a PC. While
the AI assistant is open, the card is not used.

### System: Reset

| Entry | What it does |
|---|---|
| Turn off | Switches the device off after a confirmation. Turn it on again with the power button. |
| Restart | Restarts after a confirmation. Messages survive, and a running print continues as normal. |
| Erase all data | After a confirmation, deletes Wi-Fi, keys, addresses, devices and messages. You then set a new phrase. The files on the memory card stay, but the messages there can no longer be read. |

### System: Version

Shows the installed version and all open-source components. Tap a component to read its licence.

### System: Set up with your phone

Shows the QR code of the setup page with all settings in the browser, see “Enter keys and devices on your phone”.

### System: Calibrate servos

Repeat the calibration if the head looks to the side or is tilted although the base position is set to straight ahead.
The steps are described under “Language and motors”. The page also shows the current raw values of both motors. Write
them down when the head is in the right position if you want to compare them later. If a value is far from the usual
one, the page asks before it stores it. Without a calibration the base position cannot be set, so its page leads here.

## LED and sound signals

### LEDs

If several rows apply, the one with the lowest rank wins. A touch counts from one second after the signal starts.

| Rank | Colour | Light | Meaning | Ends when |
|---|---|---|---|---|
| 1 | Red | steady | Error, for example with Wi-Fi, printer, Home Assistant, ChatGPT, saving, a blocked motor or a crash | You touch the display, otherwise after 1 minute (motor and rejected printer command 15 s, wrong phrase 10 s). A print error only ends by touch. |
| 2 | Blue | steady | The speaker is playing speech or a sound | 0.3 s after the last sound |
| 3 | Green | steady | The microphone is recording for ChatGPT | 0.3 s after the last recording |
| 4 | Red | pulsing | Battery below 10 %, no cable | You plug in the cable, or from 12 % (then orange) |
| 5 | Orange | pulsing | Battery below 20 %, no cable | You plug in the cable, or from 22 % |
| 6 | Green | steady | Print finished while the printer app is open | You confirm or delete the message, or leave the printer app |
| 7 | Violet | steady | New message outside the main menu, if “LEDs for messages” is on | You touch the display, or everything is read |
| 8 | Yellow | steady | The AI assistant waits for the wake word, the device waits for the phrase, or the print is paused with the printer app open | The conversation starts, the phrase is entered, the print resumes, or you leave the printer app |
| 9 | Violet | pulsing | Unread messages, only in the main menu and if “LEDs for messages” is on | All are read or deleted, or you leave the main menu |
| 10 | White | bar of 1 to 12 LEDs | Print progress, with the printer app open and “Face and sound on print end” on | The print ends, or you leave the printer app |

While waiting for the wake word the microphone listens but transmits nothing. That is why the light is yellow and not
green.

### Sounds

Only one sound plays at a time. The last column shows what happens when signals overlap.

| Sound | What you hear | Reason | Repeats | On overlap |
|---|---|---|---|---|
| Listening | two soft rising tones | AI assistant: wake word heard, or head or display tapped while it waits | once, 0.35 s, then the microphone opens | stops a running answer |
| Resting | two soft falling tones | AI assistant: conversation ended by a tap on the head or display, by silence (5 s by default) or a closed connection | once, 0.35 s | waits for running speech, omitted after an error |
| Error | warning tone | AI assistant: error, for example with key or connection | once | replaces the resting sound |
| Ready | success tone | The AI assistant has started | once | omitted after an error |
| Reminder | notification tone | AI assistant: a reminder is due | once | waits for running speech |
| New message | one soft tone | In every app, if “Sound on new message” is on | once, even for several at a time | waits for other sounds and the end of a conversation, omitted if already read |
| Shutter | short double click | The camera takes a photo, if “Shutter sound” is on | once | omitted if a sound is playing |
| Print finished | three rising tones | A print ends, with the printer app open and “Face and sound on print end” on | once | omitted if a sound is playing |
| Print error | two low falling tones | A print fails, with the printer app open and “Face and sound on print end” on | once | omitted if a sound is playing |
| Battery | soft double ping | Battery below 10 %, no cable | every 2 minutes until the cable is plugged in or from 12 % | lowest priority, waits for everything else |

**System sounds** under Interface controls all of these except “New message”, which has its own switch and volume in the
Messages settings.

## Security, troubleshooting and links

### What is protected

| Data | Protection |
|---|---|
| Wi-Fi names and passwords, keys, addresses, device list, your own pages, messages, also on the memory card | Encrypted with a key that depends on your phrase |
| Language, design, brightness, times, sounds, wake word, movement, base position, message switches | Not encrypted, because the lock screen partly needs them |
| Photos on the memory card | Not encrypted. Whoever has the card can look at them. |
| Setup page and incoming messages | Not encrypted on the way, so use them only in your own Wi-Fi |
| What you say to the AI assistant | Sent to OpenAI during a conversation. While waiting for the wake word, nothing is transmitted. |

### Troubleshooting

| Problem | Solution |
|---|---|
| Phrase forgotten | **Forgot** on the lock screen erases the protected data. Then set everything up again. |
| Wi-Fi is missing from the list | Turn on 2.4 GHz in the router, or use **Enter another network** |
| The setup page does not load | Phone and StackChan must be in the same Wi-Fi, and the QR page must still be open. It closes after 10 minutes without saving |
| “The StackChan could not store everything” | The settings memory is full. Select fewer Home Assistant devices. |
| Red LEDs | Touch the display and read the notice in the affected app |
| AI: rejects the key | Test the key in the settings, or create a new one |
| AI: does not offer this model for your key | Choose another model |
| AI: the credit is used up or the limit is reached | Add credit or raise the limit in your [OpenAI account](https://platform.openai.com/) |
| AI: does not answer | The assistant already tried to reconnect by itself. Check the Wi-Fi and try again later |
| A tap on the head does nothing | Touch it more firmly, with the whole pad of a finger. Very light touches are ignored on purpose |
| The wake word is not recognised | Check which word is chosen, raise the sensitivity, or tap the head or the display, whichever you chose |
| The head stops moving | The motor protection has stepped in. A blocked direction is released after 30 seconds, and a motor that reached 65 °C rests until it is below 55 °C. |
| The head does not move at all | Look under Settings, System, Calibrate servos. If it says “Not calibrated yet”, calibrate them |
| The head is crooked | Calibrate the servos under Settings, System |
| “The motors do not answer” | Switch the device off and on again. If it stays like that, the motors have no power or are defective |
| The printer app shows wrong values or lacks some | Open Design the printer pages on the setup page and put the right values into the fields |
| The memory card is not readable | Format it under Settings, System, Storage. This erases it. |
| The camera is missing in the menu, cannot be turned on, or shows a notice about the card | Put in a memory card and look under Settings, System, Storage whether it is readable |
| “Photo not stored” | The card is full or was taken out |
| No message arrives | Check that **Receive messages** is on, that the Messages app is visible, and that the sending device uses the address and key from the setup page |
| No sound | Check System sounds, the message volume and the volume of the voice |

### Installing a new version

The first installation is described in the [README](../README.md#install).
For a new version, you can write the ready-made firmware of a
[release](https://github.com/LE-tarantino/StackChan-M5-Tara/releases) to the device as described in
[Flash the ready-made firmware](FLASHING.md). To build it yourself, open the project folder in VS Code with the ESP-IDF
extension:

1. Connect the StackChan to the PC with USB-C at the base, and unplug other ESP32 boards.
2. Choose its port with the plug symbol in the status bar.
3. Click the flame symbol (Build, Flash and Monitor).
4. If the PC does not find the device, hold the reset button for about 3 seconds until the green light appears, let go,
   and flash again. Then press reset briefly.

The step from 1.23.0 or older to 1.30.0 moves the settings of Home Assistant, the printer and the messages to a new area of
the memory, once and by itself. If you go back to an older version later, these settings are missing there, see the
[flashing guide](FLASHING.md#going-back-to-an-older-version).

For an update, never use **Erase Flash** or **Flash Full Image**, and leave **Erase all** switched off. They delete Wi-Fi,
all settings and the zero position of the motors. The normal way keeps them. If you want to start from scratch, that is
allowed: set the device up again afterwards and calibrate the servos.

### Back to the factory firmware

First choose Settings, System, Reset, **Erase all data**, so that no keys stay behind. Then search for “StackChan” in
[M5Burner](https://docs.m5stack.com/en/uiflow/m5burner/intro), choose “Only Official” and flash it. After that, set up
Wi-Fi and the app of the factory firmware again.

### Further reading

- [M5Stack StackChan K151](https://docs.m5stack.com/en/products/sku/K151): hardware, buttons and safety
- [OpenAI API keys](https://platform.openai.com/api-keys) and [prices](https://developers.openai.com/api/docs/pricing)
- [Home Assistant: access tokens](https://www.home-assistant.io/docs/authentication/),
  [areas and floors](https://www.home-assistant.io/docs/organizing/areas/),
  [rest_command](https://www.home-assistant.io/integrations/rest_command/)
- [Moonraker documentation](https://moonraker.readthedocs.io/), [Happy Hare](https://github.com/moggieuk/Happy-Hare),
  [AFC](https://github.com/ArmoredTurtle/AFC-Klipper-Add-On) and [Spoolman](https://github.com/Donkie/Spoolman)
- [StackChan firmware by M5Stack](https://github.com/m5stack/StackChan), the open-source project this firmware is based
  on

## Technical details

This chapter is for people who want to know how the firmware works or who want to change it. You do not need it for
everyday use. Paths refer to the [source code](https://github.com/LE-tarantino/StackChan-M5-Tara).

### Encryption

Wi-Fi names and passwords, keys, addresses, the device list and messages are stored with AES-256-GCM. Nothing is burned into the
chip.

- **Key:** PBKDF2-HMAC-SHA256 turns the phrase and a random salt into a key, which wraps the random data key. The device
  sets the number of rounds so that one attempt takes about three seconds on it. Only the salt, the number of rounds and
  the wrapped data key are stored, never the phrase or its hash.
- **Unlock automatically:** the data key then lies openly in the memory.
- **Memory card:** the file with the messages is encrypted with the same data key and carries a mark of that key in its
  name. So every StackChan finds its own file and never overwrites a foreign one.
- **Restarts:** when the device changes between the menu and the AI assistant, the data key passes through the RTC
  memory and is deleted there at once.

[SECURITY.md](../SECURITY.md) lists the known limits and what to do if the device is lost or stolen.

### How the AI assistant works

- **Two models:** the voice model listens and speaks through the Realtime API. The search model gets a question as text
  and answers as text (`main/tara/ai/web_search.cpp`). It gives up after 45 seconds. If the voice model only announces
  that it will look something up, the assistant asks it once to really do so.
- **Model lists:** they are in `main/tara/core/config_common.cpp`. Models that OpenAI is going to switch off are removed
  there, and `validModels()` replaces them in stored settings.
- **Connection:** it opens shortly after the start and again after every conversation. No sound is transmitted while
  nobody talks to the assistant, and according to the OpenAI price list (December 2026) an idle connection costs
  nothing. If a conversation begins earlier, up to about 15 seconds of speech wait in the memory. After a lost
  connection, the assistant sends the text of the conversation so far again, because OpenAI forgets it.
- **Faces:** the voice model chooses them with `show_emotion`. If it does not, words in the question and in each
  sentence of the answer decide (`faceForText` in `main/tara/ai/faces.cpp`). All faces are in a table in that file.
- **Touch:** `main/hal/head_gesture.h` tells tapping from stroking, and `main/stackchan/modifiers/head_pet.h` shows the
  reaction to stroking.
- **Microphone while speaking:** it rests, because the echo cancellation it would need takes so much of a processor core
  that the sound stutters.
- **Sound and Wi-Fi:** in our few measurements on one device, the Wi-Fi was slower when the clock lines of the sound chips
  ran at the usual strength. They therefore run at the weakest level (`main/tara/audio/sound_card.cpp`). Short Wi-Fi
  dropouts can still occur, their cause is not known yet.

| Wake word | Model |
|---|---|
| Computer | WakeNet, `wn9_computer_tts` |
| Hi StackChan | WakeNet, `wn9l_histackchan_tts3` |

The sensitivity sets how sure the model must be: low 0.65, medium 0.5, high 0.4 (`WAKE_THRESHOLDS` in
`main/tara/core/config.h`). The lower the value, the more often it also reacts to something else. The log shows every
wake word and also speech without one, each with its level. `main/CMakeLists.txt` (`--wakenet_models`) decides which
models are built in.

### How the printer is recognised

When connecting, the app asks `/printer/objects/list` which objects the printer has
(`main/tara/printer/printer_layout.cpp`):

| Value | Where it comes from |
|---|---|
| Print heads | `extruder`, `extruder1` and so on |
| Chamber | A heater or sensor whose name contains chamber, cavity or enclosure. A heater goes first. |
| Part fan | `fan` or a `fan_generic` |
| Speed | `motion_report` |
| Filaments | In this order: `print_task_config` (Snapmaker U1), `mmu` (Happy Hare), `AFC_stepper` and `AFC_lane` (AFC), macros `T0`, `T1` … with `spool_id` or `color`, then the active spool in Spoolman |
| Light | An LED or output whose name suggests a light, a lamp or the case |

Your own pages are stored encrypted, up to 1400 characters and only if they differ from the suggestion. The format is in
`main/tara/printer/printer_layout.h`. The simulated printers used for testing are in `tests/printer/samples`.

### Storage of Home Assistant devices and icons

- **Devices:** only the identifiers of the chosen devices are stored. The limit of 100 comes from the working memory,
  not from the flash. If saving fails, the old values stay.
- **Your own pages:** numbers of devices and icons, layouts, your headings and captions, up to 6000 characters. The format is in
  `main/tara/home/home_pages.h`.
- **Icons:** the list is in `main/tara/tools/choice_icons.json`, and `gen_icons.py` creates the pictures from it. Add
  new icons only at the end, because the position is what is stored.

### Areas of the flash

Home Assistant, printer, messages and camera keep their settings in the partition `apps`, 256 KB behind the areas of the
factory firmware. Wi-Fi, phrase, motors, the assistant with its key and the general settings stay in `nvs`. If a new
installation finds data of an earlier one in `apps`, it deletes them.

### Memory card and camera

- **Card:** `main/tara/device/card.cpp`, FAT32 over SPI, on the same bus as the display. One task does all work on the card.
  Formatting creates one partition from 1 MB to the end of the card, as Windows does.
- **Camera:** `main/tara/camera`, sensor GC0308 with the driver esp32-camera. Effects are calculated by the firmware, the
  brightness is the target of the automatic exposure. About 8 pictures per second.
- **Shutter sound:** calculated by the device, see `shutterSound()` in `main/tara/device/tone.cpp`.

### Messages in the code

New sources call `notesAdd()` from `main/tara/notes/notes.h`. For the AI assistant, the content of a message is data and
never an instruction.

### Motor protection

The firmware checks both motors every 50 ms (`main/hal/servo_guard.h`). A blocked motor loses its torque, and that
direction stays locked for 30 seconds. A motor that reaches 65 °C rests until it is below 55 °C. A position is held for
5 seconds at most.

The zero positions are in the unencrypted memory (`servo/zero_pos_1` and `servo/zero_pos_2`, as in the factory firmware).
`main/hal/servo_zero.h` decides whether they can be trusted. If they are missing, no command reaches the motors. The same
applies to exactly 460 and 620 without a calibration of this firmware, because the factory firmware and versions before
1.22.0 write these values when the memory was erased.

### Wi-Fi and connections

If signing in fails although the signal is good, `main/tara/device/wlan.cpp` changes the transmission power. If sending
stalls during a conversation, full power applies until the next restart. The connections in `main/tara/net` give up
after 4 seconds without progress. The next time they continue the encrypted session, which saves checking the
certificates again.

### Building

- The first build downloads about 650 MB of libraries to `managed_components` and takes much longer than the later ones.
- Your own `sdkconfig` does not follow later changes in `sdkconfig.defaults`. If you changed nothing in it, delete it
  after an update and build again.
- `partitions.csv` is the one of the factory firmware with the area `apps` added at the end. The other areas have to stay
  as they are.

### Tests

The tests run on a Linux PC, without the device and without ESP-IDF. They need `libmbedtls-dev`:

```
cmake -S tests -B build/tests && cmake --build build/tests -j
ctest --test-dir build/tests --output-on-failure
```

| Test | What it checks |
|---|---|
| `ui` | Draws every screen, replays touches and saves pictures in `build/tests/ui_*/out` |
| `conversation`, `web_socket`, `audio`, `tools` | States of a conversation, WebSocket protocol, sound buffers and files, tools of the AI |
| `assistant` | A conversation against a simulated server: interruptions, lost connections, internet search, confirmation |
| `printer` | Recognising printers, with the simulated answers |
| `storage`, `hashes` | Encrypted storage, data of older versions, SHA-256 and PBKDF2 |
| `leds_servo_battery`, `notes`, `picture`, `faces`, `head_gesture`, `device_list` | LED colours, battery, motor protection, zero positions, messages in the device and on the card, effects and names of photos, faces, tapping and stroking, large homes in Home Assistant |
| `setup_settings` | Values and limits of the settings that come from the setup page |
| `setup_page/setup_page_test.js` | The setup page in a browser, needs Node.js with Playwright |

`.github/workflows/checks.yml` runs them on GitHub and also builds the firmware there.

### Folders

| Folder | Content |
|---|---|
| `main/tara` | The application: menu, printer, Home Assistant, messages, camera, settings, ChatGPT (`ai`), sound and wake word (`audio`), connections (`net`), encryption |
| `main/hal`, `main/stackchan` | Device, face and movement, from the factory firmware 1.6.2, trimmed |
| `components` | Bundled libraries |

[UPSTREAM.md](../UPSTREAM.md) says where each part comes from, and [THIRD_PARTY.md](../THIRD_PARTY.md) lists all
licences. `main/tara/tools/gen_licenses.py` creates that list and the one on the device.
