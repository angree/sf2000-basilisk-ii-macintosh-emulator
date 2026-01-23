#!/bin/bash
# Link Basilisk II for SF2000/GB300 FrogUI multicore
# HYBRID: v035 toolchain detection + FrogUI wrapper objects
# Usage: ./link_multicore.sh [SF2000|GB300V2]

set -e

# Add BOTH toolchain paths
export PATH=/tmp/mips32-mti-elf/2019.09-03-2/bin:/opt/mips32-mti-elf/2019.09-03-2/bin:$PATH

FROGGY_TYPE=${1:-SF2000}
MULTICORE=/mnt/c/Temp_FrogUI/sf2000_multicore

MIPS_PREFIX="mips-mti-elf-"

# Smart toolchain detection (from v035)
if [ -x "/tmp/mips32-mti-elf/2019.09-03-2/bin/${MIPS_PREFIX}gcc" ]; then
    MIPS="/tmp/mips32-mti-elf/2019.09-03-2/bin/"
    echo "Toolchain found in /tmp/"
elif [ -x "/opt/mips32-mti-elf/2019.09-03-2/bin/${MIPS_PREFIX}gcc" ]; then
    MIPS="/opt/mips32-mti-elf/2019.09-03-2/bin/"
    echo "Toolchain found in /opt/"
elif command -v ${MIPS_PREFIX}gcc &> /dev/null; then
    MIPS=""
    echo "Toolchain found in PATH"
else
    echo "ERROR: MIPS toolchain not found!"
    exit 1
fi

echo "Building for FROGGY_TYPE: $FROGGY_TYPE"
echo "Using: ${MIPS}${MIPS_PREFIX}gcc"

# Set platform-specific flags and linker script
if [ "$FROGGY_TYPE" = "GB300V2" ]; then
    PLATFORM_FLAGS="-DGB300V2 -DFROGGY_MXMV=0x28"
    CORE_LD="bisrv_GB300_V2-core.ld"
    echo "Platform: GB300 V2 FrogUI"
else
    PLATFORM_FLAGS="-DSF2000 -DFROGGY_MXMV=0x60"
    CORE_LD="bisrv_08_03-core.ld"
    echo "Platform: SF2000 FrogUI"
fi

# Check required files
if [ ! -f "basilisk_libretro_sf2000.a" ]; then
    echo "ERROR: basilisk_libretro_sf2000.a not found!"
    exit 1
fi
if [ ! -f "core.ld" ]; then
    echo "ERROR: core.ld not found!"
    exit 1
fi
if [ ! -f "$CORE_LD" ]; then
    echo "ERROR: $CORE_LD not found!"
    exit 1
fi

# Compiler flags for FrogUI wrapper objects
CFLAGS="-EL -march=mips32 -mtune=mips32 -msoft-float -Os -G0 -mno-abicalls -fno-pic -ffunction-sections -fdata-sections -I${MULTICORE}/libs/libretro-common/include -DDEBUG_XLOG=1 ${PLATFORM_FLAGS}"

echo ""
echo "Compiling FrogUI multicore wrapper objects..."
${MIPS}${MIPS_PREFIX}gcc $CFLAGS -o core_api.o -c ${MULTICORE}/core_api.c
${MIPS}${MIPS_PREFIX}gcc $CFLAGS -o lib.o -c ${MULTICORE}/lib.c
${MIPS}${MIPS_PREFIX}gcc $CFLAGS -o debug.o -c ${MULTICORE}/debug.c
${MIPS}${MIPS_PREFIX}gcc $CFLAGS -o video_sf2000.o -c ${MULTICORE}/video_sf2000.c

echo "Preparing libraries..."
cp basilisk_libretro_sf2000.a libretro_core.a

echo "Linking core.elf with ${CORE_LD}..."
${MIPS}${MIPS_PREFIX}g++ -Wl,-Map=core.elf.map -EL -march=mips32 -mtune=mips32 -msoft-float \
    -Wl,--gc-sections --static -z max-page-size=32 \
    -e __core_entry__ -Tcore.ld ${CORE_LD} -o core.elf \
    -Wl,--start-group core_api.o lib.o debug.o video_sf2000.o libretro_core.a libretro-common.a -lc -Wl,--end-group

echo "Creating binary..."
${MIPS}${MIPS_PREFIX}objcopy -O binary -R .MIPS.abiflags -R .note.gnu.build-id -R ".rel*" core.elf core_87000000

echo "Cleaning up..."
rm -f core_api.o lib.o debug.o video_sf2000.o libretro_core.a core.elf core.elf.map
rm -f core.ld ${CORE_LD} libretro-common.a

SIZE=$(stat -c %s core_87000000)
echo ""
echo "Done! Output: core_87000000 ($SIZE bytes)"
