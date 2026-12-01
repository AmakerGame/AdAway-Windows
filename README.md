# AdAway for Windows

[![Windows portable builds](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml/badge.svg)](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE.md)

A community Windows port based on the official [AdAway](https://github.com/AdAway/AdAway) project. Its native C home screen is translated from the official AdAway 6.1.4 `home_content.xml` and `home_activity.xml`; the original UI source files used for the translation are included in `src/AdAway.Windows/Assets/OfficialAdAwayUI`. The app manages advertising and tracking hostnames in the Windows system hosts file.

## Portable downloads

GitHub Actions creates two standalone executable archives on every build:

- `AdAway-Windows-win-x64.zip` for 64-bit Windows.
- `AdAway-Windows-win-x86.zip` for 32-bit Windows.

Download the latest archives from the [Actions builds](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml) or the [Releases page](https://github.com/AmakerGame/AdAway-Windows/releases), extract the ZIP, and run `AdAway-Windows.exe`. No installer is used. Windows asks for administrator access because the app edits the system hosts file.

## Features

- Downloads HTTPS host lists, including the official AdAway list.
- Supports custom sources and allow/block domain lists.
- Saves the original hosts file before the first change.
- Restores the saved hosts file and refreshes the DNS cache.
- Keeps its changes in a marked section of the hosts file.

## Build

Build with Visual Studio 2022 C++ tools and CMake:

```powershell
cmake -S src/AdAway.Windows -B build -A x64
cmake --build build --config Release
```

Use `-A Win32` to build the 32-bit version. The GitHub Actions workflow builds both architectures and publishes portable ZIP artifacts. Version tags beginning with `v` attach both archives to a GitHub release.

## Project origin and license

This Windows port uses its own native implementation and is based on the behavior and design of the official [AdAway](https://github.com/AdAway/AdAway) project. It is distributed under GPL v3; see [LICENSE.md](LICENSE.md). This is an independent community port and is not an official Windows release endorsed by the AdAway maintainers.
