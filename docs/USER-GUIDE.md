# User guide

## Typing a password

Click into the password field, then touch the sensor. The device types wherever the cursor is, so **look before you touch**.

If the PC is asleep, the first touch wakes it and the second one types.

## Opening setup

1. Hold **BOOT** for 3 seconds. The ring breathes purple.
2. Let go and touch an enrolled finger within 15 seconds. The ring turns cyan.
3. Open **SETUP.HTM** on the *FPKEY SETUP* drive in Edge or Chrome.

While setup is open the device is not a keyboard and cannot type. It leaves setup when you click **Finish**, hold BOOT for 3 seconds, pull the plug, or do nothing for 10 minutes. Anything you did not save is discarded.

Only open setup on a PC you trust. The password you enter passes through that PC's memory, just as it does whenever you type it.

## Which password for which finger

Every finger has its own setting. You can give each password its own finger, let several fingers type the same one, or leave a finger set to *Nothing* and use it only to open setup.

To choose by window instead, see the [optional helper](HELPER.md).

## Password options

**Press Enter afterwards** submits the password. Leave it off for a Windows PIN, which Windows accepts as soon as the last digit is typed.

**Windows lock screen: dismiss the picture first** is for the Windows sign-in entry. The device presses Backspace to dismiss the picture, waits one second and then types.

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
| Yellow, twice | Nothing is assigned to this finger here |
| Yellow, three times | Typing stopped because the window changed or USB is not ready |
| Purple, three times | Locked by the vault passphrase |
| Purple, breathing | Waiting for an enrolled finger to open setup |
| Cyan | Setup is open |
| White, flashing | Tap BOOT to confirm |
| Red, flashing during setup | Hold BOOT for 5 seconds to confirm erasing |

| Board light | Meaning |
| --- | --- |
| Blue | Setup |
| White, blinking | Press BOOT |
| Blue, blinking quickly | Sensor does not answer |

## Erasing everything

In setup, click **Factory reset** and hold BOOT for 5 seconds.

Without setup, for example if no enrolled finger works any more: hold BOOT for 3 seconds, let go, then hold it for 10 seconds. This needs no finger, because it only destroys data.
