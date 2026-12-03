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
- Tracks update state per source like the Android app: compares the online `Last-Modified` date with the last download, shows "Up-to-date for…", "Need update for…", "Installed … ago" or "Unknown update status" with the host count of each source, and reports "N up-to-date sources / M outdated sources" on the home screen.
- Can check enabled HTTPS and local-file sources on startup, then separately download and apply their lists.
- Preferences are organized like the Android app: General (Dark theme, Automatic updates), Ad blocking (hosts-file ad blocker, Enable IPv6 support, Backup / restore block rules), with the Updates, hosts-file (Open hosts file, Restore, Redirection IPv4/IPv6) and Backup & restore sub-screens, each row with a title and a summary.
- First run follows the original welcome wizard: method choice, "Syncing / Synced!" and "Support me!" steps with Back / Next / Finish.
- The status line on the overview uses the original wording ("Retrieving sources", "Downloading source …", "Parsing … source", "Hosts file successfully updated", "Source update available", "No source update found", "Default hosts file restored").
- Sources use the original editor model: Label, Location (URL or file), List format (Block / Allow) and "Apply redirected hosts" with the original security warning.
- Follows the Android app's theme preference: system, light or dark (Preferences → Theme). The system mode tracks the Windows app color setting live and the title bar follows it.
- Optional daily update, like the Android app: a Windows scheduled task (created with administrator approval, runs at 12:00) calls `AdAway-Windows.exe --silent-update`, which checks the sources and downloads and applies them only when one is outdated. Disable it from the same Preferences switch.
- Offers the original redirection preferences: the IPv4 and IPv6 redirection addresses (127.0.0.1 and ::1 by default) and the "IPv6 entries" switch. The managed hosts section also lists its sources in a header, like the Android app.
- Shows applied source rules in paged searchable lists, with per-rule enable/disable, and keeps custom blocked, allowed, and redirected rules separately editable, including add, edit, enable/disable, delete, and copy actions.
- Adds, edits, removes, enables, disables, and classifies host sources as URL or local file and as block, allow, or redirect lists.
- Backs up and restores source settings, custom lists, and disabled-source-rule overrides.
- Saves the original hosts file before the first change.
- Restores the saved hosts file and refreshes the DNS cache.
- Keeps its changes in a marked section of the hosts file.
- Includes local help and the project's official support links.

## Windows-specific limits

This port uses the Windows hosts-file method. AdAway's Android VPN service and root APIs are not Windows features, so this build does not offer them as working protection methods. The hosts-file method does not record a per-request DNS history; the DNS page can open the current Windows resolver cache, which is not a request log. Source checking reads the `Last-Modified` header of enabled HTTPS URLs (or the modification time of local files) and compares it with the last download, as the Android app does; sources that do not send the header are treated as outdated after one week.

## Build

Build with Visual Studio 2022 C++ tools and CMake:

```powershell
cmake -S src/AdAway.Windows -B build -A x64
cmake --build build --config Release
```

Use `-A Win32` to build the 32-bit version. The GitHub Actions workflow builds both architectures and publishes portable ZIP artifacts. Version tags beginning with `v` attach both archives to a GitHub release.

## Project origin and license

This Windows port uses its own native implementation and is based on the behavior and design of the official [AdAway](https://github.com/AdAway/AdAway) project. It is distributed under GPL v3; see [LICENSE.md](LICENSE.md). This is an independent community port and is not an official Windows release endorsed by the AdAway maintainers.
