# Product strategy: Genshin FPS Tray

## Promise

A lightweight and transparent native C++ utility that launches Genshin in the correct order, unlocks its frame rate, measures the actual result, and clearly explains failures.

## Primary user story

> As a PC player with a high-refresh-rate display, I want to launch Genshin from one place with a profile suited to my monitor so I can get smooth animation without understanding memory addresses, Unity arguments, or launch order.

Target journey:

1. On first launch, the HoYoPlay installation is detected automatically.
2. The user selects a balanced, display-matched, performance, or custom profile.
3. The tray launches the game and acquires its process handle before protection initializes.
4. The overlay confirms actual FPS, the selected limit, frame time, and unlock status.
5. Future launches can run automatically.

## Feature parity with 34736384/genshin-fps-unlock

### Core functionality

- dynamic FPS unlocking;
- tray controls and persistent settings;
- limits up to 480 FPS;
- Global and CN client detection through HoYoPlay registry data;
- correct-order game launch from the tray;
- automatic game launch and shutdown behavior;
- optional 10 FPS background power-saving limit;
- normal, above-normal, or high process priority;
- FPS overlay;
- display-refresh-rate-based limiting.

### Extended in version 2

- custom FPS input;
- automatic detection and manual selection of the game path;
- windowed, borderless fullscreen, and exclusive launch modes;
- custom resolution and monitor selection;
- Windows HDR support for the game's registry entry;
- additional launch arguments;
- automatic startup with Windows;
- native settings panel and visible build provenance;
- smart VRR profiles, global shortcuts, and configurable overlay;
- FPS, 1% low, frame time, and local diagnostic export;
- reproducible packaging with SHA-256 checksums;
- persistent French/English interface switch.

### Infrastructure-dependent features

- update checks once a stable release channel is established;
- Authenticode signing when a code-signing certificate is available;
- advanced third-party modules kept isolated and disabled by default.

## Differentiation

### 1. Prove that it works

- explicit `Waiting / Handle acquired / Signature validated / Active` states;
- integrated ETW presentation counter;
- average FPS, 1% low, and frame-time measurements;
- diagnostic exports containing no account data;
- no memory write after an update unless the signature and memory page pass validation.

### 2. Display-aware profiles

- exact refresh-rate and VRR detection;
- automatic profiles for 60, 120, 144, 165, 240, 360, and 480 Hz displays;
- configurable VRR-safe limit below the maximum refresh rate;
- future per-monitor and power-source profiles.

### 3. Smoothness over headline numbers

- warn when FPS is high but frame pacing is unstable;
- compare the selected profile against a 60 FPS baseline;
- expose useful CPU/GPU bottleneck indicators where available;
- recommend a stable cap instead of defaulting to 480 FPS.

### 4. Trust

- reproducible builds and published SHA-256 hashes;
- code signing when distribution credentials become available;
- clear documentation of sensitive calls such as `OpenProcess`, `ReadProcessMemory`, and `WriteProcessMemory`;
- no silent downloads or updates;
- no telemetry by default;
- dangerous advanced behavior disabled by default.

### 5. Experience

- optional French/English native interface while keeping the tray sufficient on its own;
- in-game shortcuts for switching profiles;
- configurable overlay position, opacity, color, and metrics;
- future profile import/export;
- one actionable notification instead of repeated alerts.

## Delivery order

1. Complete reliable launch behavior and the settings experience.
2. Improve frame-time visualization and display-aware profiles.
3. Expand compatibility diagnostics and reproducible releases.
4. Add isolated advanced features only after the core is stable.

## Positioning

The project should evolve from a simple FPS unlocker into a **Genshin smoothness manager**: it launches correctly, measures results, explains failures, and recommends stable settings instead of merely writing a number.
