/*
 *  sys_sf2000.cpp - System dependent routines for SF2000
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "main.h"
#include "macos_util.h"
#include "prefs.h"
#include "user_strings.h"
#include "sys.h"

#include <stdio.h>
#include <string.h>

#define DEBUG 0
#include "debug.h"

// File handle structure
struct file_handle {
    char *name;         // Copy of device/file name
    FILE *f;            // File pointer
    bool is_file;       // Flag: plain file or device?
    bool is_floppy;     // Flag: floppy device
    bool is_cdrom;      // Flag: CD-ROM device
    bool read_only;     // Copy of Sys_open() flag
    loff_t start_byte;  // Size of file header (if any)
    loff_t file_size;   // Size of file data
};

// Open file/device handles
file_handle *floppy_fh = NULL;
file_handle *cdrom_fh = NULL;

// Currently loaded disk image path (defined in libretro-basilisk.cpp)
extern char sf2000_disk_path[512];

/*
 *  Initialization
 */

void SysInit(void) {
    D(bug("SysInit()\n"));
}

/*
 *  Deinitialization
 */

void SysExit(void) {
    D(bug("SysExit()\n"));
}

/*
 *  Mount first floppy disk
 */

void SysMountFirstFloppy(void) {
    // Try to mount disk from sf2000_disk_path
    if (sf2000_disk_path[0] != 0) {
        // Set as floppy preference
        PrefsReplaceString("floppy", sf2000_disk_path);
    }
}

/*
 *  v024: Check if file exists
 */
static bool file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return true;
    }
    return false;
}

/*
 *  v024: Multi-disk support
 *  If loaded file is "Game.dsk", search for CD images in subfolder:
 *    Game/Game.cd1, Game/Game.cd2, ... Game/Game.cd9
 *  This avoids cluttering the ROM list with multiple entries per game.
 */
static int multi_disk_count = 0;
static char multi_disk_paths[9][512];

static void detect_multi_disks(void) {
    multi_disk_count = 0;

    if (sf2000_disk_path[0] == 0) {
        return;
    }

    // Find directory and filename
    char dir_path[512];
    char filename[256];
    char basename[256];

    strncpy(dir_path, sf2000_disk_path, sizeof(dir_path) - 1);
    dir_path[sizeof(dir_path) - 1] = '\0';

    // Find last slash to separate directory from filename
    char *last_slash = strrchr(dir_path, '/');
    if (!last_slash) {
        last_slash = strrchr(dir_path, '\\');
    }

    if (last_slash) {
        strncpy(filename, last_slash + 1, sizeof(filename) - 1);
        filename[sizeof(filename) - 1] = '\0';
        *(last_slash + 1) = '\0';  // Keep trailing slash in dir_path
    } else {
        // No directory, file is in current dir
        strncpy(filename, dir_path, sizeof(filename) - 1);
        filename[sizeof(filename) - 1] = '\0';
        dir_path[0] = '\0';
    }

    // Get basename (filename without extension)
    strncpy(basename, filename, sizeof(basename) - 1);
    basename[sizeof(basename) - 1] = '\0';

    char *last_dot = strrchr(basename, '.');
    if (last_dot) {
        *last_dot = '\0';  // Remove extension
    }

    // Search for CD images in subfolder: dir/basename/basename.cd1, .cd2, etc.
    // Example: /roms/Game.dsk -> /roms/Game/Game.cd1, /roms/Game/Game.cd2
    for (int i = 1; i <= 9; i++) {
        char cd_path[512];
        snprintf(cd_path, sizeof(cd_path), "%s%s/%s.cd%d",
                 dir_path, basename, basename, i);

        if (file_exists(cd_path)) {
            strncpy(multi_disk_paths[multi_disk_count], cd_path, sizeof(multi_disk_paths[0]) - 1);
            multi_disk_paths[multi_disk_count][sizeof(multi_disk_paths[0]) - 1] = '\0';
            multi_disk_count++;
            D(bug("Multi-disk found: %s\n", cd_path));
        }
    }

    D(bug("Multi-disk detection: found %d additional disks\n", multi_disk_count));
}

/*
 *  This gets called when no "floppy" prefs items are found
 *  It scans for available floppy drives and/or disk images
 */

void SysAddFloppyPrefs(void) {
    // Add main disk path if set
    if (sf2000_disk_path[0] != 0) {
        PrefsAddString("floppy", sf2000_disk_path);
    }

    // v024: Detect multi-disk images
    detect_multi_disks();
}

/*
 *  This gets called when no "disk" prefs items are found
 *  v024: Now adds multi-disk images (.cd1, .cd2, etc.) as hard disks
 */

void SysAddDiskPrefs(void) {
    // v024: Add any detected multi-disk images as hard disks
    for (int i = 0; i < multi_disk_count; i++) {
        PrefsAddString("disk", multi_disk_paths[i]);
        D(bug("Added multi-disk as hard disk: %s\n", multi_disk_paths[i]));
    }
}

/*
 *  This gets called when no "cdrom" prefs items are found
 */

void SysAddCDROMPrefs(void) {
    // No CD-ROM support
}

/*
 *  Add default serial prefs
 */

void SysAddSerialPrefs(void) {
    // No serial support
}

/*
 *  Open file/device, returns file handle
 */

void *Sys_open(const char *name, bool read_only) {
    D(bug("Sys_open(%s, %s)\n", name, read_only ? "ro" : "rw"));

    // Open file
    FILE *f = fopen(name, read_only ? "rb" : "r+b");
    if (f == NULL) {
        D(bug("  failed to open\n"));
        return NULL;
    }

    // Get file size
    fseek(f, 0, SEEK_END);
    loff_t size = ftell(f);
    fseek(f, 0, SEEK_SET);

    // Create file handle
    file_handle *fh = new file_handle;
    fh->name = strdup(name);
    fh->f = f;
    fh->is_file = true;
    fh->is_floppy = (strstr(name, ".dsk") != NULL || strstr(name, ".img") != NULL);
    fh->is_cdrom = false;
    fh->read_only = read_only;
    fh->start_byte = 0;
    fh->file_size = size;

    D(bug("  opened, size=%d\n", (int)size));
    return fh;
}

/*
 *  Close file/device
 */

void Sys_close(void *arg) {
    file_handle *fh = (file_handle *)arg;
    if (fh == NULL)
        return;

    D(bug("Sys_close(%s)\n", fh->name));

    if (fh->f)
        fclose(fh->f);
    if (fh->name)
        free(fh->name);
    delete fh;
}

/*
 *  Read "length" bytes from file/device, starting at "offset"
 */

size_t Sys_read(void *arg, void *buffer, loff_t offset, size_t length) {
    file_handle *fh = (file_handle *)arg;
    if (fh == NULL || fh->f == NULL)
        return 0;

    fseek(fh->f, fh->start_byte + offset, SEEK_SET);
    return fread(buffer, 1, length, fh->f);
}

/*
 *  Write "length" bytes to file/device, starting at "offset"
 */

size_t Sys_write(void *arg, void *buffer, loff_t offset, size_t length) {
    file_handle *fh = (file_handle *)arg;
    if (fh == NULL || fh->f == NULL || fh->read_only)
        return 0;

    fseek(fh->f, fh->start_byte + offset, SEEK_SET);
    return fwrite(buffer, 1, length, fh->f);
}

/*
 *  Return size of file/device
 */

loff_t SysGetFileSize(void *arg) {
    file_handle *fh = (file_handle *)arg;
    if (fh == NULL)
        return 0;

    return fh->file_size - fh->start_byte;
}

/*
 *  Eject volume (if media is removable)
 */

void SysEject(void *arg) {
    file_handle *fh = (file_handle *)arg;
    if (fh == NULL)
        return;

    D(bug("SysEject(%s)\n", fh->name));
    // No ejection on SF2000
}

/*
 *  Format volume (if media is removable)
 */

bool SysFormat(void *arg) {
    return false;  // Cannot format
}

/*
 *  Check if file/device is read-only
 */

bool SysIsReadOnly(void *arg) {
    file_handle *fh = (file_handle *)arg;
    if (fh == NULL)
        return true;

    return fh->read_only;
}

/*
 *  Check if the given file handle is a fixed or a removable disk
 */

bool SysIsFixedDisk(void *arg) {
    file_handle *fh = (file_handle *)arg;
    if (fh == NULL)
        return true;

    return !fh->is_floppy;
}

/*
 *  Check if a disk is inserted (for removable disks)
 */

bool SysIsDiskInserted(void *arg) {
    file_handle *fh = (file_handle *)arg;
    if (fh == NULL)
        return false;

    return fh->f != NULL;
}

/*
 *  Prevent medium removal (if applicable)
 */

void SysPreventRemoval(void *arg) {
    // No-op
}

/*
 *  Allow medium removal (if applicable)
 */

void SysAllowRemoval(void *arg) {
    // No-op
}

/*
 *  Read CD-ROM TOC
 */

bool SysCDReadTOC(void *arg, uint8 *toc) {
    return false;  // No CD-ROM support
}

/*
 *  Read CD-ROM position
 */

bool SysCDGetPosition(void *arg, uint8 *pos) {
    return false;
}

/*
 *  Play CD-ROM audio
 */

bool SysCDPlay(void *arg, uint8 start_m, uint8 start_s, uint8 start_f, uint8 end_m, uint8 end_s, uint8 end_f) {
    return false;
}

/*
 *  Pause CD-ROM audio
 */

bool SysCDPause(void *arg) {
    return false;
}

/*
 *  Resume CD-ROM audio
 */

bool SysCDResume(void *arg) {
    return false;
}

/*
 *  Stop CD-ROM audio
 */

bool SysCDStop(void *arg, uint8 lead_out_m, uint8 lead_out_s, uint8 lead_out_f) {
    return false;
}

/*
 *  Scan CD-ROM audio
 */

bool SysCDScan(void *arg, uint8 start_m, uint8 start_s, uint8 start_f, bool reverse) {
    return false;
}

/*
 *  Set CD-ROM audio volume
 */

void SysCDSetVolume(void *arg, uint8 left, uint8 right) {
    // No-op
}

/*
 *  Get CD-ROM audio volume
 */

void SysCDGetVolume(void *arg, uint8 &left, uint8 &right) {
    left = right = 0;
}

/*
 *  Idle functions (CPU yielding when nothing to do)
 */

void idle_wait(void) {
    // On SF2000, we don't yield - single threaded
}

void idle_resume(void) {
    // No-op
}

/*
 *  Get microsecond time
 */

extern uint64 GetTicks_usec(void);

void Microseconds(uint32 &hi, uint32 &lo) {
    uint64 t = GetTicks_usec();
    hi = (uint32)(t >> 32);
    lo = (uint32)(t & 0xFFFFFFFF);
}
