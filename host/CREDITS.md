# Credits

This host exists because other people published their work. Names and licences
are kept here and in the page footer.

## orbisHEN

* **SirHumza** — [github.com/SirHumza/OrbisHEN](https://github.com/SirHumza/OrbisHEN)
  — orbisHEN, its bootstrapper, toolbox, daemons and logo artwork. **GPL-3.0**.
* **ItsJokerZz** — [github.com/ItsJokerZz/nexHEN](https://github.com/ItsJokerZz/nexHEN)
  — the homebrew enabler orbisHEN descends from. **GPL-3.0**.
* The payload here was built from the local orbisHEN source at version
  **v1.10**; the exact build number and SHA-256 of both files are in
  `payload.build.json`. It is orbisHEN's `output/payload.bin` with a five-byte
  `E9 00 00 00 00` loader header in front and nothing else changed.
* Corresponding source for the payload is the orbisHEN repository above, at the
  commit it was built from.

## PSFree + Lapse (9.00 route)

* **anonymous** and contributors — [github.com/Al-Azif/psfree-lapse](https://github.com/Al-Azif/psfree-lapse)
  — the PSFree WebKit exploit, Lapse kernel exploit, PS4 9.00 parameters, ROP
  chains and kernel patch. Licensed **AGPL-3.0** (`9.00/LICENSE`).
* The 9.00 route here is their code with a branded entry page, a second
  `syscall 11` kexec gate, and an XHR/pthread payload loader. Changes are
  documented in `9.00/about.html` and `TECHNICAL.md`.
* `kpatch/900.bin` was rebuilt from the included `kpatch/900.c` with LLVM 18
  (`-nostdlib`, `-Tscript.ld`, `objcopy -O binary --only-section=.text`).

## afterglow (12.00–14.02 route)

* **well0nez**, **m0zz** — [github.com/well0nez/afterglow-web](https://github.com/well0nez/afterglow-web)
  — the PS4 browser kernel exploit (WebKit stage, kernel stages, offset tables,
  firmware testing) and its documentation. Licensed **AGPL-3.0**.
* Testers credited upstream: **John / janisslsm** (12.xx and 13.xx),
  **Shiroe Galleu** (13.02), and the rest of the afterglow test group.

## raw13g host

* **raw13g** — [github.com/raw13g/raw13g.github.io](https://github.com/raw13g/raw13g.github.io)
  — `jb.js`, `ps4_offsets.js` and the page scaffolding, **MIT** (see
  `LICENSE-raw13g`).
* **aminegold0** — [silverps4hen](https://github.com/aminegold0/silverps4hen),
  the rebuilt host afterglow's browser scaffolding descends from.

## The primitive

* **jordyidk** — [github.com/jordyidk/slopkit](https://github.com/jordyidk/slopkit)
  — the WebKit primitive that `core.js`, `mem.js` and `int64.js` descend from.
  slopkit has no license file; raw13g's MIT notice excludes these files. They
  are redistributed here as part of the afterglow host, with provenance
  recorded in `TECHNICAL.md`, and no new license is claimed over them.

## The PS4 patch lineage

* **SiSTRo** — GoldHEN
* **TheFlow**, **ChendoChap**, **AlAzif**, **LightningMods**, **@egycnq**,
  **Big_Wadger**, **Pharaoh2k** and everyone else whose kernel patches,
  offsets and sandbox-escape work these payloads build on.
* Everyone who publishes findings instead of sitting on them.

## This host

* Landing page, firmware gate, payload wrapper, rebrand and packaging:
  the orbisHEN Host contributors, building on the nexHEN web host.
* The exploit code is PSFree/Lapse and afterglow's; the enabler is orbisHEN's.
  The host claims neither.

## Licenses

| Component | License |
|---|---|
| `afterglow.js` | AGPL-3.0 |
| `9.00/` PSFree + Lapse route, including `kpatch/900.bin` | AGPL-3.0 |
| This host's original files (`index.html`, `about.html`, `style.css`, `launch.js`, docs, scripts) | AGPL-3.0 |
| `jb.js`, `ps4_offsets.js`, page scaffolding from raw13g | MIT (`LICENSE-raw13g`) |
| `core.js`, `mem.js`, `int64.js` (slopkit fork via raw13g) | no separate grant; see above |
| orbisHEN payload and logo | GPL-3.0 |
| `orbishen.bin` wrapper script | AGPL-3.0 |

The full AGPL-3.0 text is in `LICENSE`. Because the site ships and serves
AGPL-licensed code, the complete corresponding source is this repository.
