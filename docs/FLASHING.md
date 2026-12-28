# Flash the ready-made firmware

You do not need ESP-IDF for this, only a PC, a USB-C cable and a file from the
[releases](https://github.com/LE-tarantino/StackChan-M5-Tara/releases). The firmware is made for the StackChan K151 (CoreS3)
only.

## Which way?

| | Update | New installation |
|---|---|---|
| File | `StackChan-M5-Tara-<version>.zip` with five files | `StackChan-M5-Tara-<version>-new-installation.bin` |
| Wi-Fi, keys and settings | Kept | Erased. Messages on a memory card can no longer be read |
| Zero positions of the servos | Kept | Erased, you calibrate them at the first start |
| "Erase all" | Must stay **off** | Allowed |
| Right for | A newer version, and coming from the factory firmware | Starting from scratch, or when the memory was already erased |

If you are not sure, take the update.

> [!WARNING]
> The single file for a new installation **always** erases your settings and the zero positions, even with "Erase all"
> switched off. It exists since version 1.22.0. Never erase the flash with an older version: it would move the head with
> zero positions that may not fit your device.

## Before you start

1. Unpack the zip file for an update.
2. Connect the StackChan with USB-C **at its base** and unplug other ESP32 boards.
3. Close other programs that use the port, such as a serial monitor.

These addresses belong to the files:

| Way | Address | File |
|---|---|---|
| Update | `0x0` | `bootloader.bin` |
| Update | `0x8000` | `partition-table.bin` |
| Update | `0xd000` | `ota_data_initial.bin` |
| Update | `0x20000` | `stackchan-m5-tara.bin` |
| Update | `0xa00000` | `resources.bin` |
| New installation | `0x0` | `StackChan-M5-Tara-<version>-new-installation.bin` |

## In the browser

1. Open [esptool-js](https://espressif.github.io/esptool-js/) by Espressif in Chrome or Edge on a PC.
2. In the part "Program", click **Connect** and choose the port of the StackChan ("USB JTAG/serial debug unit").
3. **Update:** use **Add File** until there are five rows. Enter the address and choose the file for each row, as in the table.
   **New installation:** one row is enough, with the address `0x0`.
4. Leave the flash mode, frequency and size at "keep". **Update:** leave **"Erase all" switched off** and do not click
   "Erase Flash". **New installation:** you may switch "Erase all" on.
5. Click **Program** and wait until everything is written. The single file takes longer, because it has about 12 MB.
6. Press the reset button of the StackChan briefly.

## With esptool

Install Python and then esptool 5 or newer:

    python -m pip install --upgrade esptool

Open a terminal in the folder with the files and replace `PORT`, for example with `COM5`, `/dev/ttyACM0` or
`/dev/cu.usbmodem101`. Each command is one line.

**Update:**

    python -m esptool --chip esp32s3 --port PORT --baud 460800 write-flash 0x0 bootloader.bin 0x8000 partition-table.bin 0xd000 ota_data_initial.bin 0x20000 stackchan-m5-tara.bin 0xa00000 resources.bin

**New installation:** replace `<version>`, too.

    python -m esptool --chip esp32s3 --port PORT --baud 460800 write-flash --erase-all 0x0 StackChan-M5-Tara-<version>-new-installation.bin

The StackChan restarts by itself afterwards. If not, press reset briefly.

## After a new installation

The head stays still until you have calibrated the servos. Choose the language, slowly turn the head by hand until the
display is vertical and faces the front (not up), centred between the feet, and tap "Position is right". The
[user guide](USER_GUIDE.md#2-language-and-motors) shows the steps.

## Going back to an older version

Since version 1.30.0, the settings of Home Assistant, the printer and the messages are in an area of the memory that older
versions do not know. If you install 1.23.0 or older again, these settings are missing there, and you enter them again. Wi-Fi,
phrase, OpenAI key and the zero positions of the servos are kept. If you come back to 1.30.0 later, it finds its own
settings again, as long as nothing was erased. What you entered in the older version meanwhile counts more.

## If it does not work

- **The port is missing or the connection fails:** hold the reset button for about 3 seconds until the green LED lights up,
  let go and try again. Press reset briefly after flashing.
- **The transfer stops:** use another cable or USB port, or 115200 as the speed.
- **Is the download complete?** `SHA256SUMS.txt` in the zip file lists the checksums.

## Afterwards

Go on with the [first start](https://github.com/LE-tarantino/StackChan-M5-Tara#first-start). To return to the factory
firmware, see [Back to the factory firmware](https://github.com/LE-tarantino/StackChan-M5-Tara#back-to-the-factory-firmware).
