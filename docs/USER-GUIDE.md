# User guide

## Typing a password

Click into the password field, then touch the sensor. Without the [desktop app](DESKTOP-APP.md) the device types wherever the cursor is, so **look before you touch**. With the app it types only while a password field is selected.

If the PC is asleep, the first touch wakes it and the second one types.

## Opening setup

1. Hold **BOOT** for 3 seconds. The ring breathes purple.
2. Let go and touch an enrolled finger within 15 seconds. The ring turns cyan.
3. Open **SETUP.HTM** on the *FPKEY SETUP* drive in Edge or Chrome.

While setup is open the device is not a keyboard and cannot type. It leaves setup when you click **Finish**, hold BOOT for 3 seconds, pull the plug, or do nothing for 10 minutes. Anything you did not save is discarded.

Only open setup on a PC you trust. The password you enter passes through that PC's memory, just as it does whenever you type it.

## Bluetooth

This needs an ESP32-S3 board. You can pair **one** computer, tablet or phone.

1. Save at least one password and finger first.
2. Open setup **over the cable** and click **Pair** in the Bluetooth section.
3. On the other device, open the Bluetooth settings, add a device and choose **Fingerprint Key**. This can be the same PC.
4. Both sides show a six-digit number. If they are the **same**, tap **BOOT** and confirm on the other device. If not, click **Cancel**.
5. Click **Finish**, then plug the key into a USB power supply or power bank.

Good to know:

- While the key is plugged into a running PC, it types there and not over Bluetooth.
- After you wake the other device, it can take a few seconds until it is connected again. The ring flashes yellow three times if you touch too early.
- The [desktop app](DESKTOP-APP.md) works over Bluetooth too.
- To pair something else, click **Pair another**. That replaces the current pairing. If pairing fails, first remove *Fingerprint Key* from the Bluetooth list of the other device.
- **Forget** deletes the pairing and turns the radio off.

Read [what Bluetooth means for security](../SECURITY.md#bluetooth-esp32-s3-only) before you use it.

## Which password for which finger

Every finger has its own setting. You can give each password its own finger, let several fingers type the same one, or leave a finger set to *Nothing* and use it only to open setup.

To choose by program or website instead, use the [desktop app](DESKTOP-APP.md).

## Password options

**Press Enter afterwards** submits the password. Leave it off for a Windows PIN, which Windows accepts as soon as the last digit is typed.

**This is my Windows sign-in** is for your Windows password or PIN. The device presses Backspace to dismiss the lock screen picture, waits one second and then types. With the desktop app, this password is typed only on the lock screen.

**Also type into normal text fields** appears when you use the desktop app. It is for user names, and for programs that do not mark their password field.

**Protect with the vault passphrase** keeps the password unreadable even if the device is stolen. See below.

## Which passwords to store

- **Windows:** store your Windows Hello **PIN**, not your account password. The PIN works only on your PC, so it is worthless to someone who has only the device.
- **Bitwarden:** the desktop app can be unlocked with a PIN too. If you store the master password, protect it with the vault passphrase.

Keep a second way to sign in. The device can be lost or break, and its contents cannot be read back.

## Vault passphrase

Set it in setup, then tick **Protect with the vault passphrase** for the passwords that matter.

After the device loses power, protected passwords stay locked until you open setup and click **Unlock**. Unlocking changes nothing on the device, so you do not have to save. Many PCs keep USB powered while they are off, so this may be rare. If yours does not, you have to unlock after every start.

Do **not** protect the Windows sign-in entry: you cannot reach the setup page before signing in.

Choose at least five random words. If you forget the passphrase, the protected passwords are gone; **Forgotten** removes them.

## Light signals

| Sensor ring | Meaning |
| --- | --- |
| Green, once | Password typed |
| Red, twice | Finger not recognised |
| Red, three times | Too many failed attempts: wait 30 seconds, longer each time |
| Red, five times | Vault cannot be opened: different sensor or bad connection |
| Yellow, once | Unclear reading: touch again and hold a little longer |
| Yellow, twice | Nothing to type here: no password field is selected, the desktop app is not running, or nothing is assigned |
| Yellow, three times | Typing stopped because the selected field changed, or no computer is connected |
| Purple, three times | Locked by the vault passphrase |
| Purple, breathing | Waiting for an enrolled finger to open setup |
| Cyan | Setup is open |
| White, flashing | Tap BOOT to confirm |
| Blue, breathing during setup | Waiting for a finger, or for the other device to pair |
| Red, flashing during setup | Hold BOOT for 5 seconds to confirm erasing |

| Board light | Meaning |
| --- | --- |
| Blue | Setup |
| White, blinking | Press BOOT |
| Blue, blinking quickly | Sensor does not answer |

The XIAO ESP32-S3 has only an orange light. It is on where the table says blue, and blinks where it blinks.

### While nothing happens

Under **Light** in setup you choose whether the ring is off, always on, or lit only while a password field is selected (needs the desktop app). You can also set the effect, the colour, and after how long it goes dark. It is off by default. The sensor has no brightness setting.

A dark ring does not mean the sensor is off. It has a touch detector that is always powered, and a touch wakes it. While the PC sleeps the ring is always dark.

## Can it be a Windows Hello fingerprint reader?

Not realistically. Windows Hello talks to a fingerprint reader through a driver written for that reader, and there is none for this sensor. Writing one is a large project of its own, and it would have to be signed with a certificate that Windows trusts. PCs with Enhanced Sign-in Security go further: they only accept sensors that had a Microsoft certificate built in at the factory.

Typing your Windows Hello **PIN** on the lock screen gives the same result: one touch and you are in.

## Erasing everything

In setup, click **Factory reset** and hold BOOT for 5 seconds.

Without setup, for example if no enrolled finger works any more: hold BOOT for 3 seconds, let go, then hold it for 10 seconds. This needs no finger, because it only destroys data.
