#!/bin/bash
# Build script for Basilisk II SF2000
# Macintosh 68k emulator
#
# Usage:
#   ./build.sh        - Build library only
#   ./build.sh link   - Build and link to core_87000000

set -e
export PATH=/tmp/mips32-mti-elf/2019.09-03-2/bin:$PATH

CORE_NAME="basilisk"

echo "=== Building Basilisk II for SF2000 ==="
echo "Macintosh 68k Emulator (Mac OS 7.x - 8.1)"
echo ""

# Phase 1: Build libretro core static library
echo "=== Phase 1: Building ${CORE_NAME}_libretro_sf2000.a ==="
make -f Makefile.libretro clean platform=sf2000 2>/dev/null || true
make -f Makefile.libretro platform=sf2000 -j4

# Check if library was created
if [ ! -f "${CORE_NAME}_libretro_sf2000.a" ]; then
    echo "ERROR: ${CORE_NAME}_libretro_sf2000.a not found!"
    exit 1
fi

echo ""
echo "=== Library built successfully! ==="
ls -la ${CORE_NAME}_libretro_sf2000.a

# Phase 2: Link if requested
if [ "$1" = "link" ]; then
    echo ""
    echo "=== Phase 2: Linking to SF2000 binary ==="
    ./link.sh
fi

echo ""
echo "Done!"
