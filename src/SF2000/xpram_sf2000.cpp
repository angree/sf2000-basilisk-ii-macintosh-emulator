/*
 *  xpram_sf2000.cpp - XPRAM handling for SF2000
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "xpram.h"

#include <stdio.h>
#include <string.h>

#define DEBUG 0
#include "debug.h"

// XPRAM file name
static const char XPRAM_FILE_NAME[] = "xpram.dat";

/*
 *  Load XPRAM from file
 */

void LoadXPRAM(void) {
    D(bug("LoadXPRAM()\n"));

    // Try to load XPRAM from file
    FILE *f = fopen(XPRAM_FILE_NAME, "rb");
    if (f != NULL) {
        fread(XPRAM, 1, XPRAM_SIZE, f);
        fclose(f);
        D(bug("  XPRAM loaded\n"));
    } else {
        // Initialize with zeros
        memset(XPRAM, 0, XPRAM_SIZE);
        D(bug("  XPRAM initialized to zeros\n"));
    }
}

/*
 *  Save XPRAM to file
 */

void SaveXPRAM(void) {
    D(bug("SaveXPRAM()\n"));

    FILE *f = fopen(XPRAM_FILE_NAME, "wb");
    if (f != NULL) {
        fwrite(XPRAM, 1, XPRAM_SIZE, f);
        fclose(f);
        D(bug("  XPRAM saved\n"));
    }
}

/*
 *  Delete XPRAM file
 */

void ZapPRAM(void) {
    D(bug("ZapPRAM()\n"));
    memset(XPRAM, 0, XPRAM_SIZE);
    SaveXPRAM();
}
