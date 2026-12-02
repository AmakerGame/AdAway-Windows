# AdAway for Windows

[![Windows portable builds](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml/badge.svg)](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE.md)

A community Windows port based on the official [AdAway](https://github.com/AdAway/AdAway) project. Its native C interface and behavior are being ported from the official Android source; the reference layouts and resources used for the port are included in `src/AdAway.Windows/Assets/OfficialAdAwayUI`. The app manages advertising and tracking hostnames in the Windows system hosts file.

## Portable downloads

GitHub Actions creates two standalone executable archives on every build:

- `AdAway-Windows-win-x64.zip` for 64-bit Windows.
- `AdAway-Windows-win-x86.zip` for 32-bit Windows.

Download the latest archives from the [Actions builds](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml) or the [Releases page](https://github.com/AmakerGame/AdAway-Windows/releases), extract the ZIP, and run `AdAway-Windows.exe`. No installer is used. Windows asks for administrator access because the app edits the system hosts file.

## Features

- Downloads HTTPS host lists, including the official AdAway list.
- Imports hosts lists from local files as well as HTTPS URLs.
- Can check enabled HTTPS and local-file sources on startup, then separately download and apply their lists.
- Shows applied source rules in paged searchable lists, with per-rule enable/disable, and keeps custom blocked, allowed, and redirected rules separately editable, including add, edit, enable/disable, delete, and copy actions.
- Adds, edits, removes, enables, disables, and classifies host sources as URL or local file and as block, allow, or redirect lists.
- Backs up and restores source settings, custom lists, and disabled-source-rule overrides.
- Saves the original hosts file before the first change.
- Restores the saved hosts file and refreshes the DNS cache.
- Keeps its changes in a marked section of the hosts file.
- Includes local help and the project's official support links.

## Windows-specific limits

This port uses the Windows hosts-file method. AdAway's Android VPN service and root APIs are not Windows features, so this build does not offer them as working protection methods. The hosts-file method does not record a per-request DNS history; the DNS page can open the current Windows resolver cache, which is not a request log. Source checking confirms that enabled HTTPS URLs respond and that local source files can be read; it does not compare remote list versions.

## Build

Build with Visual Studio 2022 C++ tools and CMake:

```powershell
cmake -S src/AdAway.Windows -B build -A x64
cmake --build build --config Release
```

Use `-A Win32` to build the 32-bit version. The GitHub Actions workflow builds both architectures and publishes portable ZIP artifacts. Version tags beginning with `v` attach both archives to a GitHub release.

## Project origin and license

This Windows port uses its own native implementation and is based on the behavior and design of the official [AdAway](https://github.com/AdAway/AdAway) project. It is distributed under GPL v3; see [LICENSE.md](LICENSE.md). This is an independent community port and is not an official Windows release endorsed by the AdAway maintainers.
