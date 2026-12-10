# ScriptPIE

**A BASIC-style scripting language and cyclic automation engine for input devices, desktop automation, hardware integration and communication.**

[Português](README.pt-BR.md) · [Examples](examples/Basico/) · [License](LICENSE) · [Changelog](CHANGELOG.md) · [Releases](https://github.com/marcosbom/ScriptPIE/releases)

ScriptPIE combines a typed BASIC-style language, an automatic execution loop, a graphical IDE and an extensible native module system. It is designed for input remapping, hardware integration, automation and signal processing, in the spirit of GlovePIE, FreePIE and AutoIt.

## Features

- Typed variables, arrays, classes, modules, functions and procedures.
- Initialization, main loop and reusable routines; timers, workers and temporal input functions.
- Keyboard, mouse, joysticks, XInput, DualShock, Wiimote and virtual joystick support on Windows, subject to device and driver availability.
- Serial, HID, UDP, Bluetooth, desktop automation, audio and optional offline speech.
- Native SPX extensions, cycle providers and temporal button integration; reusable SPI source libraries.
- Qt IDE with breakpoints, stepping, watch expressions, contextual help and device monitoring.
- Standalone Windows runtime without Qt and executable export.

## Quick example

Place this in the main loop:

```vb
Static ciclos As Long
ciclos = ciclos + 1
```

Add `ciclos` to Watch to see the counter increase each cycle. Static variables persist between cycles.

## Platform status

| Platform | Status |
|---|---|
| Windows x64 | Current IDE and runtime target |
| Linux x64 | Portable core; full native runtime under development |
| Raspberry Pi / Linux ARM64 | Planned |
| Android ARM64 | Planned |

The source snapshot is version **2.0.3**. The most recent Windows binary package supplied for publication is **1.3.4**. These are different versions.

## Architecture

The C++17 core is being separated from hardware and OS-specific implementations. SPX native modules can participate in the execution cycle, including input capture, temporal button events and staged output publication. XInput, DualShock and Registry have already been moved to SPX modules in the 2.0.3 source snapshot.

## Repository status

This repository is being initialized. The complete source tree, existing reference documentation and distribution archives are intended for publication; they are not all present yet. Check the repository tree and Releases page for available files.

## License

ScriptPIE is licensed under the [MIT License](LICENSE). Third-party components retain their own licenses.
