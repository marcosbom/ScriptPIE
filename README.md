# ScriptPIE

**A typed BASIC-style scripting language and cyclic automation engine for input devices, desktop automation, hardware integration and communication.**

[Português](README.pt-BR.md) · [Documentation](docs/README.md) · [Examples](examples/) · [Downloads](https://github.com/marcosbom/ScriptPIE/releases) · [License](LICENSE)

![ScriptPIE IDE](docs/layout-reference.png)

ScriptPIE combines the input-mapping philosophy of GlovePIE and FreePIE with a structured BASIC-style language, an integrated development environment and native SPX extensions.

## Features

- Typed variables, arrays, classes, modules, functions and procedures.
- Automatic execution loop, initialization, timers, workers and temporal input functions.
- Keyboard, mouse, physical and virtual joysticks, gamepads, Wiimote and force feedback, depending on devices and drivers.
- Serial, HID, UDP, Bluetooth, desktop automation, audio and optional offline speech.
- SPX native extensions and SPI source libraries.
- Qt IDE with debugging, watches, device monitoring and contextual documentation.
- Standalone Windows runtime and executable export.

## Getting started

1. Check [Releases](https://github.com/marcosbom/ScriptPIE/releases) for available Windows distributions.
2. Open a project from [examples/Basico](examples/Basico/).
3. Explore the [project format](docs/PROJECT_FORMAT.md) and [language reference (Portuguese)](docs/USER_GUIDE.md).

The current source version is recorded in [VERSION](VERSION). Binary releases may be older than the source tree.

## A simple script

In the main loop:

```vb
Static ciclos As Long
ciclos = ciclos + 1
```

Add `ciclos` to Watch to observe its value on each cycle.

## Platform status

| Platform | Status |
| --- | --- |
| Windows x64 | Current IDE and runtime target |
| Linux x64 | Portable core; full runtime not yet released |
| Raspberry Pi / Linux ARM64 | Planned |
| Android ARM64 | Planned |

See the [project roadmap](docs/ROADMAP.md) and [built-in objects roadmap](docs/BUILTIN_OBJECTS_ROADMAP.md).

## Repository layout

| Directory | Contents |
| --- | --- |
| `src/` | Language core, runtime, IDE, platform and extension sources |
| `docs/` | Language and API reference, architecture, historical specification |
| `examples/` | Runnable example projects |
| `tests/` | Automated regression tests |
| `scripts/` | Build, verification and packaging tools |
| `benchmarks/` | Performance experiments |
| `licenses/` | Third-party license texts |

## Build

See the [development and build notes](docs/USER_GUIDE.md#desenvolvimento-na-dell). The portable core can be configured independently of the Qt IDE with CMake:

```sh
cmake -S . -B build -DSCRIPTPIE_BUILD_IDE=OFF -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The Windows build and packaging scripts currently use the author's development paths; see the build notes before running them.

## License

[MIT](LICENSE). Third-party components retain their own licenses; see [THIRD_PARTY.md](THIRD_PARTY.md).
