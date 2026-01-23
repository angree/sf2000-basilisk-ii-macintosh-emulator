#!/bin/bash
cd /mnt/c/Temp_Basilisk/MACINTOSH_025
export PATH=/tmp/mips32-mti-elf/2019.09-03-2/bin:$PATH
make -f Makefile.libretro clean platform=sf2000
make -f Makefile.libretro platform=sf2000 -j4
