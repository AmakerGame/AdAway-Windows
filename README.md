# AdAway for Windows

[![Windows build](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml/badge.svg)](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE.md)

AdAway for Windows is a native Windows desktop app that blocks advertising and tracking domains by managing a clearly marked section in the system hosts file. It is a community Windows port based on the official [AdAway](https://github.com/AdAway/AdAway) project.

## Features

- Download and combine HTTPS hosts sources, including the official AdAway hosts list.
- Add or remove custom blocklist sources.
- Add custom blocked domains and allowlisted domains.
- Back up the original Windows hosts file before the first change.
- Restore that backup from the app at any time.
- Preserve hosts-file content outside AdAway's managed section.
- Flush the Windows DNS cache after applying or restoring rules.
- Build a self-contained Windows x64 release with GitHub Actions.

## Requirements

- Windows 10 or 11, 64-bit.
- An internet connection to download enabled blocklist sources.
- Administrator approval to update the system hosts file. Windows displays a User Account Control prompt when the app starts.

## Install

Download `AdAway-Windows-win-x64.zip` from the latest [GitHub Actions workflow artifact](https://github.com/AmakerGame/AdAway-Windows/actions/workflows/windows.yml) or from a [GitHub release](https://github.com/AmakerGame/AdAway-Windows/releases). Extract the archive and run `AdAway.Windows.exe`. Approve the Windows administrator prompt to allow hosts-file management.

To disable filtering, open **Overview** and choose **Restore original hosts file**. This restores the backup made before AdAway was first applied.

## Build from source

Install the .NET 10 SDK and run:

```powershell
dotnet publish src/AdAway.Windows/AdAway.Windows.csproj `
  --configuration Release `
  --runtime win-x64 `
  --self-contained true `
  -p:PublishSingleFile=true `
  -p:IncludeNativeLibrariesForSelfExtract=true `
  -o publish
```

The same publish command runs on GitHub Actions for pushes, pull requests, and version tags (`v*`). Workflow artifacts are attached to each run; pushing a version tag also creates a GitHub release with the ZIP archive.

## How it works

The app downloads the enabled sources, extracts valid domain rules, filters allowlisted domains, and writes the resulting `0.0.0.0` entries inside its managed section of the Windows hosts file. It saves the original file in `%APPDATA%\AdAway-Windows\hosts.original.bak` before the first apply. Source URLs must use HTTPS. Only host-file formats and plain domain lines are supported; cosmetic browser-filter rules are ignored.

The hosts file works at the system name-resolution level. It cannot hide every ad served from the same domain as site content, and it does not replace a browser content blocker.

## Project origin and license

This repository is a Windows-focused fork of the official [AdAway/AdAway](https://github.com/AdAway/AdAway) repository. The Android application has been replaced by a native Windows implementation. The project remains under the GNU General Public License v3.0; see [LICENSE.md](LICENSE.md). AdAway is an independent community port and is not an official Windows release endorsed by the AdAway maintainers.
