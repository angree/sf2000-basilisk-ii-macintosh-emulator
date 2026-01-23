/*
 *  main_sf2000.cpp - Startup code for SF2000 libretro
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 *
 *  v003: Added proper ROM loading and comprehensive logging
 *  v006: Fixed CPU execution - now runs per-frame instead of blocking forever
 *  v007: Fixed per-frame cycles - 500000 cycles/frame via counter in newcpu.cpp
 *  v008: Fixed interrupt delivery - trigger for non-Classic ROMs before HasMacStarted()
 *  v009: Added all video depths (1,2,4,8-bit) for proper 256 color support
 *  v010: Changed Mac resolution to 640x480 (2:1 scaling to 320x240)
 *  v017: CPU Speed/Slowdown - adjustable cycles per frame for better performance
 */

#include "sysdeps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>

#include "cpu_emulation.h"
#include "sys.h"
#include "rom_patches.h"
#include "xpram.h"
#include "timer.h"
#include "video.h"
#include "emul_op.h"
#include "prefs.h"
#include "macos_util.h"
#include "user_strings.h"
#include "main.h"

/* UAE CPU includes for per-frame execution */
#include "newcpu.h"
#include "spcflags.h"

/* SF2000 diagnostic logging */
#include "sf2000_diag.h"

#define DEBUG 0
#include "debug.h"

/* From newcpu.cpp - needed to control execution */
extern bool quit_program;
extern int32 frame_cycles_remaining;
#define CYCLES_PER_FRAME 500000

// Constants
const char ROM_FILE_NAME[] = "mac.rom";
const int SCRATCH_MEM_SIZE = 0x10000;  // Size of scratch memory area

// Global variables
int CPUType;
bool CPUIs68060;
int FPUType;
bool TwentyFourBitAddressing;

/* Import settings from libretro-basilisk.cpp */
extern int sf2000_opt_cpu_type;   /* 0=68020, 1=68030, 2=68040 */
extern int sf2000_opt_ram_size;   /* 0=4MB, 1=8MB, 2=16MB, 3=32MB (v025) */
extern int sf2000_opt_timing;     /* v021: 0=NTSC 60Hz, 1=PAL 50Hz */
extern int sf2000_opt_modelid;    /* v030: 0=Auto, 1=Mac IIci(5), 2=Quadra 900(14), 3=Quadra 650(17) */

/* v017: CPU Speed/Slowdown - get cycles per frame from libretro menu */
extern "C" int sf2000_get_cycles_per_frame(void);

/* v036: Cycle correction mode - get from libretro menu */
extern "C" int sf2000_get_cycle_correction(void);

// RAM/ROM pointers (defined in basilisk_glue.cpp)
extern uint8 *RAMBaseHost;
extern uint8 *ROMBaseHost;

static uint8 last_xpram[XPRAM_SIZE];  // Buffer for monitoring XPRAM changes

#if USE_SCRATCHMEM_SUBTERFUGE
uint8 *ScratchMem = NULL;  // Scratch memory for Mac ROM writes
#endif

bool emerg_quit = false;  // Flag: emergency quit requested

// SF2000 specific
static bool basilisk_initialized = false;
static bool memory_allocated = false;

// ROM path from libretro
static char current_rom_path[512];

// Firmware filesystem functions (from sf2000_multicore linker)
extern "C" {
    int fs_open(const char *path, int flags, int perms);
    ssize_t fs_read(int fd, void *buf, size_t count);
    int fs_close(int fd);
    off_t fs_lseek(int fd, off_t offset, int whence);
}

// Firmware file flags
#define FS_O_RDONLY 0x0000

/*
 *  Debug print function (used by newcpu.cpp)
 */
void sf2000_debug_print(const char *fmt, ...) {
    // Forward to xlog if available, otherwise no-op
#ifdef SF2000
    // Use xlog for SF2000
    va_list args;
    va_start(args, fmt);
    // Simple forwarding - xlog doesn't support va_list
    // Just use XLOG macro for important messages
    va_end(args);
#endif
}

/*
 *  Load ROM file - returns size or 0 on error
 */
static uint32 LoadROMFile(const char *path) {
    XLOG("LoadROMFile: %s", path);

    // Try firmware fs_open first
    int fd = fs_open(path, FS_O_RDONLY, 0);
    XLOG("  fs_open returned: %d", fd);

    if (fd < 0) {
        XLOG("  fs_open failed, trying stdio open...");
        // Try standard open as fallback
        fd = open(path, O_RDONLY);
        XLOG("  stdio open returned: %d", fd);
        if (fd < 0) {
            XLOG("ERROR: Cannot open ROM file!");
            return 0;
        }
    }

    // Get file size using fs_lseek
    off_t size = fs_lseek(fd, 0, SEEK_END);
    XLOG("  fs_lseek SEEK_END returned: %d", (int)size);

    if (size <= 0) {
        XLOG("  fs_lseek failed, trying stdio lseek...");
        size = lseek(fd, 0, SEEK_END);
        XLOG("  stdio lseek returned: %d", (int)size);
    }

    // Seek back to start
    fs_lseek(fd, 0, SEEK_SET);
    lseek(fd, 0, SEEK_SET);

    if (size <= 0) {
        XLOG("ERROR: Cannot determine ROM size!");
        fs_close(fd);
        close(fd);
        return 0;
    }

    XLOG("  ROM file size: %d bytes", (int)size);

    // Check for header (odd size to 64K boundary)
    uint32 rom_start = size & 0xFFFF;
    uint32 rom_size = size - rom_start;

    XLOG("  rom_start (header): %d", rom_start);
    XLOG("  rom_size (data): %d", rom_size);

    // Validate ROM size
    if (rom_size != 64*1024 && rom_size != 128*1024 &&
        rom_size != 256*1024 && rom_size != 512*1024 &&
        rom_size != 1024*1024) {
        XLOG("ERROR: Invalid ROM size %d (expected 64K-1MB)", rom_size);
        fs_close(fd);
        close(fd);
        return 0;
    }

    // Skip header if present
    if (rom_start > 0) {
        XLOG("  Skipping %d byte header", rom_start);
        fs_lseek(fd, rom_start, SEEK_SET);
        lseek(fd, rom_start, SEEK_SET);
    }

    // Read ROM into memory
    XLOG("  Reading ROM into memory at %p...", ROMBaseHost);
    ssize_t bytes_read = fs_read(fd, ROMBaseHost, rom_size);
    XLOG("  fs_read returned: %d", (int)bytes_read);

    if (bytes_read <= 0) {
        XLOG("  fs_read failed, trying stdio read...");
        bytes_read = read(fd, ROMBaseHost, rom_size);
        XLOG("  stdio read returned: %d", (int)bytes_read);
    }

    fs_close(fd);
    close(fd);

    if (bytes_read != (ssize_t)rom_size) {
        XLOG("ERROR: Read only %d of %d bytes!", (int)bytes_read, rom_size);
        return 0;
    }

    XLOG("  ROM loaded successfully: %d bytes", rom_size);

    // Log first 16 bytes of ROM for verification
    xlog_hex("ROM header", ROMBaseHost, 16);

    return rom_size;
}

/*
 *  Allocate memory for Mac RAM and ROM
 */
static bool AllocateMemory(uint32 ram_size) {
    XLOG_STEP(1, "AllocateMemory");
    XLOG("  RAM size: %d MB", ram_size / (1024*1024));

    // Allocate RAM + ROM (1MB for ROM)
    uint32 total_size = ram_size + 0x100000;
    XLOG("  Total allocation: %d bytes", total_size);

    uint8 *mem = (uint8 *)malloc(total_size);
    if (mem == NULL) {
        XLOG("ERROR: Cannot allocate %d bytes!", total_size);
        return false;
    }

    XLOG("  malloc returned: %p", mem);

    // Clear memory
    XLOG("  Clearing memory...");
    memset(mem, 0, total_size);

    // Set pointers
    RAMBaseHost = mem;
    ROMBaseHost = mem + ram_size;

    XLOG("  RAMBaseHost = %p", RAMBaseHost);
    XLOG("  ROMBaseHost = %p", ROMBaseHost);

#if USE_SCRATCHMEM_SUBTERFUGE
    // Allocate scratch memory
    XLOG("  Allocating scratch memory...");
    ScratchMem = (uint8 *)malloc(SCRATCH_MEM_SIZE);
    if (ScratchMem == NULL) {
        XLOG("ERROR: Cannot allocate scratch memory!");
        free(RAMBaseHost);
        RAMBaseHost = NULL;
        ROMBaseHost = NULL;
        return false;
    }
    memset(ScratchMem, 0, SCRATCH_MEM_SIZE);
    XLOG("  ScratchMem = %p", ScratchMem);
#endif

    memory_allocated = true;
    XLOG("  Memory allocated OK");
    return true;
}

/*
 *  Free allocated memory
 */
static void FreeMemory(void) {
    XLOG("FreeMemory");

#if USE_SCRATCHMEM_SUBTERFUGE
    if (ScratchMem) {
        free(ScratchMem);
        ScratchMem = NULL;
    }
#endif

    if (RAMBaseHost) {
        free(RAMBaseHost);
        RAMBaseHost = NULL;
        ROMBaseHost = NULL;
    }

    memory_allocated = false;
}

/*
 *  One tick (called by libretro per frame)
 *  v008: Fixed interrupt delivery - must trigger for non-Classic ROMs even before HasMacStarted()
 *        This matches PSP/Unix/Windows implementations
 *  v021: PAL/NTSC timing support - 50Hz or 60Hz based on setting
 */
static void one_tick(void) {
    static int tick_counter = 0;

    // Trigger VBL interrupt (60Hz for NTSC, 50Hz for PAL)
    // For non-Classic ROMs (like Quadra 650), ALWAYS trigger interrupts
    // For Classic ROMs, only after Mac has started
    if (ROMVersion != ROM_VERSION_CLASSIC || HasMacStarted()) {
        SetInterruptFlag(INTFLAG_60HZ);
        TriggerInterrupt();

        // 1 second timer - ticks per second depends on timing mode
        // PAL = 50 ticks/sec, NTSC = 60 ticks/sec
        int ticks_per_second = sf2000_opt_timing ? 50 : 60;
        if (++tick_counter >= ticks_per_second) {
            tick_counter = 0;
            SetInterruptFlag(INTFLAG_1HZ);
            TriggerInterrupt();

            // Check XPRAM changes
            if (memcmp(last_xpram, XPRAM, XPRAM_SIZE)) {
                memcpy(last_xpram, XPRAM, XPRAM_SIZE);
                SaveXPRAM();
            }
        }
    }
}

/*
 *  Main initialization - called from libretro
 */
bool BasiliskInit(const char *rom_path, const char *disk_path) {
    XLOG_ENTER("BasiliskInit");
    XLOG("  rom_path: %s", rom_path ? rom_path : "(null)");
    XLOG("  disk_path: %s", disk_path ? disk_path : "(null)");

    // Save ROM path
    if (rom_path) {
        strncpy(current_rom_path, rom_path, sizeof(current_rom_path) - 1);
        current_rom_path[sizeof(current_rom_path) - 1] = '\0';
    }

    // Initialize preferences (no command line args on SF2000)
    XLOG_STEP(2, "PrefsInit");
    AddPrefsDefaults();
    AddPlatformPrefsDefaults();
    LoadPrefs();  // Load from default location (no-op on SF2000)

    // Get RAM size from menu option
    // v025: Added 32MB option
    static const uint32 ram_sizes[] = {4*1024*1024, 8*1024*1024, 16*1024*1024, 32*1024*1024};
    RAMSize = ram_sizes[sf2000_opt_ram_size];
    XLOG("  RAMSize from menu: %d MB", RAMSize / (1024*1024));

    // Set CPU type from menu option
    static const int cpu_types[] = {2, 3, 4};  // 68020, 68030, 68040
    CPUType = cpu_types[sf2000_opt_cpu_type];
    CPUIs68060 = false;
    FPUType = (CPUType >= 4) ? 1 : 0;  // 68040 has built-in FPU
    XLOG("  CPUType from menu: 680%d0, FPU=%d", CPUType, FPUType);

    // v025: CRITICAL - Update "cpu" and "fpu" preferences so InitAll() uses our settings!
    // Without this, InitAll() reads from prefs which are always set to 68020 in defaults.
    PrefsReplaceInt32("cpu", CPUType);
    PrefsReplaceBool("fpu", FPUType != 0);
    XLOG("  Updated prefs: cpu=%d, fpu=%d", CPUType, FPUType);

    // v030: Model ID - use menu setting if not Auto, otherwise auto-detect from CPU
    // 0=Auto, 1=Mac IIci(5), 2=Quadra 900(14), 3=Quadra 650(17)
    static const int modelid_values[] = {0, 5, 14, 17};  // 0 = auto
    int modelid;
    if (sf2000_opt_modelid == 0) {
        // Auto: 68020/68030 = Mac IIci, 68040 = Quadra 900
        modelid = (CPUType >= 4) ? 14 : 5;
        XLOG("  ModelID Auto: %d (%s)", modelid, (modelid == 14) ? "Quadra 900" : "Mac IIci");
    } else {
        modelid = modelid_values[sf2000_opt_modelid];
        const char *names[] = {"", "Mac IIci", "Quadra 900", "Quadra 650"};
        XLOG("  ModelID Manual: %d (%s)", modelid, names[sf2000_opt_modelid]);
    }
    PrefsReplaceInt32("modelid", modelid);

    // Allocate RAM and ROM memory
    if (!AllocateMemory(RAMSize)) {
        XLOG("ERROR: AllocateMemory failed!");
        return false;
    }

    // Set memory base for UAE CPU
    XLOG_STEP(3, "Setting memory base");
#if REAL_ADDRESSING || DIRECT_ADDRESSING
    MEMBaseDiff = (uintptr)RAMBaseHost;
    RAMBaseMac = 0;
    ROMBaseMac = Host2MacAddr(ROMBaseHost);
    XLOG("  MEMBaseDiff = 0x%08X", (unsigned int)MEMBaseDiff);
    XLOG("  RAMBaseMac = 0x%08X", RAMBaseMac);
    XLOG("  ROMBaseMac = 0x%08X", ROMBaseMac);
#else
    XLOG("  (not REAL/DIRECT addressing)");
#endif

    // Load ROM file
    XLOG_STEP(4, "Loading ROM");
    ROMSize = LoadROMFile(current_rom_path);
    if (ROMSize == 0) {
        XLOG("ERROR: ROM load failed!");
        FreeMemory();
        return false;
    }
    XLOG("  ROMSize = %d", ROMSize);

    // Initialize everything (this calls CheckROM internally)
    XLOG_STEP(5, "InitAll");
    if (!InitAll()) {
        XLOG("ERROR: InitAll failed!");
        FreeMemory();
        return false;
    }
    XLOG("  InitAll completed OK");

    // v006: Reset 68k CPU but DON'T call Start680x0() which blocks forever!
    // Instead, we'll run CPU per-frame in BasiliskRun()
    XLOG_STEP(6, "m68k_reset (not Start680x0!)");
    m68k_reset();
    XLOG("  m68k_reset completed - CPU ready for per-frame execution");

    basilisk_initialized = true;
    XLOG_EXIT("BasiliskInit");
    XLOG("Basilisk II initialized successfully!");
    return true;
}

/*
 *  Run one frame of emulation
 *  v007: Uses cycle counter (500000 cycles/frame) instead of SPCFLAG_BRK in one_tick
 *        This matches how UAE4ALL/Castaway handle per-frame execution
 *  v017: CPU Speed/Slowdown - cycles per frame adjustable via menu
 *        100%=500000, 90%=450000, ..., 20%=100000 cycles
 *  v036: Cycle correction modes for smoother frame pacing:
 *        Adaptive: Track cycle debt, add to next frame's budget
 *        Smooth: Maintain cycle bank with carryover between frames
 */
void BasiliskRun(void) {
    static int run_count = 0;
    static int32 cycle_debt = 0;    /* v036: Debt from previous frame (Adaptive mode) */
    static int32 cycle_bank = 0;    /* v036: Accumulated cycles (Smooth mode) */
    run_count++;

    // Log first 5 frames to see if we're being called
    if (run_count <= 5) {
        XLOG("BasiliskRun frame %d", run_count);
    }

    if (!basilisk_initialized) {
        if (run_count <= 5) XLOG("  NOT INITIALIZED!");
        return;
    }

    // Clear break flag and quit_program so CPU can run
    quit_program = false;
    SPCFLAGS_CLEAR(SPCFLAG_BRK);

    // v017: Get base cycle count from menu (GFX Boost setting)
    int base_cycles = sf2000_get_cycles_per_frame();
    int cycles_this_frame = base_cycles;

    // v036: Apply cycle correction based on mode
    int correction_mode = sf2000_get_cycle_correction();

    if (correction_mode == 1) {
        /* Adaptive mode: Add debt from previous frame to catch up
         * If CPU needed more cycles than budgeted, give extra this frame
         * Cap at 2x base to prevent runaway acceleration */
        cycles_this_frame = base_cycles + cycle_debt;
        if (cycles_this_frame > base_cycles * 2) {
            cycles_this_frame = base_cycles * 2;
        }
        if (cycles_this_frame < base_cycles / 2) {
            cycles_this_frame = base_cycles / 2;  /* Don't go below half */
        }
    } else if (correction_mode == 2) {
        /* Smooth mode: Maintain a cycle bank that carries over
         * This prevents bursty execution by smoothing work across frames */
        cycle_bank += base_cycles;
        /* Cap bank at 2x base to prevent accumulation during idle */
        if (cycle_bank > base_cycles * 2) {
            cycle_bank = base_cycles * 2;
        }
        cycles_this_frame = cycle_bank;
    }

    frame_cycles_remaining = cycles_this_frame;

    if (run_count <= 5) XLOG("  Calling one_tick...");

    // Set up 60Hz interrupt (no longer sets SPCFLAG_BRK)
    one_tick();

    if (run_count <= 5) XLOG("  Calling m68k_do_execute (cycles=%d, mode=%d)...", cycles_this_frame, correction_mode);

    // Execute CPU until cycle counter reaches 0 (sets SPCFLAG_BRK in newcpu.cpp)
    m68k_do_execute();

    // v036: After execution, update correction state
    if (correction_mode == 1) {
        /* Adaptive: Calculate debt for next frame
         * If frame_cycles_remaining is negative, we needed more cycles */
        if (frame_cycles_remaining < 0) {
            cycle_debt = -frame_cycles_remaining;  /* Positive debt */
        } else {
            cycle_debt = 0;  /* No debt if we had cycles left over */
        }
    } else if (correction_mode == 2) {
        /* Smooth: Update bank with remaining cycles
         * Negative remaining means we overdrew, positive means surplus */
        cycle_bank = frame_cycles_remaining;
        /* Don't let debt accumulate too much */
        if (cycle_bank < -base_cycles) {
            cycle_bank = -base_cycles;
        }
    } else {
        /* Off mode: Reset correction state */
        cycle_debt = 0;
        cycle_bank = 0;
    }

    if (run_count <= 5) XLOG("  Frame %d done (remaining=%d, debt=%d, bank=%d)", run_count, frame_cycles_remaining, cycle_debt, cycle_bank);
}

/*
 *  Shutdown emulation
 */
void BasiliskExit(void) {
    XLOG_ENTER("BasiliskExit");

    if (!basilisk_initialized) {
        XLOG("  Not initialized, skipping");
        return;
    }

    // Deinitialize everything
    XLOG("  ExitAll");
    ExitAll();

    // Free memory
    XLOG("  FreeMemory");
    FreeMemory();

    // Exit preferences
    XLOG("  PrefsExit");
    PrefsExit();

    basilisk_initialized = false;
    XLOG_EXIT("BasiliskExit");
}

/*
 *  Quit emulator
 */
void QuitEmulator(void) {
    XLOG("QuitEmulator called");
    emerg_quit = true;
}

/*
 *  Code was patched, flush caches if necessary (do nothing for UAE CPU)
 */
void FlushCodeCache(void *start, uint32 size) {
    // No-op for interpreted CPU
}

/*
 *  SIGINT handler, enters mon
 */
void sigint_handler(...) {
    // No-op on SF2000
}

/*
 *  Mutexes (no threads on SF2000)
 */
struct B2_mutex {
    int dummy;
};

B2_mutex *B2_create_mutex(void) {
    return new B2_mutex;
}

void B2_lock_mutex(B2_mutex *mutex) {
    // No-op - single threaded
}

void B2_unlock_mutex(B2_mutex *mutex) {
    // No-op - single threaded
}

void B2_delete_mutex(B2_mutex *mutex) {
    delete mutex;
}

/*
 *  Interrupt flags (directly accessible on single-threaded system)
 */
uint32 InterruptFlags = 0;

void SetInterruptFlag(uint32 flag) {
    InterruptFlags |= flag;
}

void ClearInterruptFlag(uint32 flag) {
    InterruptFlags &= ~flag;
}

/*
 *  Display alert
 */
void ErrorAlert(const char *text) {
    XLOG("ERROR ALERT: %s", text);
}

void WarningAlert(const char *text) {
    XLOG("WARNING: %s", text);
}

bool ChoiceAlert(const char *text, const char *pos, const char *neg) {
    XLOG("CHOICE: %s", text);
    return true;  // Always yes
}
