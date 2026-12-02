# Legion T5 Control Center (`LegionControl.exe`)

A lightweight, **zero-dependency native Windows C++20 Win32 application** to control RGB fan lighting, case BIOS LEDs, and thermal/fan modes on **Lenovo Legion T5-28IMB05** (`90NC`, motherboard `3717` / `IB460ME`) desktops — without installing Lenovo Vantage.

## Features

- **Zero External Dependencies:** Single statically linked 64-bit native Windows `.exe` (~860 KB) using only built-in Windows OS DLLs (`hid`, `setupapi`, `wbemuuid`, `comctl32`, `comdlg32`, `dwmapi`, `user32`, `gdi32`). No .NET, Python, PowerShell, or background bloatware required.
- **RGB Fan Control (USB HID — ITE Device 8297, `VID 17EF:PID C955`):**
  - Independent or synchronized control of **Rear Fan (`0x11`)** and **Front Fan (`0x13`)** using the DT550 HID feature report protocol (`0xCC`, apply `0xCC 0x28 0x0F`).
  - 9 hardware effects: `Static`, `Rainbow Wave`, `Breathing`, `Sparkle`, `Wave`, `Mode 0x05`, `Specter`, `Random`, and `Off`.
  - Quick color swatches, R/G/B sliders, `#RRGGBB` hex input, native Windows color picker, Brightness (`1–4`), and Speed (`1–4`).
- **Case BIOS Lights (WMI — `root\WMI\LENOVO_GAMEZONE_DATA`):**
  - Independent control for **Front "Y" Logo (`0x01`)** and **Internal Ambient Light (`0x02`)** with `Off`, `Static`, `Blink`, `Breathing`, and Brightness (`1–4`).
- **Fan Speed / Thermal Modes & Live Telemetry (WMI):**
  - Switch between all 4 BIOS thermal modes: **Quiet (`1`)**, **Balance (`2`)**, **Performance (`3`)**, and **FullSpeed (`4`)**.
  - Live CPU temperature readout (`GetSensorTemperature(2)`) updated every 2 seconds.
- **One-Click Quick Presets:** `Rainbow Gaming`, `Cyber Cyan`, `Green / Blue`, and `Stealth (Off)`.
- **Persistent Presets Across Reboots:**
  - Automatically saves your active fan RGB, BIOS lights, and thermal mode to `LegionControl.ini` beside the executable.
  - One-click **Startup Restore** toggle registers an elevated Windows Scheduled Task (`LegionControlRestoreOnLogon`) that runs `LegionControl.exe --apply-saved` silently at logon with **no UAC prompt**.

## Download & Usage

1. Download **`LegionControl.exe`** from the [Releases](../../releases/latest) page.
2. Double-click `LegionControl.exe` (it requests Administrator elevation automatically so WMI BIOS lights and thermal modes work).
3. Configure your colors, case lights, and fan mode — settings auto-save to `LegionControl.ini`.
4. *(Optional)* Click **Startup Restore: OFF** at the bottom of the window to turn it green (**ON**) and restore your last preset automatically after every reboot.

### CLI Options

| Flag | Behavior |
|---|---|
| `--apply-saved` | Silently applies the saved `LegionControl.ini` preset and exits (used by the startup task). |
| `--selftest` | Probes USB `ITE 8297` HID + WMI `LENOVO_GAMEZONE_DATA` and returns exit code `0` on success. |

## Building from Source

Requires **MinGW-w64 (`g++` + `windres`, UCRT x86_64)** on `PATH` (or set `MINGW_BIN` to your MinGW `bin` directory):

```bat
src\build.bat
```

This compiles `LegionControl.exe` into the repository root.

## Tested Hardware

- **Model:** Lenovo Legion T5-28IMB05 (`90NC007NUS`)
- **Motherboard / BIOS:** Lenovo `3717` (`IB460ME`) / BIOS `O4NKT1EA`
- **USB RGB Controller:** ITE Tech. Inc. `ITE Device(8297)` (`VID_17EF&PID_C955`, UsagePage `0xFF89`, Usage `0x00CC`, Firmware `IT8297-LED v01.23.0.0`)

## License

[MIT](LICENSE)
