# Optional: choose the password by window

A USB keyboard cannot see what is on your screen. If you want **one finger to type different passwords in different places**, a small script on the PC has to tell the device where you are.

You do not need this if every password has its own finger.

## What it does

[`helper/context-helper.ps1`](../helper/context-helper.ps1) sends the device one number about twice a second:

| Number | Meaning |
| --- | --- |
| 0 | None of the places below |
| 1 | Windows is locked |
| 2 | The Bitwarden desktop app is in front |
| 3 to 8 | Programs you add yourself (Custom 1 to 6) |

It never sees a password. The connection it uses only goes from the PC to the device. Nothing is installed and no admin rights are needed.

## Turn it on

1. In setup, tick **Choose the password by window**.
2. Edit a finger and choose a password for each place. Save, then click **Finish**.
3. See what the script detects. Click into Bitwarden and watch the number change:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\context-helper.ps1 -DryRun
   ```

4. Start it for real:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\context-helper.ps1
   ```

To add programs, edit the list at the top of the script. To start it with Windows, put a shortcut to the second command in the folder that opens with `shell:startup`.

## How the device decides

- **Known place:** it types the password chosen for that place.
- **Unknown place:** a finger that has rules for places types **nothing**. It does not guess.
- **Script not running:** it types the password under *Types when the helper is not running*. Set this to *Nothing* if you would rather be safe.
- **The window changes while typing:** it stops at once.

Before anyone signs in after a restart, the script is not running yet. Use a finger whose *not running* password is the Windows one.

## Limits

- The script goes by the program's full file path, never by window title, because any website can call itself "Bitwarden". For the same reason it does **not** recognise the Bitwarden browser extension or web vault. Use a separate finger for those.
- It knows which program is in front, not which field the cursor is in.
- Malware on your PC could send false numbers. It still could not type anything without your finger, but it could make the wrong password appear. If that worries you, leave this off and use one finger per password.
