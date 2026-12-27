# Flash the ready-made firmware

You do not need ESP-IDF for this, only a PC, a USB-C cable and the file `StackChan-M5-Tara-<version>.zip` from the
[releases](https://github.com/LE-tarantino/StackChan-M5-Tara/releases). It is made for the StackChan K151 (CoreS3) only.

> [!WARNING]
> Never erase the whole flash, neither with "Erase Flash" or "Erase all" in the browser nor with `erase-flash`. That deletes
> the zero positions of the servos, your Wi-Fi and all settings. There is deliberately no single image file for address 0x0,
> because it would do the same.

## Before you start

1. Unpack the zip file.
2. Connect the StackChan with USB-C **at its base** and unplug other ESP32 boards.
3. Close other programs that use the port, such as a serial monitor.

The five files belong to these addresses:

| Address | File |
|---|---|
| `0x0` | `bootloader.bin` |
| `0x8000` | `partition-table.bin` |
| `0xd000` | `ota_data_initial.bin` |
| `0x20000` | `stackchan-m5-tara.bin` |
| `0xa00000` | `resources.bin` |

## In the browser

1. Open [esptool-js](https://espressif.github.io/esptool-js/) by Espressif in Chrome or Edge on a PC.
2. In the part "Program", click **Connect** and choose the port of the StackChan ("USB JTAG/serial debug unit").
3. Use **Add File** until there are five rows. Enter the address and choose the file for each row, as in the table.
4. Leave the flash mode, frequency and size at "keep" and **"Erase all" switched off**. Do not click "Erase Flash".
5. Click **Program** and wait until all five files are written.
6. Press the reset button of the StackChan briefly.

## With esptool

Install Python and then esptool 5 or newer:

    python -m pip install --upgrade esptool

Open a terminal in the unpacked folder and replace `PORT`, for example with `COM5`, `/dev/ttyACM0` or
`/dev/cu.usbmodem101`. This is one line:

    python -m esptool --chip esp32s3 --port PORT --baud 460800 write-flash 0x0 bootloader.bin 0x8000 partition-table.bin 0xd000 ota_data_initial.bin 0x20000 stackchan-m5-tara.bin 0xa00000 resources.bin

The StackChan restarts by itself afterwards. If not, press reset briefly.

## If it does not work

- **The port is missing or the connection fails:** hold the reset button for about 3 seconds until the green LED lights up,
  let go and try again. Press reset briefly after flashing.
- **The transfer stops:** use another cable or USB port, or 115200 as the speed.
- **Is the download complete?** `SHA256SUMS.txt` in the zip file lists the checksums.

## Afterwards

Go on with the [first start](https://github.com/LE-tarantino/StackChan-M5-Tara#first-start). An update works the same way,
your settings are kept. To return to the factory firmware, see
[Back to the factory firmware](https://github.com/LE-tarantino/StackChan-M5-Tara#back-to-the-factory-firmware).
