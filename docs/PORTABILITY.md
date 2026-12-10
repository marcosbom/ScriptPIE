# Multiplatform direction / Direção multiplataforma

This is a proposed implementation roadmap, not a claim of released platform support.

## Current source snapshot: 2.0.3

- Portable C++17 language core, buildable without Qt.
- Windows-specific IDE and standalone host.
- SPX cycle-provider contract in [SpxCycle.h](../src/Common/SpxCycle.h), with input capture, staged publication and lifecycle/rollback phases.
- XInput, DualShock and Registry migrated to native SPX extensions.

## Proposed next steps

1. Exercise SPX cycle providers with portable test fixtures.
2. Implement native loading and FFI on Linux.
3. Provide a headless CLI runtime.
4. Continue removing hardware-specific objects from the interpreter.
5. Add Linux device providers, followed by ARM64 / Raspberry Pi hardware support.
6. Develop an Android NDK/JNI host with mobile permissions and lifecycle integration.

The goal is one typed BASIC-style language and cyclic runtime across platforms, with platform-dependent capabilities provided by modules. Linux, Raspberry Pi and Android runtime releases are not yet available.
