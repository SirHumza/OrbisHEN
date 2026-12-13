# orbisHEN Host

A static, browser-only launcher for **orbisHEN** on PS4. Open the page on the
console, and it detects the firmware, runs a compatible exploit chain, and loads
orbisHEN. No PC, no USB stick, no file manager.

This folder is the web host. It lives in the orbisHEN repository but does not
build or modify the native code: it consumes `../output/payload.bin` and ships
the pages that deliver it. Keeping it in `host/` keeps the site next to the
build it belongs to without mixing site assets into `source/`.

## Supported firmware

| Firmware | Chain | Notes |
|---|---|---|
| 9.00 | PSFree + Lapse | Code-complete, not hardware-tested by this host |
| 12.00 12.02 12.50 12.52 13.00 13.02 13.04 13.50 13.52 14.00 14.02 | afterglow | Chains tested on hardware by the afterglow authors; this exact payload on them is untested here |
| anything else, including 14.04 | — | Refused before the kernel is touched |

The page reads the firmware from the browser user agent. Unsupported firmware
gets a clear message and the launch button stays disabled.

orbisHEN itself supports PS4 4.74–14.04 once it is running, but a payload can
only start on firmware that has a browser exploit. This host does not invent
chains and does not claim firmware it cannot reach.

## Run it

Locally:

```sh
./serve.sh                 # http://<your-ip>:8000/
ORBISHEN_PORT=8080 ./serve.sh
```

Open the printed address in the PS4 browser. On a supported console the page
offers a four-second countdown and a focused **START** button, so pressing X on
the controller is enough. Add `?auto=0` to the URL to hold the page without the
countdown and launch manually.

GitHub Pages: the workflow in `.github/workflows/pages.yml` publishes this
folder. Set **Settings → Pages → Source: GitHub Actions** once; after that
every push to `release` that touches `host/` deploys it to
`https://<owner>.github.io/OrbisHEN/`. The artifact root is this folder, so the
project URL lands on `index.html`, and the relative links keep working under
the `/OrbisHEN/` path.

Any other static host works the same way: point it at this folder as the site
root.

Each route has its own `.appcache` manifest, so a console only caches the chain
it needs. Rebuild them after changing any shipped file:

```sh
./make-manifest.sh
```

## The payload

`orbishen.bin` is orbisHEN's `output/payload.bin` with a five-byte
`E9 00 00 00 00` jump in front, because the afterglow loader only accepts a raw
payload that starts with `E9`. The jump lands on the original entry point, so
the image runs unchanged. `payload.build.json` records the build, size and
SHA-256 of both files.

The payload is a self-contained bootstrapper: it unpacks the bundled elfldr,
starts it, and sends the packed `orbisHEN.elf` to port 9021. It expects the
exploit chain to leave the process with root and RWX `mmap`, which both chains
do. It does not patch the kernel itself.

To rebuild it from a fresh orbisHEN build:

```sh
./tools/make-payload.sh              # defaults to ../output/payload.bin
./tools/make-payload.sh /path/to/payload.bin
./make-manifest.sh
```

## Layout

```
index.html          landing page and firmware gate
about.html          compatibility, payload provenance, licenses
launch.js           user-agent detection, countdown, controller focus
jb.html / jb.js     afterglow run page for 12.00–14.02
afterglow.js        afterglow kernel stage
core/mem/int64.js   WebKit primitive
ps4_offsets.js      firmware offset tables
9.00/               PSFree + Lapse route for 9.00
orbishen.bin        the payload this host delivers
tools/              payload wrapper
```

## Status and honesty

* Firmware ranges and exploit code come from the upstream projects, not from
  this host.
* The 9.00 route is code-complete but was not run on hardware here.
* Loading this exact orbisHEN build through either route was not run on
  hardware here. The payload is unchanged apart from the loader jump and the
  bootstrapper only needs the privileges both chains already grant.
* A failed kernel attempt can hang the console. Save your game first. Use this
  on hardware you own.

## Credits and licenses

The exploit chains belong to their authors. See `CREDITS.md` and `about.html`.
The host's own files are AGPL-3.0; `jb.js` and `ps4_offsets.js` are MIT from
raw13g; the payload is GPL-3.0 from orbisHEN.
