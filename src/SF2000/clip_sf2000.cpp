/*
 *  clip_sf2000.cpp - Clipboard handling for SF2000 (dummy)
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "clip.h"

#define DEBUG 0
#include "debug.h"

// No clipboard support on SF2000

void ClipInit(void) {
    D(bug("ClipInit()\n"));
}

void ClipExit(void) {
    D(bug("ClipExit()\n"));
}

void GetScrap(void **handle, uint32 type, int32 offset) {
    // No clipboard
}

void PutScrap(uint32 type, void *scrap, int32 length) {
    // No clipboard
}
