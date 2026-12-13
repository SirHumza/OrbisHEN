#!/bin/sh
# Builds orbishen.bin from the OrbisHEN project's raw payload.
#
#   ./tools/make-payload.sh [../output/payload.bin]
#
# Why a wrapper at all:
#
#   OrbisHEN's payload.bin is a freestanding, position-independent x86-64
#   image. Its Makefile proves that by linking the same objects at 0x400000
#   and at the default base and comparing the two binaries byte for byte. Its
#   first instruction does not need a fixed address -- but the afterglow
#   loader in this host only accepts a raw payload that starts with `e9`
#   (jmp rel32), the same convention hen.bin follows.
#
#   Prepending `e9 00 00 00 00` is a jump to the very next byte: the loader
#   maps the blob at an arbitrary page, jumps to the start, the jump lands on
#   the original entry point at +5, and the image runs exactly as it did
#   before. Nothing else in the image is touched. The 9.00 route maps the same
#   file and enters at offset 0, so it follows the same jump.
#
# The result is deterministic, so the SHA-256 printed below identifies the
# exact build that is shipped.
set -eu
cd "$(dirname "$0")/.."

SRC=${1:-../output/payload.bin}
OUT=orbishen.bin
META=payload.build.json

[ -f "$SRC" ] || { echo "missing build output: $SRC" >&2; exit 1; }

# Refuse an ELF, or a file that was already wrapped.
first=$(dd if="$SRC" bs=1 count=1 2>/dev/null | od -An -tx1 | tr -d ' \n')
[ "$first" != "7f" ] || { echo "$SRC is an ELF, not the raw payload.bin" >&2; exit 1; }
[ "$first" != "e9" ] || { echo "$SRC is already wrapped" >&2; exit 1; }

printf '\351\000\000\000\000' > "$OUT"
cat "$SRC" >> "$OUT"

src_size=$(wc -c < "$SRC" | tr -d ' ')
out_size=$(wc -c < "$OUT" | tr -d ' ')
[ "$out_size" -eq "$((src_size + 5))" ] || { echo "size check failed" >&2; exit 1; }

src_sha=$(shasum -a 256 "$SRC" | cut -d' ' -f1)
out_sha=$(shasum -a 256 "$OUT" | cut -d' ' -f1)

VERSION=$(sed -n 's/^#define VERSION_NAME "\([^"]*\)"/\1/p' \
  ../source/common/source/version.cpp 2>/dev/null || true)
BUILD=$(sed -n 's/^#define PS4_BUILD "\([^"]*\)"/\1/p' \
  ../source/common/source/version.cpp 2>/dev/null || true)

cat > "$META" <<EOF
{
  "name": "orbisHEN",
  "version": "${VERSION:-unknown}",
  "build": "${BUILD:-unknown}",
  "source": "OrbisHEN build output (source/bootstrapper, payload.bin)",
  "source_sha256": "$src_sha",
  "source_size": $src_size,
  "wrapper": "e9 00 00 00 00 (jmp +0)",
  "file": "$OUT",
  "sha256": "$out_sha",
  "size": $out_size
}
EOF

echo "$OUT: $out_size bytes ($src_size + 5 wrapper)"
echo "sha256: $out_sha"
echo "source: $src_sha  $SRC"
echo "wrote $META"
