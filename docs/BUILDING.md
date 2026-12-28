# Building from source

## Firmware for the RP2040-Zero

You need Pico SDK 2.2.0 or newer with its submodules, the Arm GNU toolchain, CMake, Ninja and Python 3. The Raspberry Pi Pico extension for VS Code installs all of these.

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -S . -B build -G Ninja
cmake --build build
```

The result is `build/fingerprint_key.uf2`. On Windows, use a short build path such as `-B C:\fk`.

## Firmware for the ESP32-S3

You need [ESP-IDF 5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/get-started/index.html) with the tools for `esp32s3`, and the Pico SDK, because both boards use the TinyUSB that comes with it. In a terminal where ESP-IDF is active:

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
cd firmware/esp32s3
idf.py build
idf.py merge-bin -o fingerprint_key_esp32s3.bin
```

Flash `build/fingerprint_key_esp32s3.bin` to address `0x0`, see the [guide](BUILD-GUIDE.md#esp32-s3). `idf.py monitor` shows nothing, because the firmware never prints anything and switches the debug port off.

## Pins

They are in [`firmware/rp2040/board.h`](../firmware/rp2040/board.h) and [`firmware/esp32s3/main/board.h`](../firmware/esp32s3/main/board.h).

## Desktop app

```powershell
powershell -ExecutionPolicy Bypass -File desktop\build.ps1
```

This uses the C# compiler that is part of Windows, so there is nothing to install. Build the app **before** you run `cmake`, or `idf.py`, which then puts it on the setup drive. To try it without installing, start `desktop\build\FPKEYAPP.EXE --portable`.

## Tests

| What | Command |
| --- | --- |
| Core logic, simulated sensor and fuzzing, with address and undefined-behaviour checks | `tests/run.sh` (Linux or WSL) |
| Setup page in Chrome against the real session code | `tests/build_host_device.sh OUT`, then `node tests/page.mjs CHROME OUT build/generated/setup.html` |
| The finished firmware file in an RP2040 emulator | see the `emulate` job in [`ci.yml`](../.github/workflows/ci.yml) |

The first two need `PICO_SDK_PATH` for the Mbed TLS sources. CI runs all three on every push and builds the ESP32-S3 firmware. USB and Bluetooth of the ESP32-S3 can only be tested on a real board.

## Layout of the code

| Folder | Contents |
| --- | --- |
| `core/` | Vault, sensor driver, keyboard layouts, setup protocol. No hardware access. |
| `firmware/` | Main loop, USB, typing and storage, shared by both boards |
| `firmware/rp2040/`, `firmware/esp32s3/` | What differs per board: flash, noise source, button, light, sensor port, and Bluetooth in `bt.c` |
| `web/` | The setup page |
| `desktop/` | The optional Windows app: `App.cs` window, `Setup.cs` installer, `Focus.cs` field detection, `Device.cs` USB and Bluetooth |
| `tools/` | `make_disk.py` packs the page and the app into the drive; `gen_layouts.py` reads keyboard layouts from Windows |

## USB IDs

The firmware uses the test IDs `1209:0001` to `1209:0003` from [pid.codes](https://pid.codes/1209/0001/). They are fine for a device you build for yourself. If you give devices to other people, request your own ID and set `FK_USB_VID` and `FK_USB_PID`, then change the same numbers in `web/config.html` and `desktop/Device.cs`.
