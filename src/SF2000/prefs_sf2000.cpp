/*
 *  prefs_sf2000.cpp - Preferences handling for SF2000
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "prefs.h"

// Platform-specific preferences items
prefs_desc platform_prefs_items[] = {
    {NULL, TYPE_END, false, NULL}  // End marker
};

// Prefs file name
static const char PREFS_FILE_NAME[] = "basilisk_prefs";

/*
 *  Load preferences from file
 */

void LoadPrefs(void) {
    // Load default preferences
    // Actual file loading could be implemented later
}

/*
 *  Save preferences to file
 */

void SavePrefs(void) {
    // Save preferences to file
    // Not implemented yet
}

/*
 *  Add defaults of platform-specific prefs items
 */

void AddPlatformPrefsDefaults(void) {
    // Default CPU type: 68020 (could be changed)
    PrefsReplaceInt32("cpu", 2);  // 2 = 68020

    // Default RAM size: 8 MB (SF2000 has 128MB system RAM)
    PrefsReplaceInt32("ramsize", 8 * 1024 * 1024);

    // Model ID: Mac IIci (5) - compatible with 68020/030
    // Use with Performa 630 ROM for best compatibility
    PrefsReplaceInt32("modelid", 5);

    // No FPU (software emulation via SoftFloat)
    PrefsReplaceBool("fpu", false);

    // Frame skip (1 = no skip, render every frame)
    PrefsReplaceInt32("frameskip", 1);

    // Screen size: 640x480 (emulated internally, scaled to 320x240)
    PrefsReplaceInt32("screen", 0x00028014);  // 640x480x8
}
