<!--
Copyright (C) 2026 ItsJokerZz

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

# Building OrbisHEN

OrbisHEN builds on Linux, or on Windows through WSL, with the SDK and payloads from [ps-payload-dev](https://github.com/ps-payload-dev). They started from [John Törnblom](https://github.com/john-tornblom)'s PS4 payload SDK and payloads, and have been heavily modified since. Use them for the best experience: other SDKs are not supported and may not build OrbisHEN.

- [1. Install the host tools](#1-install-the-host-tools)
- [2. Install the SDK](#2-install-the-sdk)
- [3. Build OrbisHEN](#3-build-orbishen)
- [What the build pulls for you](#what-the-build-pulls-for-you)
- [Build options](#build-options)

## 1. Install the host tools

On Debian or Ubuntu, including WSL:

```sh
sudo apt-get install bash make git curl wget xz-utils python3 clang-format
wget https://apt.llvm.org/llvm.sh && chmod +x llvm.sh && sudo ./llvm.sh 23
sudo apt-get install llvm-23 llvm-23-dev lld-23
```

Any LLVM from 15 up builds OrbisHEN, and the newest one found is used. Set `LLVM_CONFIG=/path/to/llvm-config` to pick another. Building the SDK's libc++ needs Clang 21 or newer.

## 2. Install the SDK

Build and install the [ps-payload-dev SDK](https://github.com/ps-payload-dev/sdk) for PS4. It installs into `/opt/ps-payload-sdk/ps4`:

```sh
git clone https://github.com/ps-payload-dev/sdk.git ps-payload-sdk
cd ps-payload-sdk
make ps4
sudo make ps4 install
make ps4 setenv
sudo -E ./libcxx.sh ps4
```

`make ps4 setenv` saves `PS4_PAYLOAD_SDK` to your shell profile. Open a new terminal afterwards so the build can find the SDK. The libc++ step downloads and builds LLVM's C++ library once, which takes a while.

## 3. Build OrbisHEN

```sh
git clone https://github.com/SirHumza/OrbisHEN.git
cd OrbisHEN
./source/build_project.sh ps4
```

The first build downloads and builds everything listed below, so it takes longer than the ones after it. When it finishes, `output/PS4/` holds `OrbisHEN.elf` and `payload.bin`.

To publish a release that **Update OrbisHEN** can find, attach the ELF as `OrbisHEN-PS4.elf`. The version and build come from `source/common/source/version.cpp`, and each build counts the build number up by one.

## What the build pulls for you

Every build checks its prerequisites first. Anything missing or out of date is downloaded and built with your SDK, and anything already current is skipped. If you are offline, the copies you already have are kept.

| What | Where it comes from |
| --- | --- |
| ELF loader, lib-ptrace, NineS | [ps-payload-dev](https://github.com/ps-payload-dev) |
| ps4-kstuff (PS4) | [ps-payload-dev](https://github.com/ps-payload-dev/ps4-kstuff) |
| ftpsrv, klogsrv, websrv, shsrv, gdbsrv, rpcsrv | [ps-payload-dev](https://github.com/ps-payload-dev), built from source |
| binldr (PS4) | [ps-payload-dev](https://github.com/ps-payload-dev/binldr), built from source |
| nlohmann/json, TinyXML-2, XZ Embedded, MinHook, tiny-AES-c | Their upstream repos, pinned to a tested version |

Downloaded sources go to `assets/deps/`, and the built payloads go to `assets/PS4/`.

## Build options

```sh
./source/build_project.sh ps4 [clean | all | master] [options] [VAR=value ...]
```

| Argument | What it does |
| --- | --- |
| `ps4` | Builds for PS4 (required target) |
| `all` | A normal build (default) |
| `clean` | Deletes the build output |
| `master` | A full rebuild: formats the code, rebuilds every prerequisite and starts the build from scratch |
| `-v`, `--verbose` | Shows every make line |
| `-q`, `--quiet` | Only shows results, warnings and errors |
| `--no-color` | Plain output |
| `--no-log` | Does not write logs to `output/PS4/logs` |
| `JOBS=<n>` | How many jobs make runs at once (default: every CPU core) |
| `LOG_LEVEL=<level>` | `debug`, `step`, `info`, `warn` or `error` |
| `VAR=value` | Passed straight to make, e.g. `DEBUG=1` |

Run `./source/build_project.sh --help` to see them all.
