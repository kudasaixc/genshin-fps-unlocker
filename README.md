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

## Français

Utilitaire Windows natif et léger permettant de déverrouiller la limite d'images par seconde de Genshin Impact, de gérer les profils depuis la zone de notification et d'afficher un overlay discret.

1. Téléchargez `GenshinFpsTray-2.1.0-x64.exe` depuis la [dernière release](https://github.com/kudasaixc/genshin-fps-unlocker/releases/latest).
2. Lancez l'utilitaire avant Genshin Impact.
3. Ouvrez **Réglages**, cliquez sur **Auto**, puis enregistrez votre profil.
4. Utilisez de préférence **Lancer Genshin** depuis le tray afin d'acquérir le processus suffisamment tôt.

Le sélecteur **Langue / Language** applique immédiatement le français ou l'anglais et conserve le choix.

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

The utility does not inject a DLL, download code, collect telemetry, or write memory when its signature and memory-page checks fail. The setting named “VSync” adjusts the FPS limit to the display refresh rate; it does not change the engine's presentation interval.

## License

[MIT](LICENSE) © 2026 kudasai
