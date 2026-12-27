# Security model

## In one paragraph

Passwords are stored encrypted on the device and never on the PC. Malware on the PC cannot read them out, change them without your hand on the device, or make the device type without your finger. The weak point is the chip: **someone skilled who holds the device can extract every password that is not protected by the vault passphrase.** No firmware can change that on an RP2040.

## What it protects against

| Situation | Protection |
| --- | --- |
| Malware tries to read stored passwords | No command returns them. Setup is a separate USB mode that does not exist until you open it. |
| Malware tries to change settings | Setup needs BOOT and an enrolled finger. Each save needs another press of BOOT. |
| Someone finds the device and touches it | Unknown fingers type nothing. Five failures lock it for 30 seconds, then longer. Unplugging resets that wait, so it slows guessing down but does not stop it. |
| Someone tries to open setup on a found device | It needs an enrolled finger. Erasing is possible, reading is not. |
| Someone copies the flash chip | The vault is encrypted. Half of the key material is a random secret inside the sensor. |
| Someone swaps the sensor for one with their own finger | The vault does not open without the original sensor's secret. |
| Someone fakes "finger matched" on the data wire | The separate touch wire has to agree. This raises the effort but is not cryptographic. |
| The cursor is in the wrong place | With the [desktop app](docs/DESKTOP-APP.md), it types only while a password field is selected and stops when that changes. |
| A stolen device with a vault passphrase | Protected passwords stay encrypted with a key that is not on the device, once it has lost power. |

## What it does not protect against

**Physical attack without a passphrase.** The RP2040 has no secure boot, no protected storage, and a BOOT button that lets anyone load their own firmware. Such firmware can read the flash, ask the sensor for its half of the key and decrypt everything except passphrase-protected passwords. This takes a few minutes and some skill. If you lose the device, change those passwords.

**A tampered device.** Someone with a few minutes alone with it could install firmware that records what you do. If it has been out of your sight with someone you distrust, flash it again and set it up from scratch.

**Malware while a password is typed.** A keylogger sees typed passwords no matter what types them.

**Malware while setup is open.** A password you enter passes through the PC's memory once. Malware running at that moment could read it there, or slip in a change just before you press BOOT. Only open setup on a PC you trust.

**Being forced or tricked.** A fingerprint is not a secret. It can be copied with effort, and a person can be made to touch a sensor.

**Phishing.** Without the desktop app, the device types wherever the cursor is, including on a fake website. With the app, a password chosen only for a certain website is not typed on any other.

**A closed desktop app.** If you allow the Windows sign-in password while the app is not running, that one password is typed wherever the cursor is as soon as the app is closed. Store a Windows Hello PIN there, which is useless without your PC.

## "No passwords stored on the PC"

The setup page is built so that nothing is written to disk:

- It runs from the device's read-only drive. A content security policy blocks all network access.
- It uses no cookies, storage or files.
- The password box is not a browser password field, so browsers do not offer to save it. Autofill and spell checking, which can send text to a server, are off.
- The box is cleared as soon as the password has been sent.

Three things are outside its control:

- **Clipboard history.** Pasting a password can leave a copy there. Type it by hand.
- **Windows memory files.** Windows may write any program's memory to the page file or, when hibernating, to `hiberfil.sys`. Turn on BitLocker, which encrypts both.
- **Browser extensions** you have allowed to access file URLs can read the page.

A text file on the drive was considered for setup and rejected. Editors keep backups, Windows caches and indexes files, and antivirus tools may upload them.

## The desktop app

It is optional, and the device works without it. It uses the Windows interface for screen readers to learn which kind of field has the cursor, and in which program or website. It never reads what a field contains, has no network code, and sends the device two numbers over a one-way connection.

It lives on the device's read-only drive, so malware on one PC cannot replace it and spread to the next. Installed only for you, it is a normal program in your user folder, and malware running as you could replace it. Installed for all users, it is in *Program Files*, where only administrators can change it. In both cases malware running as you could send the device false information. That could make the device type into the wrong field when you touch it. It could not make it type without your finger or reveal stored passwords.

## Cryptography

All primitives come from Mbed TLS 3.6. Nothing is home-made.

- **Vault:** ChaCha20-Poly1305 over the complete vault, including names and settings.
- **Vault key:** HKDF-SHA256 over a random key in flash (new on every save), a random 32-byte secret in the sensor's notepad, the sensor's serial number and the flash chip's ID.
- **Each password** is encrypted a second time and padded, so its length is hidden. It is decrypted only for the moment it is typed, then wiped from memory.
- **Passphrase:** PBKDF2-HMAC-SHA256 with 2,000,000 iterations in the browser. The result unlocks a random key that protects the chosen passwords. An attacker can guess offline without limit, so the strength is that of your passphrase. Five random words are a good minimum.
- **Random numbers:** the RP2040 has no certified generator. The device mixes 32,768 samples of its ring oscillator per request with the SDK's generator and 32 bytes from the browser, and refuses to create keys if the oscillator looks stuck.
- **Saving** writes the new copy, checks that it opens, and then erases the old copy together with its key.

If the sensor has no working notepad, the device falls back to serial numbers only and the setup page says so. Serial numbers are easier to copy.

## Stronger hardware

The RP2350 has signed boot and one-time-programmable memory that could close the physical attack. The Waveshare RP2350-Zero is similar in form. This firmware does not support it yet.

## Not done yet

- No independent review.
- Only light testing on real hardware.

## Reporting a problem

Please use [private vulnerability reporting](https://github.com/MisterXmin01/rp2040-fingerprint-key/security/advisories/new) and not a public issue.
