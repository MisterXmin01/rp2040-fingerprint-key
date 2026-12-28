# Changelog

## 0.3.0

- **ESP32-S3 boards** (Waveshare ESP32-S3-Zero, Seeed XIAO ESP32-S3) as an alternative to the RP2040-Zero, with the same functions. New, and not yet tried on a real board
- **Bluetooth** with those boards: type on one paired computer, tablet or phone without a cable. Pairing happens in setup and is confirmed with BOOT
- The desktop app now starts through a scheduled task. On some PCs Windows did not run its normal list of startup programs, and the app stayed closed after a restart. Install the new app once to switch over
- The desktop app also works over Bluetooth
- If the sensor needs longer to start than the board, the settings for app mode and light are now loaded as soon as it answers. Before, they were missing until the device was plugged in again
- The download for the RP2040-Zero is now called `fingerprint-key-rp2040-….uf2`
- Passwords and fingers from 0.2.0 are kept

## 0.2.0

- New desktop app: the device types only while a password field is selected, and can choose the password by program or website. It is stored on the device's setup drive and replaces the helper script
- The ring no longer breathes all the time. It is off by default; effect, colour and time until dark can be set
- Entries can be marked for user names (normal text fields) and for the Windows sign-in
- A deleted finger can be enrolled again right away, without saving first
- The wiring guide shows the real wire colours. **Red is ground on this cable**
- Works on a first real device
- Passwords and fingers from 0.1.0 are kept. After you save with 0.2.0, going back to 0.1.0 means setting the device up again

## 0.1.0

First release. Tested with a simulated sensor and an emulated RP2040, not yet on real hardware.

- Types up to 16 passwords with up to 20 fingers, on 12 keyboard layouts
- Setup page served from the device, opened with BOOT and an enrolled finger
- Encrypted vault tied to the board and the sensor
- Optional vault passphrase for selected passwords
- Optional helper script that chooses the password by window
