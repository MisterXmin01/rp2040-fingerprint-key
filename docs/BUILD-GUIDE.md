# Wiring and flashing guide

From parts to a working device. Flash the board first: if something is wrong with it, you find out before soldering.

## Parts

- One board:
  - Waveshare **RP2040-Zero**: USB only, works on real hardware
  - Waveshare **ESP32-S3-Zero** or Seeed **XIAO ESP32-S3**: USB and Bluetooth, not yet tried on real hardware
- Hi-Link **HLK-ZW111** fingerprint sensor with its 6-pin, 1.0 mm cable
- USB-C cable that carries data
- Soldering iron and thin solder; a multimeter helps

## 1. Flash the firmware

### RP2040-Zero

1. Download `fingerprint-key-rp2040-….uf2` and `SHA256SUMS.txt` from the [latest release](https://github.com/MisterXmin01/rp2040-fingerprint-key/releases).
2. Check the download in PowerShell and compare the result with `SHA256SUMS.txt`:

   ```powershell
   Get-FileHash .\fingerprint-key-*
   ```

3. **Hold the BOOT button** on the RP2040-Zero, plug it into the PC, then let go.
4. A drive named **RPI-RP2** appears. Copy the `.uf2` file onto it. The drive disappears by itself when it is done.

### ESP32-S3

1. Download `fingerprint-key-esp32s3-….bin` and check it as described above.
2. **Hold the BOOT button** (marked *B* on the XIAO), plug the board into the PC, then let go.
3. Open Espressif's [flashing page](https://espressif.github.io/esptool-js/) in Edge or Chrome. It runs in the browser and needs no installation.
4. Under *Program*, click **Connect** and choose *USB JTAG/serial debug unit*.
5. Set **Flash Address** to `0x0`, choose the file and click **Program**.
6. When it is done, unplug the board and plug it in again **without** holding BOOT.

> **Do not click *Erase Flash*** on a device that is already in use. It deletes your passwords.

If you have Python, this does the same as steps 3 to 5:

```powershell
python -m esptool --chip esp32s3 write_flash 0x0 (Get-Item .\fingerprint-key-esp32s3-*.bin)
```

### Both

The light on the board now blinks quickly (blue, or orange on the XIAO). That is correct: the firmware is running and cannot find the sensor yet.

**Unplug the board before you solder.**

## 2. Find pin 1 on the sensor

Turn the sensor over so the connector faces you and sits in the **lower half**. Pin 1 is on the left, pin 6 on the right.

The usual Hi-Link cable has these colours, from pin 1 to pin 6: **white, blue, green, yellow, black, red**.

> **Careful: red is ground and black is a data line.** That is the opposite of what most people expect. Connecting red to 3V3 would reverse the power and can destroy the sensor.

Other sellers may use other colours, so check that yours match the position. To be sure, measure with a multimeter while nothing is powered: **pin 6 (GND) is connected to the metal ring** around the sensor.

## 3. Solder six wires

![Wiring diagram](images/wiring.svg)

| Sensor pin | Wire | Name | RP2040-Zero | ESP32-S3-Zero | XIAO ESP32-S3 | Purpose |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | White | V_SENSOR | **3V3** | **3V3** | **3V3** | Power for touch detection |
| 2 | Blue | TOUCH_OUT | **GP27** | **GP3** | **D2** | Tells the board a finger is present |
| 3 | Green | VCC | **3V3** | **3V3** | **3V3** | Power for the sensor |
| 4 | Yellow | TX | **GP29** | **GP1** | **D0** | Data from sensor to board |
| 5 | Black | RX | **GP28** | **GP2** | **D1** | Data from board to sensor |
| 6 | Red | GND | **GND** | **GND** | **GND** | Ground |

On the ESP32-S3-Zero these are the same places as on the RP2040-Zero ([picture](images/wiring-esp32s3.svg)). On the XIAO, D0 to D2 are on the left and 3V3 and GND on the right when the USB port points up. Attach the antenna that comes with the XIAO, or Bluetooth will barely work.

The colours are those documented by the [HLK-ZW-Fingerprint-Sensor](https://github.com/GavinnnTann/HLK-ZW-Fingerprint-Sensor#circuit) project for a sensor of the same family with the same connector.

- Pins 1 and 3 (white and green) share the 3V3 pad.
- On the two Zero boards, all five pads are next to each other, on the left when the USB port points up.
- **Do not use the 5V pad.** The sensor allows 3.6 V at most and 5 V will destroy it.
- Data lines cross over: one side's output is the other side's input. The table already takes care of that.
- TOUCH_OUT is required. The device refuses every match while that wire says no finger is present.

## 4. Check before plugging in

With the multimeter in continuity mode:

- 3V3 and GND must **not** be connected.
- 5V must not be connected to any of your wires.
- Neighbouring pads must not be bridged by solder.

## 5. First start

Plug the device in **without** holding a button.

| Light | Meaning |
| --- | --- |
| Sensor ring flashes blue once, then stays dark; board light off | Everything works |
| Board light blinks quickly | The sensor does not answer: see below |

## 6. Set it up

1. **Hold BOOT for 3 seconds** until the ring turns cyan. On a new device no finger is needed.
2. A drive named **FPKEY SETUP** appears. Open **SETUP.HTM** in Edge or Chrome.
3. Click **Connect to device** and choose *Fingerprint Key (setup)*.
4. Check **Keyboard layout of the PC**. It has to match Windows, or special characters come out wrong.
5. Click **Add password**. Use a throwaway password for the first test.
6. Click **Enrol finger** and choose the password it types. The ring breathes blue when you should place the finger and turns green when you should lift it. The sensor asks for up to six presses; move the finger slightly each time.
7. Enrol a **second finger** in case the first is injured.
8. Click **Save to device**, then tap **BOOT** when the page asks for it.
9. Click **Finish**.

Open Notepad and touch the sensor. (If you chose *With the desktop app*, use a password field instead: Notepad is not one.) If the test password appears correctly, replace it with a real one. Close Notepad without saving.

To use the device without a cable (ESP32-S3 only), continue with [Bluetooth](USER-GUIDE.md#bluetooth) in the user guide.

## If something does not work

**The board light blinks quickly.** The sensor does not answer. Check the yellow and black wires against the table (swapping them is the most common mistake and does no damage), that pins 1 and 3 both have 3.3 V, and that the cable is not the wrong way round.

**The ring does not react to a finger, but the board light is off.** Check the blue TOUCH_OUT wire.

**The ring flashes red five times.** The sensor is not the one the vault was created with, or the connection is unreliable. If you replaced the sensor, erase the device: hold BOOT for 3 seconds, let go, then hold it for 10 seconds.

**Wrong characters are typed, such as `z` instead of `y`.** The keyboard layout in setup does not match Windows.

**No RPI-RP2 drive appears, or the flashing page finds no board.** Hold BOOT *before* plugging in and keep it held. Try another cable, since some only charge.

**The page says the browser cannot talk to the device.** Firefox does not support this. Open the file in Edge or Chrome.

**The ESP32-S3 does nothing after flashing.** Unplug it completely and plug it in again without touching BOOT. Check that the address was `0x0`.

**The browser's device list is empty.** Setup mode has ended. It closes after 10 minutes without activity. Hold BOOT again.

## Updating the firmware

Repeat step 1 with the board wired up. Your passwords and fingerprints are kept, because an update does not touch the part of the memory that holds them.

If you use the [desktop app](DESKTOP-APP.md), open setup afterwards and start **FPKEYAPP.EXE** on the drive again. It offers to update the installed app and keeps your list.
