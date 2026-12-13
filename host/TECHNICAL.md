# How this host works

This site is a thin, static shell around three independent pieces of work:

* **PSFree + Lapse** — the browser and kernel exploit chain for PS4 9.00, by
  anonymous and contributors;
* **afterglow** — the browser exploit chain for PS4 12.00–14.02, by
  well0nez/m0zz;
* **orbisHEN** — the homebrew enabler payload, by SirHumza (descended from
  ItsJokerZz's nexHEN).

The host's job is to get from "page loaded in the PS4 browser" to "orbisHEN
running" in one press. Everything here is static; there is no server-side
component.

## The chain, end to end

1. **Landing page.** `index.html` reads the console user agent, displays the
   firmware and refuses anything without a kernel stage. The button is a real
   navigation. On 9.00 it goes to `9.00/index.html`; on 12.00–14.02 it goes to:

   ```
   jb.html?log=1&afterglow=run&payload=orbishen.bin
   ```

2. **Host stage — `jb.js` (12.00–14.02).** The raw13g host builds an arbitrary
   read/write primitive inside the WebProcess from a WebKit bug. It exposes
   exactly four things to the kernel stage: a syscall primitive (`sc`), buffer
   addresses, memory read/write, and a keep-alive array for allocations. It then
   imports `afterglow.js` dynamically.

3. **Kernel stage — `afterglow.js` (12.00–14.02).** One stage per firmware. It
   leaves the kernel readable and writable, the process at uid 0, and `mmap`
   handing out RWX pages. The GoldHEN-compatible patch set is only applied on
   the `mode=goldhen` path; this host takes the direct raw-payload path, so the
   kernel keeps just afterglow's own changes.

4. **Payload (12.00–14.02).** Because the URL carries `payload=orbishen.bin`
   and does not carry `mode=goldhen`, `afterglow.js` takes its **raw payload**
   path. It maps `orbishen.bin` RWX, copies and verifies it, resolves
   `pthread_create` from the WebKit import slot, starts the payload on a thread
   and reports `enabler running`.

5. **orbisHEN.** The payload is a freestanding bootstrapper. It unpacks the
   `orbisHEN.elf` and `elfldr` images embedded inside it, starts the bundled
   elfldr, connects to it on port 9021, and hands it the ELF. elfldr loads
   orbisHEN as a native process. orbisHEN then brings up its daemons and
   restarts ShellUI. The browser tab is usually torn down at that point;
   orbisHEN is not.

## The 9.00 route

`9.00/index.html` is a branded entry page with its own firmware gate. On a PS4
9.00 user agent it imports `alert.mjs`, which loads `psfree.mjs`; PSFree obtains
arbitrary read/write in the WebProcess. `lapse.mjs` then takes over:

* Lapse selects its 9.00 kernel parameters (`lapse/ps4/900.mjs`) and patches the
  kernel with `kpatch/900.bin`, built from `kpatch/900.c`. Lapse's patch leaves
  a kexec gate at syscall **661**, not 11.
* The host additionally installs a gate at `sysent[11] = kbase + 0x1100520`
  (derived from Lapse's `sysent[661]` offset 0x1107f00, stride 0x30). It was
  added for an earlier orbisHEN/nexHEN payload that entered the kernel through
  the classic SDK `kexec` syscall. The current orbisHEN build loads itself
  through elfldr and does not reference `kexec`; the gate is left in place
  because it is part of the route that was exercised, and it changes no slot
  the current payload uses.
* `runPayload("../orbishen.bin")` fetches the payload with XHR, pads it to four
  bytes, maps it RWX, copies the full image through a typed-array shadow, and
  starts it with `pthread_create`. It deliberately does **not** `munmap` the
  payload or call it directly: orbisHEN restarts ShellUI, so it needs its own
  thread.

## The payload artifact

`orbishen.bin` is built from orbisHEN's `output/payload.bin`:

* orbisHEN's Makefile builds `payload.bin` from its bootstrapper with
  `objcopy -O binary --only-section=.text`. The Makefile links the same objects
  at 0x400000 and at the default base and compares the results byte for byte,
  so the image is position independent. Its first instruction is the function
  prologue `55 48 89 E5` (`push rbp; mov rbp, rsp`), not a jump.
* afterglow recognises a raw payload by its first byte: `E9`, an x86 `jmp
  rel32`, exactly like `hen.bin`. Without it the blob is refused.
* The host prepends five bytes:

  ```
  E9 00 00 00 00     jmp +0
  55 48 89 E5 ...    orbisHEN payload.bin, untouched
  ```

  The jump lands on the first real instruction. Because the image is position
  independent, the shift does not matter; it is entered at offset 0 on both
  routes. `tools/make-payload.sh` rebuilds the file and writes
  `payload.build.json` with both SHA-256 sums.

The payload contains no external file references: the ELF and elfldr are XZ
compressed inside it and unpacked into anonymous RWX memory. It needs uid 0 and
RWX `mmap`, which both chains provide.

## Firmware coverage

The afterglow kernel stage and its offset tables exist for these versions only:

```
14.02 14.00
13.52 13.50 13.04 13.02 13.00
12.52 12.50 12.02 12.00
```

Each was confirmed on hardware by the afterglow authors. A version outside
this list is refused in `jb.js` before any kernel address is written, and the
landing page disables the button. 14.04 is deliberately not in the list: the
chain was patched there and no public browser exploit exists at the time of
writing.

The 9.00 route uses PSFree + Lapse. Upstream Lapse covers 7.00–9.60, but this
host exposes only 9.00: the kernel parameters and built `900.bin` are the only
pair wired into the page and tested. The route is code-complete but has not
been run on hardware by this repository; PSFree and Lapse themselves are
public and widely used on 9.00.

orbisHEN's own compatibility range (PS4 4.74–14.04) describes the firmware its
kernel patches know about. It does not extend the exploit's reach: without a
browser chain for firmware *X*, this host cannot load orbisHEN on firmware *X*.

## What has and has not been tested

| Piece | Status |
|---|---|
| afterglow chains on 12.00–14.02 | Tested on hardware by the afterglow authors |
| PSFree + Lapse 9.00 route | Code-complete, not hardware-tested here |
| orbisHEN build used here | Built from the local source; ELF and payload inspected |
| This exact payload through either chain | **Not tested on hardware here** |

The gap is the last two rows. The payload is unchanged apart from the five-byte
jump and the bootstrapper only needs the privileges both chains grant, but that
is an argument, not a test. Treat the first run as unverified.

## The referrer guard

`jb.js` arms the chain only when the run page was reached from `index.html` in
the same directory. The PS4 browser restores the last page after an enabler
restarts ShellUI; without the guard, a page left on the armed URL would fire
the exploit again with nobody in front of the screen. The guard is client-side,
so it holds on GitHub Pages and on a local server alike.

## Offline cache

The PS4 browser honours HTML5 Application Cache. There is one manifest per
route, so a console only downloads the chain it can actually run:

| Manifest | Declared by | Contents |
|---|---|---|
| `cache.appcache` | `index.html` | landing page, about page, launcher, styles, logos |
| `cache-afterglow.appcache` | `jb.html` | afterglow host, offset tables, primitive, payload |
| `cache-900.appcache` | `9.00/index.html` | PSFree + Lapse modules, kpatch, payload |

Each lists its files with a content hash, so any edit changes the manifest and
the console refetches. `make-manifest.sh` rebuilds all three; run it after
changing any file. GitHub Pages may serve a manifest with a type the browser
ignores, in which case online use is unaffected and offline caching simply
does not engage. `serve.sh` sets `text/cache-manifest` and revalidation headers
for local use.

A 9.00 console caches roughly 1.9 MB (payload plus the Lapse modules); the
afterglow route is about the same. A first visit needs the network to fill the
manifest; after that, the host can start while offline if the browser kept it.

## Risks and limits

This is a kernel exploit. A failed WebKit attempt costs nothing and can be
retried; a failed kernel attempt can hang the console. The original afterglow
documentation describes one unrecoverable case where the kernel reads a stack
pointer out of a reclaimed object that another allocation won — the console
dies with no message. Save your game before running.

* No persistence: everything lives until reboot.
* No system files are modified.
* The browser tab closing during boot is expected (ShellUI restart).
* 14.04 is not supported.
* The 9.00 PSFree + Lapse integration has not been hardware-tested here.
* This payload through either chain has not been hardware-tested here.
* Use it on hardware you own.

## Provenance

`afterglow.js` and its patch sets are AGPL-3.0 work by well0nez/m0zz. `jb.js`,
`ps4_offsets.js` and the page scaffolding come from raw13g under MIT.
`core.js`, `mem.js` and `int64.js` are a reworked fork of slopkit's primitive;
slopkit carries no license and raw13g's MIT notice explicitly excludes those
files, so no license grant reaches them from either side. They are shipped
here unchanged as part of the afterglow host, with this provenance recorded.
The `9.00/` route is PSFree + Lapse, AGPL-3.0; its modifications (branded page,
syscall 11 gate, XHR payload loader) are documented in `9.00/about.html` and
this file. orbisHEN is GPL-3.0; only the five-byte loader header is added to
its binary. See `CREDITS.md` for the full list.
