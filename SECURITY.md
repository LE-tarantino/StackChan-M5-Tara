# Security

## Reporting a problem

Please do not open a public issue for a vulnerability. Use "Report a vulnerability" on the Security tab of this repository
on GitHub, and say which version is affected and how the problem can be reproduced. Only the latest version gets fixes.

This is a hobby project: there is no guaranteed response time and no bounty.

## What is protected

- Wi-Fi names and passwords, access keys, addresses, the list of devices and messages are stored encrypted (AES-256-GCM),
  messages also on the memory card. The key is derived from a phrase that the user chooses. Details are in the [user guide](docs/USER_GUIDE.md#encryption).
- The setup page only runs while its QR code is visible. It needs a six-digit code and never shows stored keys again.
- Receiving messages is off by default and needs a key that the device generates.
- The AI assistant cannot open gates, doors or garages, and cannot start scenes, scripts, buttons or automations, without a
  touch on the display. After text from outside (a web search or received messages) it cannot switch anything until the
  user speaks again.

## Known limits

These are deliberate. Please do not report them as vulnerabilities.

- **Whoever holds the device can take it over.** Secure Boot and flash encryption are not used, because they burn fuses in
  the chip for good. Somebody with access to the USB port can install other firmware and read the flash. The secrets stay
  encrypted there, as long as the device asks for the phrase when switched on and the phrase is a good one.
- **Unlocking automatically gives up this protection.** The key is then stored openly next to the data.
- **A device that is switched on and unlocked keeps the keys in memory.** USB also provides debugging (JTAG), which can read
  memory.
- **Restarts hand over the key.** While changing between menu and assistant, the key is in RTC memory for a moment. The newest
  messages stay there unencrypted until the device is switched off.
- **The setup page and receiving messages use HTTP without encryption.** Anybody who can listen in the same Wi-Fi can read
  keys while they are being entered. Use them in a Wi-Fi you trust, and do not forward the ports to the internet.
- **The connections to Moonraker and Home Assistant are as safe as their addresses.** With `http://` they are not encrypted,
  including the access token.
- **Photos on the memory card are not encrypted,** so that they can be opened on a PC.
- Speech goes to OpenAI during a conversation, and questions for the web search do, too.

## If the device is lost or stolen

1. Delete the OpenAI key at platform.openai.com.
2. Delete the long-lived access token in the profile of the Home Assistant user.
3. Change the Moonraker key, if one was entered.
4. Change the Wi-Fi password, above all if the device unlocks automatically.

Before giving the device away: Settings, System, Reset, "Erase all data".
