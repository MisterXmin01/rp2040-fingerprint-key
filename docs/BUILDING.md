# Building from source

## Firmware

You need Pico SDK 2.2.0 or newer with its submodules, the Arm GNU toolchain, CMake, Ninja and Python 3. The Raspberry Pi Pico extension for VS Code installs all of these.

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -S . -B build -G Ninja
cmake --build build
```

The result is `build/fingerprint_key.uf2`. On Windows, use a short build path such as `-B C:\fk`.

The pins are in [`firmware/board.h`](../firmware/board.h).

## Desktop app

```powershell
powershell -ExecutionPolicy Bypass -File desktop\build.ps1
```

This uses the C# compiler that is part of Windows, so there is nothing to install. Build the app **before** you run `cmake`, which then puts it on the setup drive. To try it without installing, start `desktop\build\FPKEYAPP.EXE --portable`.

## Tests

| What | Command |
| --- | --- |
| Core logic, simulated sensor and fuzzing, with address and undefined-behaviour checks | `tests/run.sh` (Linux or WSL) |
| Setup page in Chrome against the real session code | `tests/build_host_device.sh OUT`, then `node tests/page.mjs CHROME OUT build/generated/setup.html` |
| The finished firmware file in an RP2040 emulator | see the `emulate` job in [`ci.yml`](../.github/workflows/ci.yml) |

The first two need `PICO_SDK_PATH` for the Mbed TLS sources. CI runs all three on every push.

## Layout of the code

| Folder | Contents |
| --- | --- |
| `core/` | Vault, sensor driver, keyboard layouts, setup protocol. No hardware access. |
| `firmware/` | Everything specific to the RP2040: USB, flash, button, lights, main loop |
| `web/` | The setup page |
| `desktop/` | The optional Windows app: `App.cs` window, `Setup.cs` installer, `Focus.cs` field detection, `Device.cs` USB |
| `tools/` | `make_disk.py` packs the page and the app into the drive; `gen_layouts.py` reads keyboard layouts from Windows |

## USB IDs

The firmware uses the test IDs `1209:0001` to `1209:0003` from [pid.codes](https://pid.codes/1209/0001/). They are fine for a device you build for yourself. If you give devices to other people, request your own ID and set `FK_USB_VID` and `FK_USB_PID`, then change the same numbers in `web/config.html` and `desktop/Device.cs`.
