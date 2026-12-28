# Desktop app

The device can be used in two ways. You choose in setup under **When it types**.

| | Without the app | With the app |
| --- | --- | --- |
| Types | Wherever the cursor is | Only while a password field is selected |
| Password | Chosen by the finger | Chosen by the finger, and by program or website if you like |
| Works on | Any computer, nothing to install | Windows PCs where the app is installed |

A USB device cannot see your screen, so something on the PC has to tell it that a password field is selected. That is all the app does.

## Install it

The app is stored on the device itself.

1. Hold **BOOT** for 3 seconds and touch an enrolled finger to open setup.
2. On the **FPKEY SETUP** drive, open **FPKEYAPP.EXE** and confirm.
3. In the setup page, choose **With the desktop app**, save, and click **Finish**.

The installer asks who it is for:

- **Only for me:** installs in your user folder, without administrator rights.
- **For all users of this PC:** installs in *Program Files* and starts for everyone who signs in. Windows asks for administrator approval once. The app itself always runs without administrator rights.

You can switch later in the app under **Start with Windows**, or turn that off. Remove the app under *Settings > Apps*. To update it, open **FPKEYAPP.EXE** on the drive again; your list is kept.

The app starts through a task named *Fingerprint Key* in the Windows Task Scheduler. Version 0.2.0 used the normal list of startup programs, which some PCs do not run reliably. The new version switches over by itself.

Either way the app starts when someone signs in, not before. For the sign-in screen after a restart, use the option *Allow the Windows sign-in password while the app is not running* in the device's setup.

The device cannot start the app by itself. Windows has blocked programs from starting automatically from USB drives since Windows 7, because malware spread that way. A device could type the commands to get around that, but this is exactly what attack tools do, so this one does not.

The app is not signed with a paid certificate. Windows may warn about it, and **Smart App Control** blocks it if it is switched on.

## Passwords by program or website

The app window lists which programs and websites belong to which *place*. **Bitwarden** is filled in already: desktop app, browser extension for Brave, Chrome and Edge, and web vault. Add your own under *Custom 1* to *Custom 6*, then edit a finger in setup and choose the password for that place.

To change an entry, double-click it or use **Edit…**. You can give it another place or correct the address. Changes take effect when you click **Save and apply**. **Discard** goes back to the saved list. Each Windows user has their own list.

The app shows places, not passwords, because the device never tells the PC which passwords it holds. Which password belongs to a place can only be changed in setup, after pressing the button.

The window also shows what is selected **now** and the **last password field** the app recognised. If something does not work, click into the field and look there.

## Rules the device follows

- **Password field selected:** types the finger's password, or the one for that place.
- **Normal text field:** types only entries marked *Also type into normal text fields*. Use that for user names.
- **Anything else:** types nothing.
- **Windows locked:** types only the password marked *This is my Windows sign-in*, or the one chosen for the lock screen.
- **App not running:** types nothing. The one exception is the Windows sign-in password, if you allow it, because the app cannot run before you have signed in after a restart.
- **The selected field changes while typing:** stops at once.

The Windows sign-in password is never typed anywhere else unless you choose it for a place yourself.

## Over Bluetooth

With an ESP32-S3 board the app works the same way over Bluetooth, and shows *Device connected (Bluetooth)*. It cannot see over Bluetooth whether the device is set to *With the desktop app*. If it types everywhere, check that setting in setup.

## Limits

- **Websites** are recognised by the address the browser reports for the page around the field, not by title or appearance. A fake Bitwarden page does not get your Bitwarden password *for that place*. If you also set a normal password for the finger, that one can still be typed there.
- **Firefox** gives extensions a random address. Open the Bitwarden extension, click its password field, then use *Add website…* in the app.
- **Programs run as administrator** and the User Account Control prompt cannot be read by a normal app. Nothing is typed there.
- **Fields that are not marked as password fields** by their program count as text fields.
- The app checks about ten times a second, so allow a moment between clicking a field and touching the sensor.
- Malware on the PC could send false information. It still cannot type without your finger or read stored passwords.
