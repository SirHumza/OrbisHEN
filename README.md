<!--
Copyright (C) 2026 ItsJokerZz
Copyright (C) 2026 SirHumza

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 3, or (at your option) any
later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; see the file COPYING. If not, see
<http://www.gnu.org/licenses/>.
-->

<p align="center">
  <img src="source/bootstrapper/assets/images/icons/logo.png" alt="OrbisHEN logo" width="180">
</p>

<h1 align="center">OrbisHEN</h1>

<p align="center">
  A homebrew enabler for PS4: a native toolbox, instant plugins and everything else you need.
</p>

<p align="center">
  <a href="https://github.com/SirHumza/OrbisHEN/releases/latest"><img src="https://img.shields.io/github/v/release/SirHumza/OrbisHEN?include_prereleases&style=flat-square&label=version&color=8957e5" alt="Latest version"></a>
  <a href="https://github.com/SirHumza/OrbisHEN/releases"><img src="https://img.shields.io/github/downloads/SirHumza/OrbisHEN/total?style=flat-square&label=downloads&color=2ea44f" alt="Downloads"></a>
  <a href="https://github.com/SirHumza/OrbisHEN/actions/workflows/build.yml"><img src="https://img.shields.io/github/actions/workflow/status/SirHumza/OrbisHEN/build.yml?branch=main&style=flat-square&label=build" alt="Build status"></a>
  <img src="https://img.shields.io/badge/PS4-003791?style=flat-square" alt="PS4">
  <a href="LICENSE"><img src="https://img.shields.io/badge/GPLv3%2B-d73a49?style=flat-square" alt="License: GPLv3+"></a>
  <a href="https://discord.gg/RjG4Whf"><img src="https://img.shields.io/badge/Discord-5865f2?style=flat-square&logo=discord&logoColor=white" alt="Discord"></a>
</p>

---

## Contents

- [Getting started](#getting-started)
- [Why OrbisHEN](#why-orbishen)
- [Switching to OrbisHEN](#switching-to-orbishen)
- [Features](#features)
  - [Toolbox](#toolbox)
  - [Home screen and library](#home-screen-and-library)
  - [Game overlay](#game-overlay)
  - [Payloads and plugins](#payloads-and-plugins)
  - [Cheats](#cheats)
  - [Package installer](#package-installer)
  - [Services](#services)
  - [System tools](#system-tools)
- [Something went wrong?](#something-went-wrong)
- [Documentation](#documentation)
- [Credits](#credits)
  - [Thanks to](#thanks-to)
  - [Testers](#testers)
  - [Built on](#built-on)
- [Support](#support)
- [License](#license)

## Getting started

| Console | Firmware |
| --- | --- |
| PS4 | 4.74 to 14.04 |

Core HEN features such as fake PKG support rely on kstuff on PS4.

1. Run the exploit for your console and firmware.
2. Load OrbisHEN:
   - **PS4**: load `payload.bin` from your exploit host or USB, or send `OrbisHEN-PS4.elf` to an ELF loader on port 9021.
3. Open **Settings > ★ OrbisHEN Toolbox**, or the toolbox entry in the quick menu.

Put payloads, plugins and packages in `/data/OrbisHEN/payloads`, `plugins` and `pkgs` over FTP, or [anywhere else OrbisHEN looks](docs/configuration.md#where-orbishen-looks-for-files).

## Why OrbisHEN

- **A HEN made for PS4.** The native toolbox, settings and features are part of the same project.
- **Plugins load instantly.** When a game starts, OrbisHEN holds it at its entry point, loads its plugins, then lets it go. Plugins are in place before the game runs any of its own code, so ones that patch start-up, menus or early checks work too, not just the ones that can wait until the game is already running.
- **Per-game plugins from the toolbox.** Pick a game, press a plugin, done. No ini files to edit.
- **No reboots to recover.** Reload ShellUI or restart OrbisHEN from the toolbox, and it comes back by itself after rest mode.

## Switching to OrbisHEN

OrbisHEN speaks the same language as the HENs you already use, so your tools keep working:

- Homebrew that asks etaHEN to jailbreak it over port 9028 gets the same answer from OrbisHEN.
- **PS4**: the installer is on 12800, and the BIN loader on 9090 as with GoldHEN.
- The Discord RPC server uses etaHEN's protocol, so the same PC client works, now for PS4 games too.
- `plugins.ini` keeps the familiar `[DEFAULT]`, title ID and `?autoload` layout, and GoldHEN-style plugins get their `plugin_load` and `plugin_unload` calls.
- Cheats come from your pick of etaHEN's, GoldHEN's or OnionHEN's cheat repositories.

## Features

Everything below is available on PS4.

### Toolbox

- Native pages in the system Settings and the quick menu, reachable from anywhere with a controller shortcut.
- Close the running app, reload ShellUI or restart OrbisHEN without rebooting.
- The console's own Debug Settings and Debug Menu.
- Built-in updater. It checks for a new release once per boot and lets you know when one is out, ready to download from the toolbox.

> [!NOTE]
> Before v1.05 the updater downloaded from a testing repository instead of the official OrbisHEN releases. This is fixed in v1.05, and the testing repository is kept up to date until 2027 so older versions can still update.

### Home screen and library

- Title IDs on each game tile.
- Console Info Overlay on the home screen: model, serial number, operation mode and more.
- A game's options menu gains **★ OrbisHEN Cheats**, **★ Delete Update** and **Go to Game Hub**.

### Game overlay

- Frame rate, CPU, memory, temperatures, fan speed and more, drawn over any game.
- Placed, sized, coloured and ordered how you like.
- Hidden while a PS VR headset is in use.

### Payloads and plugins

- Start or stop any payload, or load it at startup in the order you choose.
- ELF payloads; **PS4**: BIN payloads too.
- Load or unload plugins in the running game.
- Autoload plugins for every title or chosen titles.

### Cheats

- Cheats and master codes for the running game, from the toolbox, a game's options menu or a shortcut.
- Download the latest cheats for the running game, or every cheat at once.

### Package installer

- Finds packages on internal storage and every connected drive.
- Install one, or queue several and install them all.
- Install from a URL, a path on the console or a web upload page.

### Services

Turn each one on or off in **Configuration > Services**.

| Service | Port |
| --- | --- |
| ELF Loader (elfldr) | 9021 |
| BIN Loader (binldr), **PS4** | 9090 |
| FTP Server (ftpsrv) | 2121 |
| Kernel Log Server (klogsrv) | 3232 |
| Web Server (websrv) | 8080 |
| Shell Server (shsrv) | 2323 |
| Debug Server (gdbsrv) | 2159 |
| Discord RPC Server (rpcsrv) | 8000 |

### System tools

- Fan target.
- USB and external drives inside apps and games.
- Close the disc player or eject the disc OrbisHEN was loaded from.
- Clock sync.
- Remote Play pairing.

## Something went wrong?

- Logs are in `/data/OrbisHEN/logs/` (`bootstrapper.txt` and `daemon.txt`); grab them over FTP.
- For live output, connect any TCP client or klog viewer to port 3232 on the console.
- Try **Reload ShellUI** or **Restart Daemon** in **Configuration > Debug** before rebooting.
- Still stuck? [Open a bug report](https://github.com/SirHumza/OrbisHEN/issues/new/choose) with the logs attached.

## Documentation

| Document | What is in it |
| --- | --- |
| [docs/toolbox.md](docs/toolbox.md) | Every toolbox page and option |
| [docs/configuration.md](docs/configuration.md) | Defaults, and every file OrbisHEN keeps with its keys and format |
| [docs/building.md](docs/building.md) | Building OrbisHEN from source |

## Credits

OrbisHEN is maintained by [SirHumza](https://github.com/SirHumza). It is based on [nexHEN](https://github.com/ItsJokerZz/nexHEN) by [ItsJokerZz](https://github.com/ItsJokerZz), standing on the shoulders of the PlayStation homebrew scene. Upstream attribution is in [CREDITS.md](CREDITS.md).

### Thanks to

<table>
  <tr><td>LightningMods</td><td>John Törnblom</td><td>EchoStretch</td><td>Specter</td><td>Sleirsgoevy</td></tr>
  <tr><td>earthonion</td><td>OSM (Master Odin)</td><td>SiSTRo</td><td>Flatz</td><td>qwertyoruiopz</td></tr>
  <tr><td>fail0verflow</td><td>Kiwidog</td><td>ChendoChap</td><td>Drakmor</td><td>Buzzer-re</td></tr>
  <tr><td>Znullptr</td><td>Al-Azif</td><td>BestPig</td><td>Sonic-Iso</td><td>zecoxao</td></tr>
  <tr><td>SocraticBliss</td><td>Biorn1950</td><td>idc</td><td>Joonie</td><td>Vortex</td></tr>
  <tr><td>red_prig</td><td>Kernel Panic</td><td>TheMagịcalBlob</td><td>Niels Lohmann</td><td>Lee Thomason</td></tr>
  <tr><td>kokke</td><td>Lasse Collin</td><td>Igor Pavlov</td><td>Tsuda Kageyu</td><td>Michael Maltsev</td></tr>
  <tr><td>Andrey Unis</td><td>Vyacheslav Patkov</td><td>illusionyy</td><td>Bucanero</td></tr>
</table>

…and everyone else who helped along the way <3

### Testers

<table>
  <tr><td>ArabPixel</td><td>kalaposfos</td><td>zReal</td><td>Grum</td></tr>
  <tr><td>GOTAY</td><td>RaringM</td><td>Nobody64</td><td>Optus</td></tr>
</table>

### Built on

| Project | Used for |
| --- | --- |
| [etaHEN](https://github.com/etaHEN/etaHEN) and its forks, [PS4-HEN](https://github.com/Scene-Collective/ps4-hen), [Orbis Toolbox](https://github.com/OSM-Made/Orbis-Toolbox) | Reference for the HEN, toolbox and ShellUI work |
| [PS4](https://github.com/ps4-payload-dev/sdk) Payload SDK, [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain), [StubMaker](https://github.com/OSM-Made/StubMaker) | Toolchains and library stubs |
| [elfldr](https://github.com/ps-payload-dev/elfldr), [NineS](https://github.com/ps-payload-dev/NineS), [ps4-kstuff](https://github.com/ps-payload-dev/ps4-kstuff) | Loading payloads, injection and kernel patches |
| [MinHook](https://github.com/TsudaKageyu/minhook), [nlohmann/json](https://github.com/nlohmann/json), [TinyXML-2](https://github.com/leethomason/tinyxml2), [tiny-AES-c](https://github.com/kokke/tiny-AES-c), [XZ Embedded](https://github.com/tukaani-project/xz-embedded) | Hooks, JSON, XML, AES and compression |
| [psdevwiki.com](https://www.psdevwiki.com) | Documentation |

## Support

- **Bugs and ideas**: [open an issue](https://github.com/SirHumza/OrbisHEN/issues/new/choose).
- **Community**: the [Discord](https://discord.gg/RjG4Whf), which is not a support server.
- **Donations**: [GitHub Sponsors](https://www.github.com/sponsors/ItsJokerZz) <3

## License

GNU General Public License v3.0 or later; see [LICENSE](LICENSE) and [REUSE.toml](REUSE.toml).
