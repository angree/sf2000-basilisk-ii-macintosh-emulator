#!/bin/bash
# Link Basilisk II libretro core for SF2000
# Creates core_87000000 binary from basilisk_libretro_sf2000.a

set -e
export PATH=/tmp/mips32-mti-elf/2019.09-03-2/bin:$PATH

# Paths
GB300_MULTICORE="/mnt/c/Temp_Basilisk/gb300_multicore"
BASILISK_DIR="/mnt/c/Temp_Basilisk/MACINTOSH_001"

MIPS="/tmp/mips32-mti-elf/2019.09-03-2/bin/mips-mti-elf-"

echo "=== Linking Basilisk II for SF2000 ==="
echo ""

# Check if library exists
if [ ! -f "$BASILISK_DIR/basilisk_libretro_sf2000.a" ]; then
    echo "ERROR: basilisk_libretro_sf2000.a not found!"
    echo "Run build first: make -f Makefile.libretro platform=sf2000"
    exit 1
fi

cd "$BASILISK_DIR"

# Copy required files from gb300_multicore
echo "Copying linker files from gb300_multicore..."
cp -u "$GB300_MULTICORE/core.ld" .
cp -u "$GB300_MULTICORE/bisrv_08_03-core.ld" .
cp -u "$GB300_MULTICORE/core_api.o" .
cp -u "$GB300_MULTICORE/lib.o" .
cp -u "$GB300_MULTICORE/debug.o" .
cp -u "$GB300_MULTICORE/video_sf2000.o" .
cp -u "$GB300_MULTICORE/libretro-common.a" .

# Link flags
CXX_LDFLAGS="-EL -march=mips32 -mtune=mips32 -msoft-float"
CXX_LDFLAGS="$CXX_LDFLAGS -Wl,--gc-sections --static"
CXX_LDFLAGS="$CXX_LDFLAGS -z max-page-size=32"

CORE_OBJS="core_api.o lib.o debug.o video_sf2000.o"

echo "Linking core.elf..."
${MIPS}g++ -Wl,-Map=core.elf.map $CXX_LDFLAGS \
    -e __core_entry__ -Tcore.ld bisrv_08_03-core.ld \
    -o core.elf \
    -Wl,--start-group \
    $CORE_OBJS \
    basilisk_libretro_sf2000.a \
    libretro-common.a \
    -lc \
    -Wl,--end-group

echo "Creating core_87000000 binary..."
${MIPS}objcopy -O binary \
    -R .MIPS.abiflags \
    -R .note.gnu.build-id \
    -R ".rel*" \
    core.elf core_87000000

# Show result
echo ""
echo "=== Link complete ==="
ls -la core_87000000
${MIPS}size core.elf

echo ""
echo "To install, copy core_87000000 to your SD card:"
echo "  SD:/cores/macintosh/core_87000000"
echo ""
echo "Required files on SD card:"
echo "  SD:/bios/mac.rom (Macintosh ROM, e.g. Performa 630)"
