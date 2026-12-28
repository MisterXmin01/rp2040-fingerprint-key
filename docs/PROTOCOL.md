# USB and Bluetooth protocol

## Modes

| Mode | Product ID | Interfaces |
| --- | --- | --- |
| Typing | `0001` | Boot keyboard |
| Typing with the desktop app | `0002` | Boot keyboard, output-only HID (usage page `FF00`, usage `2`) |
| Setup | `0003` | HID with 64-byte reports (usage page `FF00`, usage `1`), read-only mass storage |

The keyboard and the setup interface never exist at the same time.

Over Bluetooth the device is a HID-over-GATT keyboard. Report 1 is the keyboard and report 2 the output-only hint report. There is no setup over Bluetooth.

## Hint report

8 bytes, PC to device: `46 4B 02 pp ff 00 00 00`. `pp` is the place: 0 none, 1 Windows is locked, 2 to 8 set up in the app. `ff` is the selected field: 0 none, 1 password, 2 text. Any other content is ignored. A hint expires after 1.5 seconds.

## Setup messages

Messages are split into 64-byte reports:

| Byte | Meaning |
| --- | --- |
| 0 | Bit 7: first report. Bits 0 to 6: sequence number, starting at 0 |
| 1 | Number of data bytes, 1 to 62 |
| 2… | Data. The first report begins with the message length as little-endian u16 |

The PC may send up to 320 bytes per message. A request is a command byte and its parameters. The answer is the command byte with bit 7 set, a status byte (0 = success) and the result. Strings are a length byte followed by UTF-8. `FF` means "none" or "new".

| Command | Parameters | Result |
| --- | --- | --- |
| `01` hello | version `03`, 32 random bytes | version, firmware version, limits (entries, fingers, label, secret, places), layout names |
| `02` state | | layout, options, light (4), passphrase set, unlocked, salt (16), unsaved, binding, Bluetooth, entries, fingers |
| `10` put password | index, flags, name, secret (empty = keep) | index |
| `11` delete password | index | |
| `20` enrol finger | name | index |
| `21` change finger | index, name, 9 password indexes | |
| `22` delete finger | index | |
| `23` cancel | | ends a waiting `20`, `40`, `50`, `51` or `52` |
| `30` options | layout, options, light (4) | |
| `31` new salt | | 16 bytes |
| `32` set passphrase | 32 bytes | |
| `33` unlock | 32 bytes | |
| `34` remove passphrase | | |
| `35` forget passphrase | | deletes protected passwords |
| `40` save | | after BOOT is tapped |
| `41` leave setup | | |
| `50` factory reset | | after BOOT is held |
| `51` pair over Bluetooth | | after both sides confirmed the number |
| `52` forget the paired device | | after BOOT is tapped |

**No command returns a stored password.** The state lists names and flags only.

The 32 bytes for `32` and `33` are PBKDF2-HMAC-SHA256 of the passphrase (UTF-8, NFC) with 2,000,000 iterations and the device's salt.

While waiting, the device sends `E0` (stage, press, total) during enrolment, `E1` (0 = tap, 1 = hold) when it needs the button, and `E2` while pairing (0 = visible to others, 1 = compare the number that follows as little-endian u32).

Bluetooth in the state: 0 = the board has none, 1 = not paired, 2 = paired, 3 = paired and connected.

Options: bit 0 = use the desktop app, bit 1 = allow the Windows sign-in without it. Password flags: 1 = Enter afterwards, 2 = Windows sign-in, 4 = passphrase, 8 = also in text fields. The four light bytes are described by `fk_light_t` in [`core/vault.h`](../core/vault.h).

Status codes are listed as `fk_status_t` in [`core/vault.h`](../core/vault.h).
