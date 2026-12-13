#!/bin/sh
# make release: a zip for every model in build/release, from a clean build of what is committed.
set -e
cd "$(dirname "$0")/.."
[ -z "$(git status --porcelain)" ] || { echo "release: commit first, the build date is the commit's"; exit 1; }
VERSION=$(sed -n 's/^#define FW_VERSION "\(.*\)"/\1/p' src/common/version.h)
rm -rf build/obj build/*/obj build/release
mkdir -p build/release
make boards > build/release.log
pack() {  # folder of the image, name of the zip, the model in words, a warning
    NAME=MightySweep-$VERSION-$2
    DIR=build/release/$NAME
    mkdir "$DIR"
    cp "$1/update.bin" "$1/update.bin.sha256" LICENSE CREDITS.md FONTS.md docs/INSTALL.md docs/MODELS.md "$DIR"
    printf '%s\n' "MightySweep $VERSION for the $3. Not for any other model." ${4:+"" "$4"} "" \
        "Read INSTALL.md and MODELS.md before you install update.bin." "Manual and source code of this version:" \
        "https://github.com/pingpongshow/MightySweep/tree/v$VERSION" > "$DIR/README.txt"
    (cd build/release && zip -qrX "$NAME.zip" "$NAME" && rm -r "$NAME")
}
E="EXPERIMENTAL: this file has never run on one. It has only been tested on a computer. Have your way back ready first."
pack build NanoVNA-F-V2 "SYSJOINT NanoVNA-F V2"
pack build/f-v3 EXPERIMENTAL-NanoVNA-F-V3 "SYSJOINT NanoVNA-F V3" "$E"
pack build/f EXPERIMENTAL-NanoVNA-F "original NanoVNA-F" "$E"
pack build/h4 EXPERIMENTAL-NanoVNA-H4 "NanoVNA-H4" "$E"
pack build/v2 EXPERIMENTAL-NanoVNA-V2-4inch "NanoVNA V2 with the 4-inch 480 x 320 display (SAA-2N)" "$E"
pack build/litevna64 EXPERIMENTAL-LiteVNA-64 "LiteVNA 64" "$E"
(cd build/release && shasum -a 256 *.zip > SHA256SUMS && cat SHA256SUMS)
