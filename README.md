# Genshin FPS Tray

[![Release](https://img.shields.io/github/v/release/kudasaixc/genshin-fps-unlocker)](https://github.com/kudasaixc/genshin-fps-unlocker/releases/latest)
[![Build](https://github.com/kudasaixc/genshin-fps-unlocker/actions/workflows/release.yml/badge.svg)](https://github.com/kudasaixc/genshin-fps-unlocker/actions/workflows/release.yml)
[![License](https://img.shields.io/github/license/kudasaixc/genshin-fps-unlocker)](LICENSE)

A lightweight native Windows utility that unlocks Genshin Impact's frame-rate limit, lives in the system tray, and displays a discreet performance overlay.

**[Download the latest release](https://github.com/kudasaixc/genshin-fps-unlocker/releases/latest)**

## Features

- FPS presets from 30 to 480 and a custom limit;
- smart VRR and refresh-rate-based limit modes;
- FPS, 1% low and frame-time overlay measured through ETW;
- automatic Global/CN game-path detection, including a dedicated **Detect** button;
- game launch from the tray so the process handle is acquired early;
- borderless, exclusive fullscreen, resolution, display, HDR and Unity launch options;
- normal, above-normal and high process priority;
- optional 10 FPS background limit, automatic launch/close and Windows startup;
- persistent French/English interface switch;
- local diagnostic export with no telemetry;
- memory signature and page validation before every modification.

## Usage

1. Download `GenshinFpsTray-2.1.0-x64.exe` from the latest release.
2. Start the tray utility before Genshin Impact.
3. Open **Settings**, click **Detect**, and save your profile.
4. Prefer **Launch Genshin** from the tray for reliable early process access.
5. Right-click the tray icon at any time to change the FPS limit or overlay.

The configuration is stored in `%LOCALAPPDATA%\GenshinFpsTray\config.ini`.

Global shortcuts:

- `Ctrl+Alt+F11`: next FPS preset;
- `Ctrl+Alt+F12`: toggle the overlay.

## Game updates and dynamic address discovery

The utility does **not** depend on a fixed module offset. It discovers the FPS variable again on every game launch, so address-space layout randomization (ASLR) and ordinary address shifts do not require a new release.

The current scanner:

1. locates the main executable image dynamically;
2. parses its PE headers and finds the `il2cpp` section;
3. searches that section for the instruction signature associated with the original 60 FPS limit;
4. follows relative calls and jumps to resolve the referenced variable;
5. accepts a candidate only when the target page is writable and its current value is plausible (`10–1000`);
6. performs no memory write when discovery or validation fails.

This approach is more resilient than a hard-coded offset and should survive game updates that only move code or data. It is not a universal semantic scanner, however. A major IL2CPP recompilation, a changed instruction sequence, or a redesign of the frame limiter can invalidate the signature and require an unlocker update.

The utility does not currently download offsets or signatures from the internet. Planned resilience improvements include:

- multiple versioned signatures and fallback strategies;
- disassembly and control-flow validation instead of relying on one byte sequence;
- uniqueness and reference checks before accepting a candidate;
- an optional cryptographically signed signature database containing data only, never executable code;
- privacy-safe compatibility reports containing the game version and failure reason, but no account information.

In short: **address discovery is automatic; repairing an unknown signature change is not yet automatic**.

## Build from source

Requirements: Windows, Visual Studio 2022 with the C++ desktop workload, and CMake 3.21 or newer.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --target GenshinFpsTray
```

To create the versioned executable and checksum locally:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build-release.ps1
```

Tagged releases are built on GitHub Actions and include a SHA-256 checksum.

## Safety notice

This utility modifies the game process using `WriteProcessMemory`. Doing so may violate the publisher's terms of service, and no protection against account sanctions or game-update incompatibilities is guaranteed. Use it at your own risk.

The utility does not inject a DLL, download code, collect telemetry, or write memory when its signature and memory-page checks fail. The setting named "VSync" adjusts the FPS limit to the display refresh rate; it does not change the engine's presentation interval.

## License

[MIT](LICENSE) - Copyright 2026 kudasai
