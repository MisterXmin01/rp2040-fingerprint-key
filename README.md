# Fingerprint Key

A small USB device that types your passwords when you touch it. It is built from a Waveshare RP2040-Zero and a Hi-Link ZW111 fingerprint sensor.

- **No software needed.** To Windows it is an ordinary USB keyboard, so it also works on the sign-in screen.
- **Only into password fields, if you want.** An optional desktop app, stored on the device, makes it type only while a password field is selected.
- **One finger per password, or several.** For example, right index for Windows and left index for Bitwarden.
- **The setup page is on the device.** It opens in Edge or Chrome, works offline and installs nothing.
- **Setup needs your hand.** You hold the BOOT button and touch an enrolled finger. Every save needs another press of BOOT.
- **Passwords go in, never out.** The device has no command that returns a stored password.

> **Status: early.** Version 0.2.0 works on a first real device, on Windows 11 with the Bitwarden extension in Brave. The automated tests use a simulated sensor and an emulated RP2040. Try it with a throwaway password first, and always keep another way to sign in.

## Build one

You need an RP2040-Zero, a ZW111 with its 6-pin cable, a soldering iron and about half an hour.

**[Wiring and flashing guide](docs/BUILD-GUIDE.md)** takes you from parts to a working device.

![Wiring diagram](docs/images/wiring.svg)

## Use it

| You do | The device does |
| --- | --- |
| Touch with an enrolled finger | Types that finger's password |
| Hold **BOOT** for 3 seconds, then touch an enrolled finger | Opens setup |
| Tap **BOOT** while the page asks for it | Saves your changes |
| Hold **BOOT** for 3 seconds, let go, then hold it for 10 seconds | Erases everything |
| Hold **BOOT** while plugging in | Firmware update mode (this is part of the RP2040) |

The RESET button only restarts the device. The [user guide](docs/USER-GUIDE.md) explains setup, the light colours and the lock screen.

## Two ways to use it

**Without the desktop app** it types wherever the cursor is, on any PC. The finger decides which password.

**With the desktop app** it types only while a password field is selected, and can choose the password by program or website. The app is on the device's own setup drive, installs without administrator rights (or for all users, if you approve it) and never sees your passwords. See [Desktop app](docs/DESKTOP-APP.md).

## How safe is it?

It protects well against malware reading stored passwords, against someone who finds the device and tries their own finger, and against changes made without your hand on it.

It does **not** make the chip itself unreadable. The RP2040 has no protected storage, so a skilled person who has the device can extract passwords that are not protected by a passphrase. Two habits cover most of that risk:

1. **Store your Windows Hello PIN instead of your Windows password.** The PIN is useless without your PC.
2. **Turn on the vault passphrase for your password manager.** Without it, a stolen device does not reveal that password.

Read [SECURITY.md](SECURITY.md) before you trust it with a master password.

## Documentation

- [Wiring and flashing guide](docs/BUILD-GUIDE.md)
- [User guide](docs/USER-GUIDE.md)
- [Security model](SECURITY.md)
- [Desktop app](docs/DESKTOP-APP.md)
- [Building from source and running the tests](docs/BUILDING.md)
- [USB protocol](docs/PROTOCOL.md)

## License

[MIT](LICENSE). The firmware includes the Raspberry Pi Pico SDK (BSD-3-Clause), TinyUSB (MIT) and Mbed TLS (Apache-2.0); see [licenses](licenses/).
