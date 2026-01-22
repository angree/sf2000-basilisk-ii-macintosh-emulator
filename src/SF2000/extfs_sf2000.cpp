/*
 *  extfs_sf2000.cpp - MacOS file system for SF2000 (dummy)
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "prefs.h"
#include "extfs.h"
#include "extfs_defs.h"

#define DEBUG 0
#include "debug.h"

// No ExtFS support on SF2000 for now

/*
 *  Initialization
 */

void ExtFSInit(void) {
    D(bug("ExtFSInit()\n"));
}

/*
 *  Deinitialization
 */

void ExtFSExit(void) {
    D(bug("ExtFSExit()\n"));
}

/*
 *  Add volume to ext fs
 */

void ExtFSAddVolume(void *fsvol) {
    // No-op
}

/*
 *  File system operations (all return error)
 */

int16 ExtFSOpen(uint32 pb, uint32 dirID) {
    return -43;  // fnfErr - file not found
}

int16 ExtFSGetWDInfo(uint32 pb, uint32 vcb) {
    return -43;
}

int16 ExtFSHGetVInfo(uint32 pb, uint32 vcb) {
    return -43;
}

void get_finfo(const char *path, uint32 finfo, uint32 fxinfo, bool is_dir) {
    // No-op
}

void set_finfo(const char *path, uint32 finfo, uint32 fxinfo, bool is_dir) {
    // No-op
}

uint32 IsVolumeMounted(const char *path) {
    return 0;
}
