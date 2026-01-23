/*
 * Basilisk II Macintosh 68k emulator - libretro core for SF2000
 */

/* ===== VERSION - CHANGE ONLY HERE ===== */
#define BASILISK_VERSION "v038"
/* ======================================= */

/*
 * Based on Basilisk II PSP port by Chilly Willy
 * Ported to SF2000 using libretro API pattern from UAE4ALL/Castaway
 *
 * (C) 2024 - SF2000 port
 * Original Basilisk II (C) 1997-2005 Christian Bauer
 *
 * v038: RMB Mode option - Cmd+LMB (Warcraft 2) or Opt+LMB (Settlers 2)
 * v037: Menu reorganized with section headers, Sharp scaling mode, L+R toggle fix in zoom
 * v036: Cycle Correction modes (Adaptive/Smooth) for smoother frame pacing
 * v035: L/R Zoom mode with pan support, removed unreliable save states
 * v033: Save states support - full CPU/FPU/RAM/XPRAM/Timer/ADB state serialization
 * v032: L+R instant toggle mouse/keyboard mode with 2-sec notification
 * v031: Fixed CPU detection - explicitly write CPUFlag to low memory $12F
 * v030: Added Model ID menu option, fixed B button Cmd+click timing
 * v029: OSK improvements - smaller, lowercase default, shift toggle, caps highlight,
 *        Excel special chars, mouse default for P1
 * v028: Single VERSION define, pad 2 modes, OSK fixes, mouse mode improvements
 * v027B: VBL audio hook - audio triggered during VideoInterrupt()
 * v024: Fixed audio Execute68k re-entry crash, multi-disk support
 */

#include "libretro.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* Basilisk II headers */
extern "C" {
#include "sysdeps.h"
}
#include "cpu_emulation.h"
#include "main.h"
#include "prefs.h"
#include "user_strings.h"
#include "video.h"
#include "adb.h"

/* SF2000 diagnostic logging */
#ifdef SF2000
extern "C" void xlog(const char *fmt, ...);
#define XLOG(fmt, ...) xlog("BASILISK: " fmt "\n", ##__VA_ARGS__)
#define XLOG_ENTER(func) xlog("BASILISK: >>> %s\n", func)
#define XLOG_EXIT(func) xlog("BASILISK: <<< %s\n", func)
#else
#include <stdio.h>
#define XLOG(fmt, ...) printf("BASILISK: " fmt "\n", ##__VA_ARGS__)
#define XLOG_ENTER(func) printf("BASILISK: >>> %s\n", func)
#define XLOG_EXIT(func) printf("BASILISK: <<< %s\n", func)
#endif

/* Framebuffer: 320x240 RGB565 */
#define SCREEN_WIDTH  320
#define SCREEN_HEIGHT 240

/* External frame buffer from video_sf2000.cpp */
extern uint16 *sf2000_frame_buffer;

/* External audio functions from audio_sf2000.cpp (v027B) */
extern "C" void sf2000_audio_set_enabled(bool enabled);
extern "C" bool sf2000_audio_get_enabled(void);
extern "C" int sf2000_audio_get_samples(void);   /* v027B: Get sample count (audio triggered via VBL hook) */
extern "C" int sf2000_audio_process(void);       /* DEPRECATED - use sf2000_audio_get_samples() */
extern "C" int16_t* sf2000_audio_get_buffer(void); /* v024: Get buffer pointer */
extern "C" void sf2000_audio_clear(void);        /* v024: Clear buffer */
extern "C" int sf2000_audio_callback(int16_t **buffer_out); /* Legacy, deprecated */

/* Libretro callbacks */
static retro_environment_t environ_cb;
static retro_video_refresh_t video_cb;
static retro_audio_sample_t audio_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t input_poll_cb;
static retro_input_state_t input_state_cb;

/* ROM/disk paths */
static char rom_path[512];
static char disk_path[512];

/* Disk path shared with sys_sf2000.cpp */
char sf2000_disk_path[512];

/* Directory paths from libretro */
static const char *system_directory = NULL;
static const char *save_directory = NULL;
static const char *content_directory = NULL;

/* Emulator state */
static bool basilisk_initialized = false;
static int libretro_frame_count = 0;

/* Version string - defined at top of file */

/*===========================================================================*/
/* CONFIG SYSTEM - v016 (fixed paths like QPSX)                               */
/*===========================================================================*/

/* Config paths - same location as QPSX uses */
#define CONFIG_DIR "/mnt/sda1/cores/config"
#define GLOBAL_CONFIG_PATH CONFIG_DIR "/basilisk.cfg"

/* Config file paths */
static char game_config_path[512];
static char current_game_name[256];

/*===========================================================================*/
/* MENU SYSTEM - v012                                                         */
/*===========================================================================*/

/* 5x7 font bitmap (ASCII 32-127) */
static const unsigned char font5x7[] = {
    0x00,0x00,0x00,0x00,0x00, /* 32 space */
    0x00,0x00,0x5F,0x00,0x00, /* 33 ! */
    0x00,0x07,0x00,0x07,0x00, /* 34 " */
    0x14,0x7F,0x14,0x7F,0x14, /* 35 # */
    0x24,0x2A,0x7F,0x2A,0x12, /* 36 $ */
    0x23,0x13,0x08,0x64,0x62, /* 37 % */
    0x36,0x49,0x55,0x22,0x50, /* 38 & */
    0x00,0x05,0x03,0x00,0x00, /* 39 ' */
    0x00,0x1C,0x22,0x41,0x00, /* 40 ( */
    0x00,0x41,0x22,0x1C,0x00, /* 41 ) */
    0x08,0x2A,0x1C,0x2A,0x08, /* 42 * */
    0x08,0x08,0x3E,0x08,0x08, /* 43 + */
    0x00,0x50,0x30,0x00,0x00, /* 44 , */
    0x08,0x08,0x08,0x08,0x08, /* 45 - */
    0x00,0x60,0x60,0x00,0x00, /* 46 . */
    0x20,0x10,0x08,0x04,0x02, /* 47 / */
    0x3E,0x51,0x49,0x45,0x3E, /* 48 0 */
    0x00,0x42,0x7F,0x40,0x00, /* 49 1 */
    0x42,0x61,0x51,0x49,0x46, /* 50 2 */
    0x21,0x41,0x45,0x4B,0x31, /* 51 3 */
    0x18,0x14,0x12,0x7F,0x10, /* 52 4 */
    0x27,0x45,0x45,0x45,0x39, /* 53 5 */
    0x3C,0x4A,0x49,0x49,0x30, /* 54 6 */
    0x01,0x71,0x09,0x05,0x03, /* 55 7 */
    0x36,0x49,0x49,0x49,0x36, /* 56 8 */
    0x06,0x49,0x49,0x29,0x1E, /* 57 9 */
    0x00,0x36,0x36,0x00,0x00, /* 58 : */
    0x00,0x56,0x36,0x00,0x00, /* 59 ; */
    0x00,0x08,0x14,0x22,0x41, /* 60 < */
    0x14,0x14,0x14,0x14,0x14, /* 61 = */
    0x41,0x22,0x14,0x08,0x00, /* 62 > */
    0x02,0x01,0x51,0x09,0x06, /* 63 ? */
    0x32,0x49,0x79,0x41,0x3E, /* 64 @ */
    0x7E,0x11,0x11,0x11,0x7E, /* 65 A */
    0x7F,0x49,0x49,0x49,0x36, /* 66 B */
    0x3E,0x41,0x41,0x41,0x22, /* 67 C */
    0x7F,0x41,0x41,0x22,0x1C, /* 68 D */
    0x7F,0x49,0x49,0x49,0x41, /* 69 E */
    0x7F,0x09,0x09,0x01,0x01, /* 70 F */
    0x3E,0x41,0x41,0x51,0x32, /* 71 G */
    0x7F,0x08,0x08,0x08,0x7F, /* 72 H */
    0x00,0x41,0x7F,0x41,0x00, /* 73 I */
    0x20,0x40,0x41,0x3F,0x01, /* 74 J */
    0x7F,0x08,0x14,0x22,0x41, /* 75 K */
    0x7F,0x40,0x40,0x40,0x40, /* 76 L */
    0x7F,0x02,0x04,0x02,0x7F, /* 77 M */
    0x7F,0x04,0x08,0x10,0x7F, /* 78 N */
    0x3E,0x41,0x41,0x41,0x3E, /* 79 O */
    0x7F,0x09,0x09,0x09,0x06, /* 80 P */
    0x3E,0x41,0x51,0x21,0x5E, /* 81 Q */
    0x7F,0x09,0x19,0x29,0x46, /* 82 R */
    0x46,0x49,0x49,0x49,0x31, /* 83 S */
    0x01,0x01,0x7F,0x01,0x01, /* 84 T */
    0x3F,0x40,0x40,0x40,0x3F, /* 85 U */
    0x1F,0x20,0x40,0x20,0x1F, /* 86 V */
    0x7F,0x20,0x18,0x20,0x7F, /* 87 W */
    0x63,0x14,0x08,0x14,0x63, /* 88 X */
    0x03,0x04,0x78,0x04,0x03, /* 89 Y */
    0x61,0x51,0x49,0x45,0x43, /* 90 Z */
    0x00,0x00,0x7F,0x41,0x41, /* 91 [ */
    0x02,0x04,0x08,0x10,0x20, /* 92 \ */
    0x41,0x41,0x7F,0x00,0x00, /* 93 ] */
    0x04,0x02,0x01,0x02,0x04, /* 94 ^ */
    0x40,0x40,0x40,0x40,0x40, /* 95 _ */
    0x00,0x01,0x02,0x04,0x00, /* 96 ` */
    0x20,0x54,0x54,0x54,0x78, /* 97 a */
    0x7F,0x48,0x44,0x44,0x38, /* 98 b */
    0x38,0x44,0x44,0x44,0x20, /* 99 c */
    0x38,0x44,0x44,0x48,0x7F, /* 100 d */
    0x38,0x54,0x54,0x54,0x18, /* 101 e */
    0x08,0x7E,0x09,0x01,0x02, /* 102 f */
    0x08,0x14,0x54,0x54,0x3C, /* 103 g */
    0x7F,0x08,0x04,0x04,0x78, /* 104 h */
    0x00,0x44,0x7D,0x40,0x00, /* 105 i */
    0x20,0x40,0x44,0x3D,0x00, /* 106 j */
    0x00,0x7F,0x10,0x28,0x44, /* 107 k */
    0x00,0x41,0x7F,0x40,0x00, /* 108 l */
    0x7C,0x04,0x18,0x04,0x78, /* 109 m */
    0x7C,0x08,0x04,0x04,0x78, /* 110 n */
    0x38,0x44,0x44,0x44,0x38, /* 111 o */
    0x7C,0x14,0x14,0x14,0x08, /* 112 p */
    0x08,0x14,0x14,0x18,0x7C, /* 113 q */
    0x7C,0x08,0x04,0x04,0x08, /* 114 r */
    0x48,0x54,0x54,0x54,0x20, /* 115 s */
    0x04,0x3F,0x44,0x40,0x20, /* 116 t */
    0x3C,0x40,0x40,0x20,0x7C, /* 117 u */
    0x1C,0x20,0x40,0x20,0x1C, /* 118 v */
    0x3C,0x40,0x30,0x40,0x3C, /* 119 w */
    0x44,0x28,0x10,0x28,0x44, /* 120 x */
    0x0C,0x50,0x50,0x50,0x3C, /* 121 y */
    0x44,0x64,0x54,0x4C,0x44, /* 122 z */
    0x00,0x08,0x36,0x41,0x00, /* 123 { */
    0x00,0x00,0x7F,0x00,0x00, /* 124 | */
    0x00,0x41,0x36,0x08,0x00, /* 125 } */
    0x08,0x08,0x2A,0x1C,0x08, /* 126 ~ */
    0x08,0x1C,0x2A,0x08,0x08, /* 127 DEL */
};

/* Menu colors (RGB565) */
#define COLOR_BLACK   0x0000
#define COLOR_WHITE   0xFFFF
#define COLOR_GRAY    0x7BEF
#define COLOR_DKGRAY  0x4208
#define COLOR_BLUE    0x001F
#define COLOR_GREEN   0x07E0
#define COLOR_RED     0xF800
#define COLOR_YELLOW  0xFFE0
#define COLOR_CYAN    0x07FF  /* v028: For section headers */

/*===========================================================================*/
/* CONFIG FILE I/O                                                            */
/*===========================================================================*/

/* Config file magic and version */
#define CONFIG_MAGIC 0x4D414342  /* "MACB" */
#define CONFIG_VERSION 8  /* v038: added rmb_mode */

/* Global config structure */
typedef struct {
    uint32_t magic;
    uint32_t version;
    int32_t always_start_menu;
} GlobalConfig;

/* Per-game config structure - v035: added zoom_mode */
typedef struct {
    uint32_t magic;
    uint32_t version;
    int32_t resolution;
    int32_t scaling;
    int32_t frameskip;
    int32_t show_fps;
    int32_t cpu_meter;
    int32_t mouse_speed;
    int32_t cpu_type;
    int32_t ram_size;
    int32_t start_menu_game;
    int32_t input_mode;
    int32_t gfx_boost;
    int32_t spu_enabled;   /* v020: SPU audio on/off */
    int32_t timing;        /* v021: 0=NTSC 60Hz, 1=PAL 50Hz */
    /* v025: Key mappings for P1 and P2 (10 buttons each: A,B,X,Y,L,R,UP,DOWN,LEFT,RIGHT) */
    int32_t p1_keymap[10];
    int32_t p2_keymap[10];
    /* v028: P2 input mode (0=keyboard, mouse only on P1) */
    int32_t input_mode_p2;
    /* v030: Model ID (0=Auto, 1=Mac IIci, 2=Quadra 900, 3=Quadra 650) */
    int32_t modelid;
    /* v035: Zoom mode (0=off, 1=4px, 2=8px, 3=16px, 4=32px) */
    int32_t zoom_mode;
    /* v036: Cycle correction (0=off, 1=adaptive, 2=smooth) */
    int32_t cycle_correction;
    /* v038: RMB emulation mode (0=Cmd+LMB, 1=Opt+LMB) */
    int32_t rmb_mode;
} GameConfig;

/* Extract game name from path (without extension) */
static void ExtractGameName(const char *path) {
    current_game_name[0] = '\0';
    if (!path || !path[0]) return;

    /* Find last slash */
    const char *name = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\') name = p + 1;
    }

    /* Copy without extension */
    int i = 0;
    while (name[i] && name[i] != '.' && i < 250) {
        current_game_name[i] = name[i];
        i++;
    }
    current_game_name[i] = '\0';
}

/* Build game config path - global path is constant GLOBAL_CONFIG_PATH */
static void BuildGameConfigPath(void) {
    if (current_game_name[0]) {
        snprintf(game_config_path, sizeof(game_config_path),
                 CONFIG_DIR "/%s.cfg", current_game_name);
    } else {
        game_config_path[0] = '\0';
    }
}

/* Draw filled box */
static void DrawFBox(uint16_t *fb, int x, int y, int w, int h, uint16_t color) {
    for (int j = y; j < y + h && j < SCREEN_HEIGHT; j++) {
        if (j < 0) continue;
        for (int i = x; i < x + w && i < SCREEN_WIDTH; i++) {
            if (i < 0) continue;
            fb[j * SCREEN_WIDTH + i] = color;
        }
    }
}

/* Draw box outline */
static void DrawBox(uint16_t *fb, int x, int y, int w, int h, uint16_t color) {
    for (int i = x; i < x + w && i < SCREEN_WIDTH; i++) {
        if (i < 0) continue;
        if (y >= 0 && y < SCREEN_HEIGHT) fb[y * SCREEN_WIDTH + i] = color;
        if (y+h-1 >= 0 && y+h-1 < SCREEN_HEIGHT) fb[(y+h-1) * SCREEN_WIDTH + i] = color;
    }
    for (int j = y; j < y + h && j < SCREEN_HEIGHT; j++) {
        if (j < 0) continue;
        if (x >= 0 && x < SCREEN_WIDTH) fb[j * SCREEN_WIDTH + x] = color;
        if (x+w-1 >= 0 && x+w-1 < SCREEN_WIDTH) fb[j * SCREEN_WIDTH + x+w-1] = color;
    }
}

/* Draw character at position */
static void DrawChar(uint16_t *fb, int x, int y, char c, uint16_t color) {
    if (c < 32 || c > 127) c = '?';
    const unsigned char *glyph = &font5x7[(c - 32) * 5];
    for (int col = 0; col < 5; col++) {
        unsigned char line = glyph[col];
        for (int row = 0; row < 7; row++) {
            if (line & (1 << row)) {
                int px = x + col;
                int py = y + row;
                if (px >= 0 && px < SCREEN_WIDTH && py >= 0 && py < SCREEN_HEIGHT) {
                    fb[py * SCREEN_WIDTH + px] = color;
                }
            }
        }
    }
}

/* Draw string at position */
static void DrawText(uint16_t *fb, int x, int y, const char *text, uint16_t color) {
    while (*text) {
        DrawChar(fb, x, y, *text, color);
        x += 6; /* 5 pixels + 1 spacing */
        text++;
    }
}

/* Draw number at position */
static void DrawNumber(uint16_t *fb, int x, int y, int num, uint16_t color) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", num);
    DrawText(fb, x, y, buf, color);
}

/* Menu state */
static int menu_active = 1;  /* Start with menu open */
static int menu_sel = 0;     /* v021: Start on first option (no title row) */

/* Menu options - Global (saved to basilisk.cfg) */
static int opt_always_start_menu = 1;  /* 1=always show menu on start */

/* Menu options - Per-game (saved to <game>.cfg) */
static int opt_resolution = 1;     /* 0=512x384, 1=640x480 */
static int opt_scaling = 1;        /* 0=nearest, 1=LUT */
static int opt_zoom_mode = 0;      /* v035: 0=off, 1=4px, 2=8px, 3=16px, 4=32px */
static int opt_frameskip = 0;      /* 0-5 */
static int opt_show_fps = 1;       /* 0=off, 1=on */
static int opt_cpu_meter = 0;      /* 0=off, 1=on */
static int opt_mouse_speed = 3;    /* index into speed table */
static int opt_cpu_type = 0;       /* 0=68020, 1=68030, 2=68040 */
static int opt_ram_size = 1;       /* 0=4MB, 1=8MB, 2=16MB, 3=32MB (v025) */
static int opt_start_menu_game = 0; /* 0=no menu on start, 1=show menu */
static int opt_input_mode = 0;     /* 0=mouse, 1=keyboard */
static int opt_input_mode_p2 = 1;  /* v028: P2 mode: 0=keyboard only (mouse exclusive to P1) */
static int opt_rmb_mode = 0;       /* v038: RMB emulation: 0=Cmd+LMB (W2), 1=Opt+LMB (S2) */
static int opt_gfx_boost = 9;      /* v025: Default to Boost 10 for 68020 (index 9 = 50000 cycles) */
static int opt_cycle_correction = 0; /* v036: 0=off, 1=adaptive, 2=smooth */
static int opt_spu_enabled = 1;    /* v026: SPU audio ON by default - freeze fixed! */
static int opt_timing = 1;         /* v021: 0=NTSC 60Hz, 1=PAL 50Hz (default PAL for EU games) */
static int opt_modelid = 0;        /* v030: 0=Auto, 1=Mac IIci (5), 2=Quadra 900 (14), 3=Quadra 650 (17) */

/* Mouse speed table: index -> multiplier (base is x4, so idx 0 = x1 real) */
static const int mouse_speed_table[] = {1,2,3,4,6,8,10,12,16,20,24,28,32};
#define MOUSE_SPEED_COUNT 13

/* GFX Boost table: v021 - cycles per frame for each boost level
 * Boost 1 = 100% (normal), Boost 14 = 2% (extreme - may cause issues)
 * Lower cycles = slower CPU = more time for rendering = smoother graphics
 * Levels 11-14 are EXTREME (red in menu) - use with caution! */
static const int gfx_boost_cycles[] = {
    500000,  /* 1 = 100% (normal) */
    400000,  /* 2 = 80% */
    350000,  /* 3 = 70% */
    300000,  /* 4 = 60% */
    250000,  /* 5 = 50% */
    200000,  /* 6 = 40% */
    150000,  /* 7 = 30% */
    100000,  /* 8 = 20% */
    75000,   /* 9 = 15% */
    50000,   /* 10 = 10% */
    40000,   /* 11 = 8% (EXTREME) */
    30000,   /* 12 = 6% (EXTREME) */
    20000,   /* 13 = 4% (EXTREME) */
    10000    /* 14 = 2% (EXTREME) */
};
#define GFX_BOOST_COUNT 14
#define GFX_BOOST_EXTREME_START 10  /* Index where extreme levels start (11+) */

/* FPS tracking - using real time like QPSX */
#include <sys/time.h>
static int fps_frame_count = 0;
static int fps_current = 0;
static unsigned long fps_last_time = 0;
static int fps_history[10];
static int fps_history_idx = 0;
static int fps_history_count = 0;
static int fps_avg = 0;

static unsigned long get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000) + (tv.tv_usec / 1000);
}

/* v035: Zoom mode state
 * When zoom is enabled, L toggles zoom in/out, R+DPAD pans the view
 * zoom_active: 0=normal view (scaled), 1=zoomed 1:1 view
 * zoom_offset_x/y: pan offset in source pixels */
/* v035: Exported for video_sf2000.cpp to access */
int zoom_active = 0;
int zoom_offset_x = 0;
int zoom_offset_y = 0;

/* v035: Zoom step sizes: 0=off, 1=4px, 2=8px, 3=16px, 4=32px */
static const int zoom_step_table[] = {0, 4, 8, 16, 32};

/* Menu items: type 0=option, 1=separator, 2=action */
typedef struct {
    const char *name;
    int type;
    int *value;
    int min_val;
    int max_val;
} MenuItem;

/* Menu scroll state */
static int menu_scroll = 0;
#define MENU_VISIBLE_ITEMS 12  /* v023: Max scrollable items visible (taller menu) */

/* v037: Menu items - reorganized with section headers
 * Type 0=option, 1=separator, 2=action, 3=keymap (opens OSK) */
static MenuItem menu_items[] = {
    /* === VIDEO === */
    {"---VIDEO---", 1, NULL, 0, 0},                /* 0: section header */
    {"[R] Resolution", 0, &opt_resolution, 0, 1},  /* 1 */
    {"[R] Scaling", 0, &opt_scaling, 0, 2},        /* 2: v037 0=nearest,1=smooth,2=sharp */
    {"L/R Zoom", 0, &opt_zoom_mode, 0, 4},         /* 3: v035 zoom 0=off,1=4px,2=8px,3=16px,4=32px */
    {"Frameskip", 0, &opt_frameskip, 0, 5},        /* 4 */
    {"Show FPS", 0, &opt_show_fps, 0, 1},          /* 5 */
    {"CPU Meter", 0, &opt_cpu_meter, 0, 1},        /* 6 */
    /* === CPU === */
    {"---CPU---", 1, NULL, 0, 0},                  /* 7: section header */
    {"[R] CPU Type", 0, &opt_cpu_type, 0, 2},      /* 8 */
    {"[R] Model ID", 0, &opt_modelid, 0, 3},       /* 9: v030 Model ID */
    {"[R] RAM Size", 0, &opt_ram_size, 0, 3},      /* 10: v025 added 32MB */
    {"[R] Timing", 0, &opt_timing, 0, 1},          /* 11: PAL/NTSC timing */
    {"GFX Boost", 0, &opt_gfx_boost, 0, 13},       /* 12: GFX boost 1-14 */
    {"Cycle Correct", 0, &opt_cycle_correction, 0, 2}, /* 13: v036 0=off,1=adaptive,2=smooth */
    /* === AUDIO === */
    {"---AUDIO---", 1, NULL, 0, 0},                /* 14: section header */
    {"SPU Audio", 0, &opt_spu_enabled, 0, 1},      /* 15: SPU on/off */
    /* === INPUT === */
    {"---INPUT---", 1, NULL, 0, 0},                /* 16: section header */
    {"P1 Input Mode", 0, &opt_input_mode, 0, 1},   /* 17: P1 mouse/keyboard */
    {"P2 Input Mode", 0, &opt_input_mode_p2, 0, 1},/* 18: P2 keyboard only */
    {"Mouse Speed", 0, &opt_mouse_speed, 0, 12},   /* 19 */
    {"RMB Mode", 0, &opt_rmb_mode, 0, 1},          /* 20: v038 0=Cmd+LMB, 1=Opt+LMB */
    {"P1 Keys...", 3, NULL, 0, 0},                 /* 21: P1 keymap submenu */
    {"P2 Keys...", 3, NULL, 1, 0},                 /* 22: P2 keymap submenu */
    /* === CONFIG === */
    {"---CONFIG---", 1, NULL, 0, 0},               /* 23: section header */
    {"Always Start Menu", 0, &opt_always_start_menu, 0, 1},  /* 24: global */
    {"Start Menu (Game)", 0, &opt_start_menu_game, 0, 1},    /* 25: per-game */
    {"Save Settings", 2, NULL, 0, 0},              /* 26: action */
};
#define MENU_ITEM_COUNT 27

/* v021: Key mapping submenu state */
static int keymap_menu_active = 0;
static int keymap_menu_player = 0;  /* 0=P1, 1=P2 */
static int keymap_menu_sel = 0;
static int keymap_menu_cooldown = 0; /* v028: Cooldown to prevent double-press */

/* v025: Key mapping configuration - forward declaration for config save/load
 * 10 buttons: A, B, X, Y, L, R, UP, DOWN, LEFT, RIGHT */
#define KEYMAP_BUTTON_COUNT 10
static int p1_keymap[KEYMAP_BUTTON_COUNT];
static int p2_keymap[KEYMAP_BUTTON_COUNT];

/*===========================================================================*/
/* CONFIG SAVE/LOAD FUNCTIONS - fopen only, like QPSX                         */
/*===========================================================================*/

/* Save global config */
static void SaveGlobalConfig(void) {
    GlobalConfig cfg;
    cfg.magic = CONFIG_MAGIC;
    cfg.version = CONFIG_VERSION;
    cfg.always_start_menu = opt_always_start_menu;

    FILE *f = fopen(GLOBAL_CONFIG_PATH, "wb");
    if (f) {
        fwrite(&cfg, sizeof(cfg), 1, f);
        fclose(f);
        XLOG("Saved global config: %s", GLOBAL_CONFIG_PATH);
    } else {
        XLOG("Failed to save global config: %s", GLOBAL_CONFIG_PATH);
    }
}

/* Load global config */
static void LoadGlobalConfig(void) {
    GlobalConfig cfg;

    FILE *f = fopen(GLOBAL_CONFIG_PATH, "rb");
    if (f) {
        if (fread(&cfg, sizeof(cfg), 1, f) == 1) {
            if (cfg.magic == CONFIG_MAGIC && cfg.version == CONFIG_VERSION) {
                opt_always_start_menu = cfg.always_start_menu;
                XLOG("Loaded global config: always_start_menu=%d", opt_always_start_menu);
            }
        }
        fclose(f);
    }
}

/* Save per-game config */
static void SaveGameConfig(void) {
    if (!game_config_path[0]) return;

    GameConfig cfg;
    cfg.magic = CONFIG_MAGIC;
    cfg.version = CONFIG_VERSION;
    cfg.resolution = opt_resolution;
    cfg.scaling = opt_scaling;
    cfg.frameskip = opt_frameskip;
    cfg.show_fps = opt_show_fps;
    cfg.cpu_meter = opt_cpu_meter;
    cfg.mouse_speed = opt_mouse_speed;
    cfg.cpu_type = opt_cpu_type;
    cfg.ram_size = opt_ram_size;
    cfg.start_menu_game = opt_start_menu_game;
    cfg.input_mode = opt_input_mode;
    cfg.gfx_boost = opt_gfx_boost;
    cfg.spu_enabled = opt_spu_enabled;  /* v020 */
    cfg.timing = opt_timing;  /* v021: PAL/NTSC */
    /* v021: key mappings */
    for (int i = 0; i < KEYMAP_BUTTON_COUNT; i++) {
        cfg.p1_keymap[i] = p1_keymap[i];
        cfg.p2_keymap[i] = p2_keymap[i];
    }
    cfg.input_mode_p2 = opt_input_mode_p2;  /* v028: P2 input mode */
    cfg.modelid = opt_modelid;  /* v030: Model ID */
    cfg.zoom_mode = opt_zoom_mode;  /* v035: Zoom mode */
    cfg.cycle_correction = opt_cycle_correction;  /* v036: Cycle correction */
    cfg.rmb_mode = opt_rmb_mode;  /* v038: RMB emulation mode */

    FILE *f = fopen(game_config_path, "wb");
    if (f) {
        fwrite(&cfg, sizeof(cfg), 1, f);
        fclose(f);
        XLOG("Saved game config: %s", game_config_path);
    } else {
        XLOG("Failed to save game config: %s", game_config_path);
    }
}

/* Load per-game config - returns 1 if loaded, 0 if not found
 * v028: Backwards compatible - accepts v3 and v4 configs */
static int LoadGameConfig(void) {
    if (!game_config_path[0]) return 0;

    GameConfig cfg;
    memset(&cfg, 0, sizeof(cfg));  /* Zero out for safety */

    FILE *f = fopen(game_config_path, "rb");
    if (f) {
        size_t bytes_read = fread(&cfg, 1, sizeof(cfg), f);
        fclose(f);

        /* v036: Accept config versions 3-7 for backwards compatibility */
        if (cfg.magic == CONFIG_MAGIC && (cfg.version >= 3 && cfg.version <= 7)) {
            opt_resolution = cfg.resolution;
            opt_scaling = cfg.scaling;
            opt_frameskip = cfg.frameskip;
            opt_show_fps = cfg.show_fps;
            opt_cpu_meter = cfg.cpu_meter;
            opt_mouse_speed = cfg.mouse_speed;
            opt_cpu_type = cfg.cpu_type;
            opt_ram_size = cfg.ram_size;
            opt_start_menu_game = cfg.start_menu_game;
            opt_input_mode = cfg.input_mode;
            opt_gfx_boost = cfg.gfx_boost;
            opt_spu_enabled = cfg.spu_enabled;  /* v020 */
            opt_timing = cfg.timing;  /* v021: PAL/NTSC */
            /* v021: key mappings */
            for (int i = 0; i < KEYMAP_BUTTON_COUNT; i++) {
                p1_keymap[i] = cfg.p1_keymap[i];
                p2_keymap[i] = cfg.p2_keymap[i];
            }
            /* v028: P2 input mode - default to keyboard if old config */
            if (cfg.version >= 4) {
                opt_input_mode_p2 = cfg.input_mode_p2;
            } else {
                opt_input_mode_p2 = 1;  /* Default: keyboard */
            }
            /* v030: Model ID - default to Auto if old config */
            if (cfg.version >= 5) {
                opt_modelid = cfg.modelid;
            } else {
                opt_modelid = 0;  /* Default: Auto */
            }
            /* v035: Zoom mode - default to off if old config */
            if (cfg.version >= 6) {
                opt_zoom_mode = cfg.zoom_mode;
            } else {
                opt_zoom_mode = 0;  /* Default: off */
            }
            /* v036: Cycle correction - default to off if old config */
            if (cfg.version >= 7) {
                opt_cycle_correction = cfg.cycle_correction;
            } else {
                opt_cycle_correction = 0;  /* Default: off */
            }
            /* v038: RMB mode - default to Cmd+LMB if old config */
            if (cfg.version >= 8) {
                opt_rmb_mode = cfg.rmb_mode;
            } else {
                opt_rmb_mode = 0;  /* Default: Cmd+LMB */
            }
            XLOG("Loaded game config v%d: %s", cfg.version, game_config_path);
            return 1;
        }
    }
    return 0;
}

/* Export settings for other modules */
int sf2000_opt_resolution = 1;
int sf2000_opt_scaling = 1;
int sf2000_opt_cpu_type = 0;
int sf2000_opt_ram_size = 1;  /* 0=4MB, 1=8MB, 2=16MB, 3=32MB */
int sf2000_opt_gfx_boost = 0;  /* v019: 0=boost1 (100%), ..., 9=boost10 (10%) */
int sf2000_opt_timing = 1;     /* v021: 0=NTSC 60Hz, 1=PAL 50Hz */
int sf2000_opt_modelid = 0;    /* v030: 0=Auto, 1=Mac IIci (5), 2=Quadra 900 (14), 3=Quadra 650 (17) */
int sf2000_opt_cycle_correction = 0;  /* v036: 0=off, 1=adaptive, 2=smooth */

/* Export GFX boost cycles for main_sf2000.cpp */
extern "C" int sf2000_get_cycles_per_frame(void) {
    return gfx_boost_cycles[opt_gfx_boost];
}

/* v036: Export cycle correction mode for main_sf2000.cpp */
extern "C" int sf2000_get_cycle_correction(void) {
    return opt_cycle_correction;
}

/* Get value string for menu item - v037: indices updated for reorganized menu */
static const char* GetValueString(int idx) {
    static char buf[32];
    MenuItem *item = &menu_items[idx];
    if (item->type != 0 || !item->value) return "";

    int val = *item->value;
    switch(idx) {
        case 1: return val ? "640x480" : "512x384";   /* Resolution */
        case 2: /* v037: Scaling - Nearest/Smooth/Sharp */
            return val==0 ? "Nearest" : val==1 ? "Smooth" : "Sharp";
        case 3: /* v035: L/R Zoom */
            return val==0 ? "Off" : val==1 ? "4px" : val==2 ? "8px" : val==3 ? "16px" : "32px";
        case 5: case 6: case 15: case 24: case 25: return val ? "ON" : "OFF";  /* Show FPS, CPU Meter, SPU, menu opts */
        case 8: return val==0 ? "68020" : val==1 ? "68030" : "68040";   /* CPU Type */
        case 9: /* Model ID */
            return val==0 ? "Auto" : val==1 ? "Mac IIci" : val==2 ? "Quadra 900" : "Quadra 650";
        case 10: return val==0 ? "4 MB" : val==1 ? "8 MB" : val==2 ? "16 MB" : "32 MB";  /* RAM Size */
        case 11: return val ? "PAL 50Hz" : "NTSC 60Hz";  /* Timing */
        case 12: /* GFX Boost 1-14 */
            snprintf(buf, sizeof(buf), "%d", val + 1);
            return buf;
        case 13: /* Cycle Correction */
            return val==0 ? "Off" : val==1 ? "Adaptive" : "Smooth";
        case 17: case 18: return val ? "Keyboard" : "Mouse";  /* P1/P2 Input Mode */
        case 19: snprintf(buf, sizeof(buf), "x%d", mouse_speed_table[val]); return buf;  /* Mouse Speed */
        case 20: return val ? "Opt+LMB" : "Cmd+LMB";  /* v038: RMB Mode */
        default: snprintf(buf, sizeof(buf), "%d", val); return buf;
    }
}

/* v023: Draw menu - fills screen vertically, 3 non-scrolling header lines in YELLOW
 * Layout: Screen 320x240, Menu: x=10,y=5,w=300,h=230
 * Header: 3 lines @ y=10,21,32 + separator @ y=40, Scrollable: y=45, Footer: y=220 */
static void DrawMenu(uint16_t *fb) {
    /* v023: Full-height menu filling the screen */
    int menu_x = 10;
    int menu_y = 5;
    int menu_w = 300;
    int menu_h = 230;

    /* Header layout: 3 non-scrolling lines + separator */
    int header_line1_y = menu_y + 5;   /* Title: y=10 */
    int header_line2_y = menu_y + 16;  /* Author: y=21 */
    int header_line3_y = menu_y + 27;  /* Telegram: y=32 */
    int header_sep_y = menu_y + 38;    /* Separator: y=43 */
    int scrollable_y = menu_y + 43;    /* Items start: y=48 */

    /* Footer layout */
    int footer_y = menu_y + menu_h - 13;  /* Legend: y=222 */

    /* Update scroll to keep selection visible */
    if (menu_sel < menu_scroll) {
        menu_scroll = menu_sel;
    }
    if (menu_sel >= menu_scroll + MENU_VISIBLE_ITEMS) {
        menu_scroll = menu_sel - MENU_VISIBLE_ITEMS + 1;
    }

    /* Background */
    DrawFBox(fb, menu_x, menu_y, menu_w, menu_h, COLOR_DKGRAY);
    DrawBox(fb, menu_x, menu_y, menu_w, menu_h, COLOR_WHITE);
    DrawBox(fb, menu_x+1, menu_y+1, menu_w-2, menu_h-2, COLOR_GRAY);

    /* v028: Non-scrolling header - 3 lines in YELLOW for visibility */
    static char header_title[32];
    snprintf(header_title, sizeof(header_title), "BASILISK-SF2K %s", BASILISK_VERSION);
    DrawText(fb, menu_x + 10, header_line1_y, header_title, COLOR_YELLOW);
    DrawText(fb, menu_x + 10, header_line2_y, "by Grzegorz Korycki", COLOR_YELLOW);
    DrawText(fb, menu_x + 10, header_line3_y, "@the_q_dev on telegram", COLOR_YELLOW);

    /* Draw separator line under header */
    for (int x = menu_x + 5; x < menu_x + menu_w - 5; x++) {
        fb[header_sep_y * SCREEN_WIDTH + x] = COLOR_GRAY;
    }

    /* Draw scroll indicators */
    if (menu_scroll > 0) {
        DrawText(fb, menu_x + menu_w - 20, scrollable_y + 2, "^", COLOR_GREEN);
    }
    if (menu_scroll + MENU_VISIBLE_ITEMS < MENU_ITEM_COUNT) {
        DrawText(fb, menu_x + menu_w - 20, footer_y - 12, "v", COLOR_GREEN);
    }

    /* Draw visible items only (scrollable area) */
    int y = scrollable_y + 5;
    int end_item = menu_scroll + MENU_VISIBLE_ITEMS;
    if (end_item > MENU_ITEM_COUNT) end_item = MENU_ITEM_COUNT;

    for (int i = menu_scroll; i < end_item; i++) {
        MenuItem *item = &menu_items[i];
        uint16_t color = COLOR_WHITE;

        if (item->type == 1) {
            /* Separator */
            DrawText(fb, menu_x + 10, y, item->name, COLOR_GRAY);
        } else {
            /* Highlight selected */
            if (i == menu_sel) {
                DrawFBox(fb, menu_x + 5, y - 1, menu_w - 10, 10, COLOR_BLUE);
                color = COLOR_YELLOW;
            }

            /* Item name */
            DrawText(fb, menu_x + 10, y, item->name, color);

            /* Value display based on type */
            if (item->type == 0) {
                /* Option - show current value */
                const char *val = GetValueString(i);
                int val_x = menu_x + menu_w - 10 - (int)strlen(val) * 6;
                uint16_t val_color = color;
                /* GFX Boost is index 12, extreme values are 10-13 (levels 11-14) */
                if (i == 12 && item->value && *item->value >= GFX_BOOST_EXTREME_START) {
                    val_color = COLOR_RED;
                }
                DrawText(fb, val_x, y, val, val_color);
            } else if (item->type == 3) {
                /* Keymap submenu - show "A:Open" hint */
                DrawText(fb, menu_x + menu_w - 52, y, "[A:Open]", COLOR_GRAY);
            }
        }
        y += 14;
    }

    /* v023: Footer with legend - A/B for change */
    DrawText(fb, menu_x + 10, footer_y, "A/B:Change  START:Close", COLOR_GRAY);
}

/* v023: Handle menu input - A/B to change values (not left/right to avoid accidents)
 * Auto-adjusts GFX Boost when CPU type changes:
 *   68020 -> Boost 10 (50000 instr/frame = real Mac II speed)
 *   68030 -> Boost 8  (100000 instr/frame = real Mac IIci speed)
 *   68040 -> Boost 2  (400000 instr/frame = Quadra-like speed)
 */
static int HandleMenuInput(void) {
    static int prev_up = 0, prev_down = 0;
    static int prev_start = 0, prev_x = 0;
    static int prev_a = 0, prev_b = 0;
    static int prev_cpu_type = -1;  /* Track CPU type changes */

    int cur_up = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP);
    int cur_down = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN);
    int cur_start = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START);
    int cur_x = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X);
    int cur_a = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A);
    int cur_b = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B);

    /* Initialize prev_cpu_type on first call */
    if (prev_cpu_type < 0) prev_cpu_type = opt_cpu_type;

    /* UP - move selection up, skip separators */
    if (cur_up && !prev_up) {
        do {
            menu_sel--;
            if (menu_sel < 0) menu_sel = MENU_ITEM_COUNT - 1;
        } while (menu_items[menu_sel].type == 1);
    }

    /* DOWN - move selection down, skip separators */
    if (cur_down && !prev_down) {
        do {
            menu_sel++;
            if (menu_sel >= MENU_ITEM_COUNT) menu_sel = 0;
        } while (menu_items[menu_sel].type == 1);
    }

    /* v023: A/B - change value (not left/right to avoid accidental changes) */
    MenuItem *item = &menu_items[menu_sel];
    if (item->type == 0 && item->value) {
        /* A = increment value */
        if (cur_a && !prev_a) {
            (*item->value)++;
            if (*item->value > item->max_val) *item->value = item->min_val;
        }
        /* B = decrement value */
        if (cur_b && !prev_b) {
            (*item->value)--;
            if (*item->value < item->min_val) *item->value = item->max_val;
        }
        /* v028: Mouse exclusivity - only one pad can have mouse mode */
        if (menu_sel == 17 && opt_input_mode == 0) {  /* P1 set to Mouse */
            opt_input_mode_p2 = 1;  /* Force P2 to Keyboard */
        }
        if (menu_sel == 18 && opt_input_mode_p2 == 0) {  /* P2 set to Mouse */
            opt_input_mode = 1;  /* Force P1 to Keyboard */
        }
    }

    /* A - activate keymap submenu (type 3) */
    if (cur_a && !prev_a && item->type == 3) {
        keymap_menu_active = 1;
        keymap_menu_player = item->min_val;  /* min_val stores player number (0 or 1) */
        keymap_menu_sel = 0;
        keymap_menu_cooldown = 10;  /* v028: Wait for A release to prevent double-press */
        XLOG("Opening P%d keymap menu", keymap_menu_player + 1);
        prev_a = cur_a;
        prev_b = cur_b;
        return 0;
    }

    /* v023: Auto-adjust GFX Boost when CPU type changes */
    if (opt_cpu_type != prev_cpu_type) {
        switch (opt_cpu_type) {
            case 0:  /* 68020 -> Boost 10 (index 9) = 50000 instr/frame = Mac II */
                opt_gfx_boost = 9;
                XLOG("CPU 68020: Auto-set GFX Boost to 10 (Mac II speed)");
                break;
            case 1:  /* 68030 -> Boost 8 (index 7) = 100000 instr/frame = Mac IIci */
                opt_gfx_boost = 7;
                XLOG("CPU 68030: Auto-set GFX Boost to 8 (Mac IIci speed)");
                break;
            case 2:  /* 68040 -> Boost 2 (index 1) = 400000 instr/frame = Quadra */
                opt_gfx_boost = 1;
                XLOG("CPU 68040: Auto-set GFX Boost to 2 (Quadra speed)");
                break;
        }
        prev_cpu_type = opt_cpu_type;
    }

    /* START or X - close menu / activate action */
    if ((cur_start && !prev_start) || (cur_x && !prev_x)) {
        /* Copy [R] options to exports (applied on next restart) */
        sf2000_opt_resolution = opt_resolution;
        sf2000_opt_scaling = opt_scaling;
        sf2000_opt_cpu_type = opt_cpu_type;
        sf2000_opt_ram_size = opt_ram_size;
        sf2000_opt_gfx_boost = opt_gfx_boost;
        sf2000_opt_timing = opt_timing;
        sf2000_opt_modelid = opt_modelid;  /* v030: Model ID */
        sf2000_opt_cycle_correction = opt_cycle_correction;  /* v036: Cycle correction */

        /* Sync SPU enabled to audio module */
        sf2000_audio_set_enabled(opt_spu_enabled != 0);

        /* Save configs */
        SaveGlobalConfig();
        SaveGameConfig();
        XLOG("Configs saved, GFX Boost: %d, SPU: %s", opt_gfx_boost + 1, opt_spu_enabled ? "ON" : "OFF");

        prev_start = cur_start;
        prev_x = cur_x;
        return 1; /* Close menu */
    }

    prev_up = cur_up;
    prev_down = cur_down;
    prev_start = cur_start;
    prev_x = cur_x;
    prev_a = cur_a;
    prev_b = cur_b;

    return 0;
}

/* Draw FPS display */
static void DrawFPS(uint16_t *fb) {
    if (!opt_show_fps) return;

    char buf[32];
    snprintf(buf, sizeof(buf), "FPS:%d AVG:%d", fps_current, fps_avg);

    /* Black background for visibility */
    int text_x = SCREEN_WIDTH - 96;
    int text_y = 2;
    int text_w = 94;
    int text_h = 10;
    DrawFBox(fb, text_x - 2, text_y - 1, text_w + 4, text_h + 2, COLOR_BLACK);
    DrawText(fb, text_x, text_y, buf, COLOR_GREEN);
}

/* v032: Mode change notification (2 sec = 120 frames @ 60fps) */
static int notification_timer = 0;
static char notification_text[32] = "";
#define NOTIFICATION_FRAMES 120

/* v032: Draw mode change notification at bottom of screen (like start menu style) */
static void DrawNotification(uint16_t *fb) {
    if (notification_timer <= 0 || notification_text[0] == '\0') return;

    /* Notification box at bottom center */
    int text_len = strlen(notification_text);
    int box_w = text_len * 6 + 20;  /* 6px per char + padding */
    int box_h = 16;
    int box_x = (SCREEN_WIDTH - box_w) / 2;
    int box_y = SCREEN_HEIGHT - box_h - 8;  /* 8px from bottom */

    /* Draw box with border (menu style) */
    DrawFBox(fb, box_x, box_y, box_w, box_h, COLOR_DKGRAY);
    DrawBox(fb, box_x, box_y, box_w, box_h, COLOR_WHITE);
    DrawBox(fb, box_x + 1, box_y + 1, box_w - 2, box_h - 2, COLOR_GRAY);

    /* Draw text centered */
    int text_x = box_x + (box_w - text_len * 6) / 2;
    int text_y = box_y + (box_h - 7) / 2;
    DrawText(fb, text_x, text_y, notification_text, COLOR_YELLOW);

    /* Decrement timer */
    notification_timer--;
}

/*===========================================================================*/
/* INPUT HANDLING - v009                                                      */
/*===========================================================================*/

/* Mac ADB keycodes for keyboard mode
 * CORRECTED v019: From Basilisk II video_amiga.cpp keycode2mac table
 * Arrow keys: 0x3B-0x3E range (NOT 0x7x which is near Power key 0x7F!)
 * Modifiers: Control=0x36, Option=0x3A, Command=0x37, Shift=0x38
 */
#define MAC_KEY_SPACE   0x31
#define MAC_KEY_RETURN  0x24
#define MAC_KEY_OPTION  0x3A  /* Left Option/Alt */
#define MAC_KEY_CONTROL 0x36  /* v019: was 0x3B (wrong!), correct is 0x36 */
#define MAC_KEY_COMMAND 0x37  /* Apple/Command key */
#define MAC_KEY_ESCAPE  0x35
#define MAC_KEY_TAB     0x30
#define MAC_KEY_SHIFT   0x38
#define MAC_KEY_CAPS    0x39  /* v028: Caps Lock */
#define MAC_KEY_DELETE  0x33  /* Backspace */
#define MAC_KEY_UP      0x3E  /* v019: was 0x7E (wrong!), correct is 0x3E */
#define MAC_KEY_DOWN    0x3D  /* v019: was 0x7D (wrong!), correct is 0x3D */
#define MAC_KEY_LEFT    0x3B  /* v019: was 0x7B (wrong!), correct is 0x3B */
#define MAC_KEY_RIGHT   0x3C  /* v019: was 0x7C (wrong!), correct is 0x3C */

/* v021: Full Mac ADB keycode table for OSK */
#define MAC_KEY_A       0x00
#define MAC_KEY_S       0x01
#define MAC_KEY_D       0x02
#define MAC_KEY_F       0x03
#define MAC_KEY_H       0x04
#define MAC_KEY_G       0x05
#define MAC_KEY_Z       0x06
#define MAC_KEY_X       0x07
#define MAC_KEY_C       0x08
#define MAC_KEY_V       0x09
#define MAC_KEY_B       0x0B
#define MAC_KEY_Q       0x0C
#define MAC_KEY_W       0x0D
#define MAC_KEY_E       0x0E
#define MAC_KEY_R       0x0F
#define MAC_KEY_Y       0x10
#define MAC_KEY_T       0x11
#define MAC_KEY_1       0x12
#define MAC_KEY_2       0x13
#define MAC_KEY_3       0x14
#define MAC_KEY_4       0x15
#define MAC_KEY_6       0x16
#define MAC_KEY_5       0x17
#define MAC_KEY_EQUALS  0x18
#define MAC_KEY_9       0x19
#define MAC_KEY_7       0x1A
#define MAC_KEY_MINUS   0x1B
#define MAC_KEY_8       0x1C
#define MAC_KEY_0       0x1D
#define MAC_KEY_RBRACKET 0x1E
#define MAC_KEY_O       0x1F
#define MAC_KEY_U       0x20
#define MAC_KEY_LBRACKET 0x21
#define MAC_KEY_I       0x22
#define MAC_KEY_P       0x23
#define MAC_KEY_L       0x25
#define MAC_KEY_J       0x26
#define MAC_KEY_QUOTE   0x27
#define MAC_KEY_K       0x28
#define MAC_KEY_SEMICOLON 0x29
#define MAC_KEY_BACKSLASH 0x2A
#define MAC_KEY_COMMA   0x2B
#define MAC_KEY_SLASH   0x2C
#define MAC_KEY_N       0x2D
#define MAC_KEY_M       0x2E
#define MAC_KEY_PERIOD  0x2F
#define MAC_KEY_GRAVE   0x32  /* backtick/tilde */

/* v029: Check if keycode is a letter (for Caps Lock logic) */
static inline int IsLetterKey(int keycode) {
    return keycode == MAC_KEY_A || keycode == MAC_KEY_B || keycode == MAC_KEY_C ||
           keycode == MAC_KEY_D || keycode == MAC_KEY_E || keycode == MAC_KEY_F ||
           keycode == MAC_KEY_G || keycode == MAC_KEY_H || keycode == MAC_KEY_I ||
           keycode == MAC_KEY_J || keycode == MAC_KEY_K || keycode == MAC_KEY_L ||
           keycode == MAC_KEY_M || keycode == MAC_KEY_N || keycode == MAC_KEY_O ||
           keycode == MAC_KEY_P || keycode == MAC_KEY_Q || keycode == MAC_KEY_R ||
           keycode == MAC_KEY_S || keycode == MAC_KEY_T || keycode == MAC_KEY_U ||
           keycode == MAC_KEY_V || keycode == MAC_KEY_W || keycode == MAC_KEY_X ||
           keycode == MAC_KEY_Y || keycode == MAC_KEY_Z;
}

/*===========================================================================*/
/* ON-SCREEN KEYBOARD (OSK) - v021                                            */
/*===========================================================================*/

/* OSK key definition - v029: Added shifted label for dynamic display */
typedef struct {
    const char *label;      /* Display label (normal/lowercase) */
    const char *shift_label; /* Label when shift active (uppercase/special) */
    int keycode;            /* Mac ADB keycode */
    int x, y;               /* Position on keyboard grid */
    int w;                  /* Width in units (1=normal, 2=double, etc) */
} OSKKey;

/* Mac keyboard layout - v029: 5 rows, compact, lowercase default
 * Removed header row, keys start at y=0 */
static const OSKKey osk_keys[] = {
    /* Row 0: Number row with special chars when shifted */
    {"Esc", "Esc", MAC_KEY_ESCAPE, 0, 0, 2},
    {"1",   "!",   MAC_KEY_1,      2, 0, 1},
    {"2",   "@",   MAC_KEY_2,      3, 0, 1},
    {"3",   "#",   MAC_KEY_3,      4, 0, 1},
    {"4",   "$",   MAC_KEY_4,      5, 0, 1},
    {"5",   "%",   MAC_KEY_5,      6, 0, 1},
    {"6",   "^",   MAC_KEY_6,      7, 0, 1},
    {"7",   "&",   MAC_KEY_7,      8, 0, 1},
    {"8",   "*",   MAC_KEY_8,      9, 0, 1},
    {"9",   "(",   MAC_KEY_9,     10, 0, 1},
    {"0",   ")",   MAC_KEY_0,     11, 0, 1},
    {"-",   "_",   MAC_KEY_MINUS, 12, 0, 1},
    {"=",   "+",   MAC_KEY_EQUALS,13, 0, 1},
    {"Del", "Del", MAC_KEY_DELETE,14, 0, 2},

    /* Row 1: QWERTY row - lowercase default */
    {"Tab", "Tab", MAC_KEY_TAB,    0, 1, 2},
    {"q",   "Q",   MAC_KEY_Q,      2, 1, 1},
    {"w",   "W",   MAC_KEY_W,      3, 1, 1},
    {"e",   "E",   MAC_KEY_E,      4, 1, 1},
    {"r",   "R",   MAC_KEY_R,      5, 1, 1},
    {"t",   "T",   MAC_KEY_T,      6, 1, 1},
    {"y",   "Y",   MAC_KEY_Y,      7, 1, 1},
    {"u",   "U",   MAC_KEY_U,      8, 1, 1},
    {"i",   "I",   MAC_KEY_I,      9, 1, 1},
    {"o",   "O",   MAC_KEY_O,     10, 1, 1},
    {"p",   "P",   MAC_KEY_P,     11, 1, 1},
    {"[",   "{",   MAC_KEY_LBRACKET,12, 1, 1},
    {"]",   "}",   MAC_KEY_RBRACKET,13, 1, 1},
    {"\\",  "|",   MAC_KEY_BACKSLASH,14, 1, 2},

    /* Row 2: ASDF row - lowercase default */
    {"Ctrl","Ctrl",MAC_KEY_CONTROL, 0, 2, 2},
    {"a",   "A",   MAC_KEY_A,      2, 2, 1},
    {"s",   "S",   MAC_KEY_S,      3, 2, 1},
    {"d",   "D",   MAC_KEY_D,      4, 2, 1},
    {"f",   "F",   MAC_KEY_F,      5, 2, 1},
    {"g",   "G",   MAC_KEY_G,      6, 2, 1},
    {"h",   "H",   MAC_KEY_H,      7, 2, 1},
    {"j",   "J",   MAC_KEY_J,      8, 2, 1},
    {"k",   "K",   MAC_KEY_K,      9, 2, 1},
    {"l",   "L",   MAC_KEY_L,     10, 2, 1},
    {";",   ":",   MAC_KEY_SEMICOLON,11, 2, 1},
    {"'",   "\"",  MAC_KEY_QUOTE, 12, 2, 1},
    {"Ret", "Ret", MAC_KEY_RETURN,13, 2, 3},

    /* Row 3: ZXCV row - lowercase default + arrow up on right */
    {"Shft","SHFT",MAC_KEY_SHIFT,  0, 3, 2},
    {"z",   "Z",   MAC_KEY_Z,      2, 3, 1},
    {"x",   "X",   MAC_KEY_X,      3, 3, 1},
    {"c",   "C",   MAC_KEY_C,      4, 3, 1},
    {"v",   "V",   MAC_KEY_V,      5, 3, 1},
    {"b",   "B",   MAC_KEY_B,      6, 3, 1},
    {"n",   "N",   MAC_KEY_N,      7, 3, 1},
    {"m",   "M",   MAC_KEY_M,      8, 3, 1},
    {",",   "<",   MAC_KEY_COMMA,  9, 3, 1},
    {".",   ">",   MAC_KEY_PERIOD,10, 3, 1},
    {"/",   "?",   MAC_KEY_SLASH, 11, 3, 1},
    {"`",   "~",   MAC_KEY_GRAVE, 12, 3, 1},  /* v029: Added grave/tilde */
    {"^",   "^",   MAC_KEY_UP,    14, 3, 1},  /* Arrow up */

    /* Row 4: Space row + arrows - compact */
    {"Cap", "CAP", MAC_KEY_CAPS,    0, 4, 2},
    {"Cmd", "Cmd", MAC_KEY_COMMAND, 2, 4, 2},
    {"Opt", "Opt", MAC_KEY_OPTION,  4, 4, 2},
    {"Spc", "Spc", MAC_KEY_SPACE,   6, 4, 4},
    {"Opt", "Opt", MAC_KEY_OPTION, 10, 4, 2},
    {"<",   "<",   MAC_KEY_LEFT,   13, 4, 1},  /* Arrow left */
    {"v",   "v",   MAC_KEY_DOWN,   14, 4, 1},  /* Arrow down */
    {">",   ">",   MAC_KEY_RIGHT,  15, 4, 1},  /* Arrow right */
};
#define OSK_KEY_COUNT (sizeof(osk_keys) / sizeof(osk_keys[0]))

/* OSK state */
static int osk_active = 0;          /* Is OSK visible? */
static int osk_select_idx = 30;     /* Currently selected key index (start at 'A') */
static int osk_mode = 0;            /* 0=typing mode, 1=mapping mode */
static int osk_mapping_button = -1; /* Which button is being mapped (-1=none) */
static int osk_mapping_player = 0;  /* Which player (0=P1, 1=P2) */
static int osk_cooldown = 0;        /* v025: Input cooldown frames after opening */
static int osk_shift_active = 0;    /* v029: Shift is currently active (toggle) */
static int osk_caps_on = 0;         /* v029: Caps Lock state (for highlighting) */
static int osk_shift_hold_frames = 0; /* v028: Frames Shift key has been selected */
#define OSK_SHIFT_HOLD_THRESHOLD 90  /* 1.5 sec @ 60fps */

/* Key mapping configuration - v025
 * 10 buttons: A, B, X, Y, L, R, UP, DOWN, LEFT, RIGHT
 * Note: p1_keymap and p2_keymap are declared earlier for config save/load */
static const char* keymap_button_names[] = {"A", "B", "X", "Y", "L", "R", "UP", "DOWN", "LEFT", "RIGHT"};

/* Initialize keymaps to default values */
static void InitDefaultKeymaps(void) {
    /* P1 defaults */
    p1_keymap[0] = MAC_KEY_SPACE;    /* A = Space */
    p1_keymap[1] = MAC_KEY_CONTROL;  /* B = Control */
    p1_keymap[2] = MAC_KEY_OPTION;   /* X = Option */
    p1_keymap[3] = MAC_KEY_RETURN;   /* Y = Return */
    p1_keymap[4] = MAC_KEY_ESCAPE;   /* L = Escape */
    p1_keymap[5] = MAC_KEY_TAB;      /* R = Tab */
    p1_keymap[6] = MAC_KEY_UP;       /* UP = Arrow Up */
    p1_keymap[7] = MAC_KEY_DOWN;     /* DOWN = Arrow Down */
    p1_keymap[8] = MAC_KEY_LEFT;     /* LEFT = Arrow Left */
    p1_keymap[9] = MAC_KEY_RIGHT;    /* RIGHT = Arrow Right */

    /* P2 defaults */
    p2_keymap[0] = MAC_KEY_Z;        /* A = Z */
    p2_keymap[1] = MAC_KEY_X;        /* B = X */
    p2_keymap[2] = MAC_KEY_C;        /* X = C */
    p2_keymap[3] = MAC_KEY_V;        /* Y = V */
    p2_keymap[4] = MAC_KEY_A;        /* L = A */
    p2_keymap[5] = MAC_KEY_S;        /* R = S */
    p2_keymap[6] = MAC_KEY_UP;       /* UP = Arrow Up */
    p2_keymap[7] = MAC_KEY_DOWN;     /* DOWN = Arrow Down */
    p2_keymap[8] = MAC_KEY_LEFT;     /* LEFT = Arrow Left */
    p2_keymap[9] = MAC_KEY_RIGHT;    /* RIGHT = Arrow Right */
}

/* Get key name from keycode */
static const char* GetKeyName(int keycode) {
    for (int i = 0; i < (int)OSK_KEY_COUNT; i++) {
        if (osk_keys[i].keycode == keycode) {
            return osk_keys[i].label;
        }
    }
    return "?";
}

/* v028: Get OSK index from keycode (for opening OSK on current key) */
static int GetOSKIndexFromKeycode(int keycode) {
    for (int i = 0; i < (int)OSK_KEY_COUNT; i++) {
        if (osk_keys[i].keycode == keycode) {
            return i;
        }
    }
    return 30;  /* Default to 'A' if not found */
}

/* Find key index at grid position (for navigation) */
static int FindKeyAtPos(int gx, int gy) {
    for (int i = 0; i < (int)OSK_KEY_COUNT; i++) {
        const OSKKey *k = &osk_keys[i];
        if (gy == k->y && gx >= k->x && gx < k->x + k->w) {
            return i;
        }
    }
    return -1;
}

/* Navigate OSK - find nearest key in direction */
static void OSKNavigate(int dx, int dy) {
    const OSKKey *cur = &osk_keys[osk_select_idx];
    int cur_cx = cur->x + cur->w / 2;  /* Center X of current key */
    int cur_cy = cur->y;

    int new_y = cur_cy + dy;
    int new_x = cur_cx + dx;

    /* Clamp to valid rows */
    if (new_y < 0) new_y = 0;
    if (new_y > 6) new_y = 6;

    /* Find key at new position (or nearest) */
    int best_idx = osk_select_idx;
    int best_dist = 9999;

    for (int i = 0; i < (int)OSK_KEY_COUNT; i++) {
        const OSKKey *k = &osk_keys[i];
        /* Check if this key is in the target row (or close for vertical movement) */
        if (dy != 0 && k->y == new_y) {
            /* Vertical movement - find closest key horizontally */
            int key_cx = k->x + k->w / 2;
            int dist = abs(key_cx - cur_cx);
            if (dist < best_dist) {
                best_dist = dist;
                best_idx = i;
            }
        } else if (dx != 0 && k->y == cur_cy) {
            /* Horizontal movement - find key in direction */
            int key_cx = k->x + k->w / 2;
            if ((dx > 0 && key_cx > cur_cx) || (dx < 0 && key_cx < cur_cx)) {
                int dist = abs(key_cx - cur_cx);
                if (dist < best_dist) {
                    best_dist = dist;
                    best_idx = i;
                }
            }
        }
    }

    /* v028: Left-right wrap-around if no key found in direction */
    if (dx != 0 && best_idx == osk_select_idx) {
        int wrap_best = -1;
        int wrap_pos = (dx > 0) ? 9999 : -9999;  /* Find leftmost or rightmost */
        for (int i = 0; i < (int)OSK_KEY_COUNT; i++) {
            const OSKKey *k = &osk_keys[i];
            if (k->y == cur_cy) {
                int key_cx = k->x + k->w / 2;
                if (dx > 0 && key_cx < wrap_pos) {  /* Moving right, find leftmost */
                    wrap_pos = key_cx;
                    wrap_best = i;
                } else if (dx < 0 && key_cx > wrap_pos) {  /* Moving left, find rightmost */
                    wrap_pos = key_cx;
                    wrap_best = i;
                }
            }
        }
        if (wrap_best >= 0) {
            best_idx = wrap_best;
        }
    }

    osk_select_idx = best_idx;
}

/* Draw OSK - v029: Smaller, no header, lower on screen, dynamic labels */
static void DrawOSK(uint16_t *fb) {
    int osk_x = 5;
    int osk_y = 152;  /* v029: Moved down ~12 pixels, no header line */
    int key_w = 17;
    int key_h = 16;
    int osk_w = 280;  /* v029: Slightly narrower (16 keys * 17 + margins) */
    int osk_h = 84;   /* v029: 5 rows * 16 + margins = ~84 pixels */

    /* Background - semi-transparent effect via dark fill */
    DrawFBox(fb, osk_x, osk_y, osk_w, osk_h, COLOR_DKGRAY);
    DrawBox(fb, osk_x, osk_y, osk_w, osk_h, COLOR_WHITE);

    /* v029: No title bar in typing mode - only in mapping mode show minimal info */
    if (osk_mode == 1) {
        /* Mapping mode - show what we're mapping on right side */
        char title[32];
        snprintf(title, sizeof(title), "P%d %s",
                 osk_mapping_player + 1,
                 keymap_button_names[osk_mapping_button]);
        DrawText(fb, osk_x + osk_w - 60, osk_y + 2, title, COLOR_YELLOW);
    }

    /* Draw all keys - v029: keys start at top of OSK area */
    int keys_y = osk_y + 2;
    for (int i = 0; i < (int)OSK_KEY_COUNT; i++) {
        const OSKKey *k = &osk_keys[i];
        int kx = osk_x + 3 + k->x * key_w;
        int ky = keys_y + k->y * key_h;
        int kw = k->w * key_w - 2;
        int kh = key_h - 2;

        /* Key background */
        uint16_t bg_color = COLOR_DKGRAY;
        uint16_t fg_color = COLOR_WHITE;
        uint16_t border_color = COLOR_GRAY;

        /* v029: Highlight Shift when active (green) */
        if (osk_shift_active && k->keycode == MAC_KEY_SHIFT) {
            bg_color = COLOR_GREEN;
            fg_color = COLOR_WHITE;
            border_color = COLOR_YELLOW;
        }

        /* v029: Highlight Caps Lock when active (cyan) */
        if (osk_caps_on && k->keycode == MAC_KEY_CAPS) {
            bg_color = COLOR_CYAN;
            fg_color = COLOR_BLACK;
            border_color = COLOR_WHITE;
        }

        /* Currently selected key */
        if (i == osk_select_idx) {
            bg_color = COLOR_BLUE;
            fg_color = COLOR_YELLOW;
            border_color = COLOR_WHITE;
        }

        DrawFBox(fb, kx, ky, kw, kh, bg_color);
        DrawBox(fb, kx, ky, kw, kh, border_color);

        /* v029: Choose label based on shift/caps state */
        const char *label = k->label;  /* Default: lowercase/normal */
        if (osk_shift_active) {
            /* Shift active: show all shifted labels (uppercase + special chars) */
            label = k->shift_label;
        } else if (osk_caps_on && IsLetterKey(k->keycode)) {
            /* Caps Lock only affects letters */
            label = k->shift_label;
        }

        int label_len = strlen(label);
        int label_x = kx + (kw - label_len * 6) / 2;
        int label_y = ky + (kh - 7) / 2;
        DrawText(fb, label_x, label_y, label, fg_color);
    }
}

/* v025: Keymap menu scroll state */
static int keymap_scroll = 0;
#define KEYMAP_VISIBLE_ITEMS 6  /* How many items fit on screen */

/* Draw keymap submenu (P1 Keys or P2 Keys) - v025: now scrollable */
static void DrawKeymapMenu(uint16_t *fb) {
    int menu_x = 40;
    int menu_y = 30;
    int menu_w = 240;
    int menu_h = 180;

    /* Background */
    DrawFBox(fb, menu_x, menu_y, menu_w, menu_h, COLOR_DKGRAY);
    DrawBox(fb, menu_x, menu_y, menu_w, menu_h, COLOR_WHITE);
    DrawBox(fb, menu_x + 1, menu_y + 1, menu_w - 2, menu_h - 2, COLOR_GRAY);

    /* Title */
    char title[32];
    snprintf(title, sizeof(title), "P%d KEY MAPPING", keymap_menu_player + 1);
    DrawText(fb, menu_x + 10, menu_y + 5, title, COLOR_GREEN);

    /* Scroll indicator if needed */
    if (KEYMAP_BUTTON_COUNT > KEYMAP_VISIBLE_ITEMS) {
        char scroll_info[16];
        snprintf(scroll_info, sizeof(scroll_info), "[%d/%d]", keymap_menu_sel + 1, KEYMAP_BUTTON_COUNT);
        DrawText(fb, menu_x + menu_w - 50, menu_y + 5, scroll_info, COLOR_GRAY);
    }

    /* Button mappings - with scrolling */
    int *keymap = (keymap_menu_player == 0) ? p1_keymap : p2_keymap;
    int y = menu_y + 22;

    /* Adjust scroll to keep selection visible */
    if (keymap_menu_sel < keymap_scroll) {
        keymap_scroll = keymap_menu_sel;
    } else if (keymap_menu_sel >= keymap_scroll + KEYMAP_VISIBLE_ITEMS) {
        keymap_scroll = keymap_menu_sel - KEYMAP_VISIBLE_ITEMS + 1;
    }

    /* Draw visible items with section headers */
    for (int i = 0; i < KEYMAP_VISIBLE_ITEMS && (i + keymap_scroll) < KEYMAP_BUTTON_COUNT; i++) {
        int idx = i + keymap_scroll;

        /* v028: Section headers for mouse mode clarity */
        if (idx == 0) {
            DrawText(fb, menu_x + 10, y, "-- Mouse: A=LMB B=Cmd+Click --", COLOR_CYAN);
            y += 12;
        } else if (idx == 2) {
            DrawText(fb, menu_x + 10, y, "-- Keys (used in Mouse mode) --", COLOR_CYAN);
            y += 12;
        } else if (idx == 6) {
            DrawText(fb, menu_x + 10, y, "-- Mouse: DPAD = Movement --", COLOR_CYAN);
            y += 12;
        }

        uint16_t color = COLOR_WHITE;
        if (idx == keymap_menu_sel) {
            DrawFBox(fb, menu_x + 5, y - 1, menu_w - 10, 14, COLOR_BLUE);
            color = COLOR_YELLOW;
        }

        /* Button name */
        char label[32];
        snprintf(label, sizeof(label), "%s:", keymap_button_names[idx]);
        DrawText(fb, menu_x + 10, y, label, color);

        /* Current key */
        const char *keyname = GetKeyName(keymap[idx]);
        int key_x = menu_x + menu_w - 10 - strlen(keyname) * 6;
        DrawText(fb, key_x, y, keyname, color);

        y += 14;
    }

    /* Scroll arrows */
    if (keymap_scroll > 0) {
        DrawText(fb, menu_x + menu_w / 2 - 6, menu_y + 18, "^", COLOR_YELLOW);
    }
    if (keymap_scroll + KEYMAP_VISIBLE_ITEMS < KEYMAP_BUTTON_COUNT) {
        DrawText(fb, menu_x + menu_w / 2 - 6, menu_y + menu_h - 32, "v", COLOR_YELLOW);
    }

    /* Instructions */
    DrawText(fb, menu_x + 10, menu_y + menu_h - 18, "A:Change  B:Back", COLOR_GRAY);
}

/* Handle OSK input - returns: 0=no action, 1=key selected (A), 2=cancelled (B)
 * v027: Changed return values to distinguish select vs cancel for typing mode */
static int HandleOSKInput(int *result) {
    static int prev_up = 0, prev_down = 0, prev_left = 0, prev_right = 0;
    static int prev_a = 0, prev_b = 0;

    int cur_up = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP);
    int cur_down = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN);
    int cur_left = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT);
    int cur_right = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT);
    int cur_a = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A);
    int cur_b = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B);

    /* v025: Cooldown after opening - skip input processing */
    if (osk_cooldown > 0) {
        osk_cooldown--;
        prev_up = cur_up; prev_down = cur_down;
        prev_left = cur_left; prev_right = cur_right;
        prev_a = cur_a; prev_b = cur_b;
        return 0;
    }

    /* Navigation */
    if (cur_up && !prev_up) OSKNavigate(0, -1);
    if (cur_down && !prev_down) OSKNavigate(0, 1);
    if (cur_left && !prev_left) OSKNavigate(-1, 0);
    if (cur_right && !prev_right) OSKNavigate(1, 0);

    /* v029: Track A held on Shift key for shift toggle via long press */
    int current_keycode = osk_keys[osk_select_idx].keycode;
    if (cur_a && current_keycode == MAC_KEY_SHIFT) {
        osk_shift_hold_frames++;
        if (osk_shift_hold_frames >= OSK_SHIFT_HOLD_THRESHOLD && !osk_shift_active) {
            osk_shift_active = 1;
            XLOG("OSK: Shift enabled (long press)");
        }
    } else {
        osk_shift_hold_frames = 0;
    }

    /* A = Select key - return 1 */
    if (cur_a && !prev_a) {
        *result = osk_keys[osk_select_idx].keycode;
        prev_a = cur_a;
        prev_up = cur_up; prev_down = cur_down;
        prev_left = cur_left; prev_right = cur_right;
        prev_b = cur_b;
        return 1;  /* Key selected */
    }

    /* B = Cancel - return 2 */
    if (cur_b && !prev_b) {
        *result = -1;  /* Cancelled */
        prev_a = cur_a;
        prev_up = cur_up; prev_down = cur_down;
        prev_left = cur_left; prev_right = cur_right;
        prev_b = cur_b;
        return 2;  /* Cancelled */
    }

    prev_up = cur_up; prev_down = cur_down;
    prev_left = cur_left; prev_right = cur_right;
    prev_a = cur_a; prev_b = cur_b;
    return 0;
}

/* Handle keymap submenu input - returns 1 if should close */
static int HandleKeymapMenuInput(void) {
    static int prev_up = 0, prev_down = 0;
    static int prev_a = 0, prev_b = 0;

    int cur_up = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP);
    int cur_down = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN);
    int cur_a = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A);
    int cur_b = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B);

    /* v028: Wait for button release on first entry to prevent double-press */
    if (keymap_menu_cooldown > 0) {
        keymap_menu_cooldown--;
        prev_up = cur_up; prev_down = cur_down;
        prev_a = cur_a; prev_b = cur_b;
        return 0;
    }

    /* Navigation */
    if (cur_up && !prev_up) {
        keymap_menu_sel--;
        if (keymap_menu_sel < 0) keymap_menu_sel = KEYMAP_BUTTON_COUNT - 1;
    }
    if (cur_down && !prev_down) {
        keymap_menu_sel++;
        if (keymap_menu_sel >= KEYMAP_BUTTON_COUNT) keymap_menu_sel = 0;
    }

    /* A = Open OSK to change key */
    if (cur_a && !prev_a) {
        int *keymap = (keymap_menu_player == 0) ? p1_keymap : p2_keymap;
        int current_keycode = keymap[keymap_menu_sel];
        osk_active = 1;
        osk_mode = 1;  /* Mapping mode */
        osk_mapping_player = keymap_menu_player;
        osk_mapping_button = keymap_menu_sel;
        osk_select_idx = GetOSKIndexFromKeycode(current_keycode);  /* v028: Start at current key */
        osk_cooldown = 10;    /* v025: Cooldown frames to wait for button release */
        osk_shift_active = 0; /* v029: Reset shift/caps when opening */
        prev_a = cur_a;
        return 0;
    }

    /* B = Back to main menu */
    if (cur_b && !prev_b) {
        prev_up = cur_up; prev_down = cur_down;
        prev_a = cur_a; prev_b = cur_b;
        return 1;
    }

    prev_up = cur_up; prev_down = cur_down;
    prev_a = cur_a; prev_b = cur_b;
    return 0;
}

/* Input mode: 0=Mouse, 1=Keyboard */
static int sf2000_input_mode = 0;

/* v032: L+R instant toggle for mouse/keyboard mode */
static int prev_lr_both = 0;  /* Edge detection for L+R combo */

/* Mouse speed - now uses opt_mouse_speed from menu */
#define GET_MOUSE_SPEED() (mouse_speed_table[opt_mouse_speed] * 4)

/* Button edge detection */
static int prev_up = 0, prev_down = 0, prev_left = 0, prev_right = 0;
static int prev_a = 0, prev_b = 0, prev_x = 0, prev_y = 0;
static int prev_l = 0, prev_r = 0;

/* Mouse button state */
static int mouse_lmb_pressed = 0;
static int mouse_rmb_pressed = 0;
static int mouse_a_lmb_pressed = 0;
static int mouse_b_rmb_pressed = 0;

/* Keyboard key state */
static int key_space_pressed = 0;
static int key_option_pressed = 0;
static int key_control_pressed = 0;
static int key_return_pressed = 0;
static int key_up_pressed = 0;
static int key_down_pressed = 0;
static int key_left_pressed = 0;
static int key_right_pressed = 0;
static int key_escape_pressed = 0;
static int key_tab_pressed = 0;
static int key_command_pressed = 0;

/* External functions from SF2000 platform files */
extern void timer_tick(void);
extern void video_refresh(void);

/* External from main_sf2000.cpp */
extern bool BasiliskInit(const char *rom_path, const char *disk_path);
extern void BasiliskRun(void);
extern void BasiliskExit(void);

/*===========================================================================*/
/* SAVE STATE SYSTEM - v033                                                   */
/*===========================================================================*/

/* v033: Include UAE CPU headers for access to regs and memory functions
 * These are already included via cpu_emulation.h which is included via main.h */
#include "newcpu.h"

/* v033: XPRAM is declared in xpram.h, include it */
#include "xpram.h"

/* v034: Timer functions for tick_counter save/restore */
#include "timer.h"

#define SAVESTATE_XPRAM_SIZE 256

/* v033: Save state header */
#define SAVESTATE_MAGIC   0x4D414353  /* "MACS" */
#define SAVESTATE_VERSION 2   /* v034: bumped version for tick_counter */

typedef struct {
    uint32_t magic;           /* SAVESTATE_MAGIC */
    uint32_t version;         /* SAVESTATE_VERSION */
    uint32_t ram_size;        /* RAMSize at save time */
    uint32_t cpu_type;        /* CPUType */
    uint32_t fpu_type;        /* FPUType */
    uint32_t flags;           /* Reserved flags */
} SaveStateHeader;

/* v033: CPU state structure (matches UAE regstruct) */
typedef struct {
    uint32_t regs[16];        /* D0-D7, A0-A7 */
    uint32_t pc;              /* Program Counter */
    uint16_t sr;              /* Status Register */
    uint32_t usp, isp, msp;   /* Stack pointers */
    uint32_t vbr, sfc, dfc;   /* Control registers */
    int32_t intmask;          /* Interrupt mask */
    uint32_t spcflags;        /* Special flags */
    int8_t t1, t0, s, m, x, stopped;  /* CPU flags */
} SaveStateCPU;

/* v033: Timer descriptor for save state */
typedef struct {
    uint32_t task;            /* Mac address of TMTask */
    int64_t wakeup;           /* Wakeup time */
    uint8_t in_use;           /* In use flag */
    uint8_t padding[7];       /* Alignment */
} SaveStateTimer;

#define SAVESTATE_NUM_TIMERS 64

/* v033: ADB state for save state */
typedef struct {
    int32_t mouse_x, mouse_y;
    int32_t old_mouse_x, old_mouse_y;
    uint8_t mouse_button[3];
    uint8_t old_mouse_button[3];
    uint8_t relative_mouse;
    uint8_t key_states[16];
    uint8_t key_buffer[16];
    uint32_t key_read_ptr, key_write_ptr;
    uint8_t mouse_reg_3[2];
    uint8_t key_reg_2[2];
    uint8_t key_reg_3[2];
    uint8_t keyboard_type;
    uint8_t padding[1];
} SaveStateADB;

/* v033: Complete save state structure (excluding RAM which is appended) */
typedef struct {
    SaveStateHeader header;
    SaveStateCPU cpu;
    uint8_t xpram[SAVESTATE_XPRAM_SIZE];
    SaveStateTimer timers[SAVESTATE_NUM_TIMERS];
    SaveStateADB adb;
    uint32_t interrupt_flags;
    /* v034: Timer tick counter - critical for timer synchronization */
    uint64_t tick_counter;
    /* RAM follows immediately after this structure */
} SaveStateData;

/* v033: Timer and ADB save functions - simplified for initial implementation
 * v034: Added tick_counter for timer synchronization */

/*===========================================================================*/
/* LIBRETRO API IMPLEMENTATION                                                */
/*===========================================================================*/

void retro_set_environment(retro_environment_t cb) {
    environ_cb = cb;

    /* Set core options */
    struct retro_variable variables[] = {
        { "basilisk_cpu", "CPU Type; 68020|68030|68040" },
        { "basilisk_ram", "RAM Size; 4MB|8MB|16MB|32MB" },
        { NULL, NULL },
    };
    cb(RETRO_ENVIRONMENT_SET_VARIABLES, variables);

    /* No game required - we can run with just ROM */
    int no_game = 1;
    cb(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &no_game);
}

void retro_set_video_refresh(retro_video_refresh_t cb) {
    video_cb = cb;
}

void retro_set_audio_sample(retro_audio_sample_t cb) {
    audio_cb = cb;
}

void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) {
    audio_batch_cb = cb;
}

void retro_set_input_poll(retro_input_poll_t cb) {
    input_poll_cb = cb;
}

void retro_set_input_state(retro_input_state_t cb) {
    input_state_cb = cb;
}

void retro_init(void) {
    XLOG_ENTER("retro_init");

    /* Get system directory */
    if (environ_cb(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system_directory) && system_directory) {
        XLOG("  system_directory: %s", system_directory);
    } else {
        system_directory = ".";
        XLOG("  system_directory: (default) .");
    }

    /* Get save directory */
    if (environ_cb(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &save_directory) && save_directory) {
        XLOG("  save_directory: %s", save_directory);
    } else {
        save_directory = ".";
        XLOG("  save_directory: (default) .");
    }

    /* Get content directory */
    if (environ_cb(RETRO_ENVIRONMENT_GET_CONTENT_DIRECTORY, &content_directory) && content_directory) {
        XLOG("  content_directory: %s", content_directory);
    } else {
        content_directory = ".";
        XLOG("  content_directory: (default) .");
    }

    /* Set pixel format to RGB565 */
    unsigned fmt = RETRO_PIXEL_FORMAT_RGB565;
    if (!environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt)) {
        XLOG("ERROR: RGB565 not supported!");
    } else {
        XLOG("  Pixel format: RGB565");
    }

    /* Build ROM path */
    snprintf(rom_path, sizeof(rom_path), "%s/mac.rom", system_directory);
    XLOG("  rom_path: %s", rom_path);

    basilisk_initialized = false;
    XLOG_EXIT("retro_init");
}

void retro_deinit(void) {
    XLOG("retro_deinit()");

    if (basilisk_initialized) {
        BasiliskExit();
        basilisk_initialized = false;
    }
}

unsigned retro_api_version(void) {
    return RETRO_API_VERSION;
}

void retro_get_system_info(struct retro_system_info *info) {
    memset(info, 0, sizeof(*info));
    info->library_name = "Basilisk II";
    info->library_version = BASILISK_VERSION;
    info->valid_extensions = "dsk|img|hfv";
    info->need_fullpath = 1;
    info->block_extract = 0;
}

void retro_get_system_av_info(struct retro_system_av_info *info) {
    /* v021: Use PAL (50Hz) or NTSC (60Hz) based on setting */
    info->timing.fps = sf2000_opt_timing ? 50.0 : 60.0;
    info->timing.sample_rate = 22050.0;
    info->geometry.base_width = SCREEN_WIDTH;
    info->geometry.base_height = SCREEN_HEIGHT;
    info->geometry.max_width = SCREEN_WIDTH;
    info->geometry.max_height = SCREEN_HEIGHT;
    info->geometry.aspect_ratio = 4.0f / 3.0f;
}

void retro_set_controller_port_device(unsigned port, unsigned device) {
    /* Only one joystick port */
    (void)port;
    (void)device;
}

void retro_reset(void) {
    XLOG("retro_reset()");
    /* TODO: Implement Mac reset */
}

/*
 * Handle input - v009
 * Mouse mode: DPAD=mouse, L/A=LMB, R/B=RMB
 * Keyboard mode: DPAD=arrows, A=Space, B=Option, X=Control, Y=Return
 * L+R hold 3 sec = toggle mode
 */
static void poll_input(void) {
    input_poll_cb();

    /* Read all buttons */
    int cur_up    = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP);
    int cur_down  = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN);
    int cur_left  = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT);
    int cur_right = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT);
    int cur_a     = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A);
    int cur_b     = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B);
    int cur_x     = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X);
    int cur_y     = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_Y);
    int cur_l     = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L);
    int cur_r     = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R);

    /* Sync input mode from menu option */
    sf2000_input_mode = opt_input_mode;

    /* v037: L+R toggle and zoom handling - both work together
     * L+R pressed together = toggle mouse/keyboard mode (always works)
     * When zoom is enabled (opt_zoom_mode > 0):
     * - L alone toggles zoom in/out
     * - R + DPAD pans the zoomed view */
    static int prev_l_zoom = 0;
    static int prev_l_for_lr = 0;  /* Track L state for L+R detection */
    static int prev_r_for_lr = 0;  /* Track R state for L+R detection */
    int zoom_r_held = 0;  /* Track if R is being used for zoom pan */
    int lr_toggle_triggered = 0;  /* Track if L+R was triggered this frame */

    /* v037: L+R toggle - works regardless of zoom mode
     * Detect when BOTH L and R become pressed together */
    int cur_lr_both = (cur_l && cur_r) ? 1 : 0;
    if (cur_lr_both && !prev_lr_both) {
        /* L+R just pressed together - toggle mode */
        opt_input_mode = !opt_input_mode;
        sf2000_input_mode = opt_input_mode;
        /* Show notification */
        snprintf(notification_text, sizeof(notification_text),
                 sf2000_input_mode ? "Keyboard Mode" : "Mouse Mode");
        notification_timer = NOTIFICATION_FRAMES;
        XLOG("Input mode: %s", sf2000_input_mode ? "KEYBOARD" : "MOUSE");
        lr_toggle_triggered = 1;
    }
    prev_lr_both = cur_lr_both;

    /* v037: Zoom mode handling - only if L+R wasn't triggered */
    if (opt_zoom_mode > 0 && !lr_toggle_triggered) {
        int step = zoom_step_table[opt_zoom_mode];

        /* L alone (without R) toggles zoom in/out */
        if (cur_l && !prev_l_zoom && !cur_r) {
            zoom_active = !zoom_active;
            if (zoom_active) {
                /* Entering zoom - center the view */
                extern int sf2000_opt_resolution;
                int mac_w = sf2000_opt_resolution ? 640 : 512;
                int mac_h = sf2000_opt_resolution ? 480 : 384;
                zoom_offset_x = (mac_w - 320) / 2;
                zoom_offset_y = (mac_h - 240) / 2;
                snprintf(notification_text, sizeof(notification_text), "Zoom: 1:1");
            } else {
                snprintf(notification_text, sizeof(notification_text), "Zoom: Scaled");
            }
            notification_timer = NOTIFICATION_FRAMES;
            XLOG("Zoom: %s", zoom_active ? "1:1" : "Scaled");
        }
        prev_l_zoom = cur_l;

        /* R + DPAD pans the zoomed view (only when zoomed and R held without L) */
        if (cur_r && !cur_l && zoom_active) {
            zoom_r_held = 1;  /* Block normal R and DPAD functions */
            extern int sf2000_opt_resolution;
            int mac_w = sf2000_opt_resolution ? 640 : 512;
            int mac_h = sf2000_opt_resolution ? 480 : 384;
            int max_x = mac_w - 320;
            int max_y = mac_h - 240;

            if (cur_left)  zoom_offset_x -= step;
            if (cur_right) zoom_offset_x += step;
            if (cur_up)    zoom_offset_y -= step;
            if (cur_down)  zoom_offset_y += step;

            /* Clamp to valid range */
            if (zoom_offset_x < 0) zoom_offset_x = 0;
            if (zoom_offset_y < 0) zoom_offset_y = 0;
            if (zoom_offset_x > max_x) zoom_offset_x = max_x;
            if (zoom_offset_y > max_y) zoom_offset_y = max_y;
        }
    }

    /* v035: Skip normal input if R is held for zoom pan */
    if (zoom_r_held) {
        return;  /* Don't process any other input this frame */
    }

    if (sf2000_input_mode == 0) {
        /* ===== MOUSE MODE ===== */
        /* v030: DPAD = mouse, A = LMB, B = Cmd+click (fixed timing), X/Y/L/R = from keymap */
        static int mouse_x_pressed = 0, mouse_y_pressed = 0;
        static int mouse_l_pressed = 0, mouse_r_pressed = 0;

        /* DPAD = mouse movement */
        int dx = 0, dy = 0;
        int speed = GET_MOUSE_SPEED();
        if (cur_left)  dx -= speed;
        if (cur_right) dx += speed;
        if (cur_up)    dy -= speed;
        if (cur_down)  dy += speed;

        if (dx != 0 || dy != 0) {
            ADBMouseMoved(dx, dy);
        }

        /* A = LMB */
        if (cur_a && !mouse_a_lmb_pressed) {
            ADBMouseDown(0);
            mouse_a_lmb_pressed = 1;
        } else if (!cur_a && mouse_a_lmb_pressed) {
            ADBMouseUp(0);
            mouse_a_lmb_pressed = 0;
        }

        /* v038: B = Modifier + LMB click (RMB emulation for Mac apps)
         * opt_rmb_mode: 0 = Command+LMB (Warcraft 2), 1 = Option+LMB (Settlers 2)
         * Fixed timing: Modifier must be held before mouse click for Mac to recognize it.
         * State machine: 0=idle, 1=mod_held_waiting, 2=mod+click_active */
        static int rmb_click_state = 0;
        int rmb_modifier = opt_rmb_mode ? MAC_KEY_OPTION : MAC_KEY_COMMAND;
        if (cur_b) {
            if (rmb_click_state == 0) {
                /* B just pressed - hold modifier first */
                ADBKeyDown(rmb_modifier);
                rmb_click_state = 1;  /* Wait one frame */
            } else if (rmb_click_state == 1) {
                /* Modifier held for one frame - now click */
                ADBMouseDown(0);
                rmb_click_state = 2;  /* Now in mod+click mode */
            }
            /* state 2 = keep holding */
        } else {
            if (rmb_click_state == 2) {
                /* B released - release mouse then modifier */
                ADBMouseUp(0);
                ADBKeyUp(rmb_modifier);
            } else if (rmb_click_state == 1) {
                /* B released before click happened - release modifier */
                ADBKeyUp(rmb_modifier);
            }
            rmb_click_state = 0;
        }

        /* X = p1_keymap[2] (configurable) */
        if (cur_x && !mouse_x_pressed) {
            ADBKeyDown(p1_keymap[2]);
            mouse_x_pressed = 1;
        } else if (!cur_x && mouse_x_pressed) {
            ADBKeyUp(p1_keymap[2]);
            mouse_x_pressed = 0;
        }

        /* Y = p1_keymap[3] (configurable) */
        if (cur_y && !mouse_y_pressed) {
            ADBKeyDown(p1_keymap[3]);
            mouse_y_pressed = 1;
        } else if (!cur_y && mouse_y_pressed) {
            ADBKeyUp(p1_keymap[3]);
            mouse_y_pressed = 0;
        }

        /* L = p1_keymap[4] (configurable, unless zoom mode or L+R held for mode toggle) */
        if (opt_zoom_mode == 0) {
            if (cur_l && !mouse_l_pressed && !cur_r) {
                ADBKeyDown(p1_keymap[4]);
                mouse_l_pressed = 1;
            } else if (!cur_l && mouse_l_pressed) {
                ADBKeyUp(p1_keymap[4]);
                mouse_l_pressed = 0;
            }

            /* R = p1_keymap[5] (configurable, unless L+R held for mode toggle) */
            if (cur_r && !mouse_r_pressed && !cur_l) {
                ADBKeyDown(p1_keymap[5]);
                mouse_r_pressed = 1;
            } else if (!cur_r && mouse_r_pressed) {
                ADBKeyUp(p1_keymap[5]);
                mouse_r_pressed = 0;
            }
        } else {
            /* v035: Zoom mode - release any held L/R keys */
            if (mouse_l_pressed) {
                ADBKeyUp(p1_keymap[4]);
                mouse_l_pressed = 0;
            }
            if (mouse_r_pressed) {
                ADBKeyUp(p1_keymap[5]);
                mouse_r_pressed = 0;
            }
        }

    } else {
        /* ===== KEYBOARD MODE (P1) - v021: uses configurable p1_keymap ===== */
        /* DPAD = p1_keymap[6-9] (v025: configurable) */
        if (cur_up && !key_up_pressed) {
            ADBKeyDown(p1_keymap[6]);
            key_up_pressed = 1;
        } else if (!cur_up && key_up_pressed) {
            ADBKeyUp(p1_keymap[6]);
            key_up_pressed = 0;
        }

        if (cur_down && !key_down_pressed) {
            ADBKeyDown(p1_keymap[7]);
            key_down_pressed = 1;
        } else if (!cur_down && key_down_pressed) {
            ADBKeyUp(p1_keymap[7]);
            key_down_pressed = 0;
        }

        if (cur_left && !key_left_pressed) {
            ADBKeyDown(p1_keymap[8]);
            key_left_pressed = 1;
        } else if (!cur_left && key_left_pressed) {
            ADBKeyUp(p1_keymap[8]);
            key_left_pressed = 0;
        }

        if (cur_right && !key_right_pressed) {
            ADBKeyDown(p1_keymap[9]);
            key_right_pressed = 1;
        } else if (!cur_right && key_right_pressed) {
            ADBKeyUp(p1_keymap[9]);
            key_right_pressed = 0;
        }

        /* A = p1_keymap[0] (default: Space) */
        if (cur_a && !key_space_pressed) {
            ADBKeyDown(p1_keymap[0]);
            key_space_pressed = 1;
        } else if (!cur_a && key_space_pressed) {
            ADBKeyUp(p1_keymap[0]);
            key_space_pressed = 0;
        }

        /* B = p1_keymap[1] (default: Control) */
        if (cur_b && !key_control_pressed) {
            ADBKeyDown(p1_keymap[1]);
            key_control_pressed = 1;
        } else if (!cur_b && key_control_pressed) {
            ADBKeyUp(p1_keymap[1]);
            key_control_pressed = 0;
        }

        /* X = p1_keymap[2] (default: Option) */
        if (cur_x && !key_option_pressed) {
            ADBKeyDown(p1_keymap[2]);
            key_option_pressed = 1;
        } else if (!cur_x && key_option_pressed) {
            ADBKeyUp(p1_keymap[2]);
            key_option_pressed = 0;
        }

        /* Y = p1_keymap[3] (default: Return) */
        if (cur_y && !key_return_pressed) {
            ADBKeyDown(p1_keymap[3]);
            key_return_pressed = 1;
        } else if (!cur_y && key_return_pressed) {
            ADBKeyUp(p1_keymap[3]);
            key_return_pressed = 0;
        }

        /* v035: L/R handling depends on zoom mode */
        if (opt_zoom_mode == 0) {
            /* L = p1_keymap[4] (default: Escape) - when not held with R for mode toggle */
            if (cur_l && !prev_l && !cur_r) {
                ADBKeyDown(p1_keymap[4]);
                key_escape_pressed = 1;
            } else if (!cur_l && key_escape_pressed) {
                ADBKeyUp(p1_keymap[4]);
                key_escape_pressed = 0;
            }

            /* R = p1_keymap[5] (default: Tab) - when not held with L for mode toggle */
            if (cur_r && !prev_r && !cur_l) {
                ADBKeyDown(p1_keymap[5]);
                key_tab_pressed = 1;
            } else if (!cur_r && key_tab_pressed) {
                ADBKeyUp(p1_keymap[5]);
                key_tab_pressed = 0;
            }
        } else {
            /* v035: Zoom mode active - L/R used for zoom, release any held keys */
            if (key_escape_pressed) {
                ADBKeyUp(p1_keymap[4]);
                key_escape_pressed = 0;
            }
            if (key_tab_pressed) {
                ADBKeyUp(p1_keymap[5]);
                key_tab_pressed = 0;
            }
        }
    }

    /* ===== PLAYER 2 - ALWAYS KEYBOARD MODE (v021) ===== */
    /* P2 uses its own p2_keymap, independent of P1's mode */
    static int p2_key_pressed[6] = {0,0,0,0,0,0};
    static int p2_arrow_pressed[4] = {0,0,0,0};  /* up,down,left,right */

    int p2_up    = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP);
    int p2_down  = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN);
    int p2_left  = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT);
    int p2_right = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT);
    int p2_a     = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A);
    int p2_b     = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B);
    int p2_x     = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X);
    int p2_y     = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_Y);
    int p2_l     = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L);
    int p2_r     = input_state_cb(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R);

    /* P2 DPAD = p2_keymap[6-9] (v025: configurable) */
    if (p2_up && !p2_arrow_pressed[0]) {
        ADBKeyDown(p2_keymap[6]);
        p2_arrow_pressed[0] = 1;
    } else if (!p2_up && p2_arrow_pressed[0]) {
        ADBKeyUp(p2_keymap[6]);
        p2_arrow_pressed[0] = 0;
    }

    if (p2_down && !p2_arrow_pressed[1]) {
        ADBKeyDown(p2_keymap[7]);
        p2_arrow_pressed[1] = 1;
    } else if (!p2_down && p2_arrow_pressed[1]) {
        ADBKeyUp(p2_keymap[7]);
        p2_arrow_pressed[1] = 0;
    }

    if (p2_left && !p2_arrow_pressed[2]) {
        ADBKeyDown(p2_keymap[8]);
        p2_arrow_pressed[2] = 1;
    } else if (!p2_left && p2_arrow_pressed[2]) {
        ADBKeyUp(p2_keymap[8]);
        p2_arrow_pressed[2] = 0;
    }

    if (p2_right && !p2_arrow_pressed[3]) {
        ADBKeyDown(p2_keymap[9]);
        p2_arrow_pressed[3] = 1;
    } else if (!p2_right && p2_arrow_pressed[3]) {
        ADBKeyUp(p2_keymap[9]);
        p2_arrow_pressed[3] = 0;
    }

    /* P2 A = p2_keymap[0] */
    if (p2_a && !p2_key_pressed[0]) {
        ADBKeyDown(p2_keymap[0]);
        p2_key_pressed[0] = 1;
    } else if (!p2_a && p2_key_pressed[0]) {
        ADBKeyUp(p2_keymap[0]);
        p2_key_pressed[0] = 0;
    }

    /* P2 B = p2_keymap[1] */
    if (p2_b && !p2_key_pressed[1]) {
        ADBKeyDown(p2_keymap[1]);
        p2_key_pressed[1] = 1;
    } else if (!p2_b && p2_key_pressed[1]) {
        ADBKeyUp(p2_keymap[1]);
        p2_key_pressed[1] = 0;
    }

    /* P2 X = p2_keymap[2] */
    if (p2_x && !p2_key_pressed[2]) {
        ADBKeyDown(p2_keymap[2]);
        p2_key_pressed[2] = 1;
    } else if (!p2_x && p2_key_pressed[2]) {
        ADBKeyUp(p2_keymap[2]);
        p2_key_pressed[2] = 0;
    }

    /* P2 Y = p2_keymap[3] */
    if (p2_y && !p2_key_pressed[3]) {
        ADBKeyDown(p2_keymap[3]);
        p2_key_pressed[3] = 1;
    } else if (!p2_y && p2_key_pressed[3]) {
        ADBKeyUp(p2_keymap[3]);
        p2_key_pressed[3] = 0;
    }

    /* P2 L = p2_keymap[4] */
    if (p2_l && !p2_key_pressed[4]) {
        ADBKeyDown(p2_keymap[4]);
        p2_key_pressed[4] = 1;
    } else if (!p2_l && p2_key_pressed[4]) {
        ADBKeyUp(p2_keymap[4]);
        p2_key_pressed[4] = 0;
    }

    /* P2 R = p2_keymap[5] */
    if (p2_r && !p2_key_pressed[5]) {
        ADBKeyDown(p2_keymap[5]);
        p2_key_pressed[5] = 1;
    } else if (!p2_r && p2_key_pressed[5]) {
        ADBKeyUp(p2_keymap[5]);
        p2_key_pressed[5] = 0;
    }

    /* Update prev state for edge detection */
    prev_up = cur_up;
    prev_down = cur_down;
    prev_left = cur_left;
    prev_right = cur_right;
    prev_a = cur_a;
    prev_b = cur_b;
    prev_x = cur_x;
    prev_y = cur_y;
    prev_l = cur_l;
    prev_r = cur_r;
}

void retro_run(void) {
    static int prev_start_menu = 0;
    static int menu_close_cooldown = 0;  /* Prevent immediate reopen */

    input_poll_cb();

    /* Cooldown after menu close to prevent START from reopening immediately */
    if (menu_close_cooldown > 0) {
        menu_close_cooldown--;
    }

    /* Check for START press to open menu */
    int cur_start = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START);
    if (!menu_active && !osk_active && cur_start && !prev_start_menu && menu_close_cooldown == 0) {
        menu_active = 1;
        XLOG("Menu opened (START)");
    }
    prev_start_menu = cur_start;

    /* v025: Check for SELECT to open/close typing OSK
     * v028: SELECT also closes OSK (on release to prevent flicker) */
    static int prev_select = 0;
    int cur_select = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT);
    if (!menu_active && cur_select && !prev_select) {
        if (!osk_active) {
            /* Open OSK */
            osk_active = 1;
            osk_mode = 0;  /* Typing mode */
            osk_select_idx = 30;  /* Start at 'A' */
            osk_cooldown = 10;
            osk_shift_active = 0;  /* v029: Reset shift when opening */
            /* Note: Don't reset osk_caps_on - preserve caps lock state across opens */
            XLOG("OSK opened (SELECT) - typing mode");
        }
        /* Note: Don't close on press - wait for release */
    }
    /* v028: Close OSK on SELECT release (button was pressed, now released) */
    if (osk_active && !cur_select && prev_select && osk_cooldown == 0) {
        osk_active = 0;
        osk_shift_active = 0;  /* v029: Reset shift when closing */
        XLOG("OSK closed (SELECT released)");
    }
    prev_select = cur_select;

    /* Handle menu or emulation */
    if (menu_active) {
        /* v021: Handle OSK, keymap submenu, or main menu
         * v027: Updated for new HandleOSKInput return values */
        if (osk_active) {
            /* OSK mode */
            int result;
            int action = HandleOSKInput(&result);
            if (action == 1 && result >= 0 && osk_mode == 1) {
                /* Key was selected in mapping mode - apply and close */
                if (osk_mapping_player == 0) {
                    p1_keymap[osk_mapping_button] = result;
                } else {
                    p2_keymap[osk_mapping_button] = result;
                }
                XLOG("Mapped P%d %s to key 0x%02x",
                     osk_mapping_player + 1,
                     keymap_button_names[osk_mapping_button], result);
                osk_active = 0;
            } else if (action == 2) {
                /* B pressed - close OSK (cancelled) */
                osk_active = 0;
            }

            /* Draw OSK */
            if (sf2000_frame_buffer) {
                DrawOSK(sf2000_frame_buffer);
            }
        } else if (keymap_menu_active) {
            /* Keymap submenu mode */
            if (HandleKeymapMenuInput()) {
                keymap_menu_active = 0;
            }

            /* Draw keymap menu */
            if (sf2000_frame_buffer) {
                DrawKeymapMenu(sf2000_frame_buffer);
            }
        } else {
            /* Main menu mode */
            if (HandleMenuInput()) {
                menu_active = 0;
                menu_close_cooldown = 10;  /* 10 frame cooldown */
                XLOG("Menu closed, starting emulation");
            }

            /* Draw menu on frame buffer */
            if (sf2000_frame_buffer) {
                DrawMenu(sf2000_frame_buffer);
            }
        }
    } else if (osk_active) {
        /* v025: OSK opened via SELECT during emulation - handle typing mode
         * v027: Keep OSK open after typing - only close on B (cancel)
         * v029: Toggleable shift, caps lock highlight */
        int result;
        int action = HandleOSKInput(&result);
        if (action == 1 && result >= 0 && osk_mode == 0) {
            /* Key was selected in typing mode */
            if (result == MAC_KEY_SHIFT) {
                /* v029: Shift key - toggle on/off */
                osk_shift_active = !osk_shift_active;
                XLOG("OSK: Shift %s", osk_shift_active ? "ON" : "OFF");
            } else if (result == MAC_KEY_CAPS) {
                /* v029: Caps Lock - toggle local state for highlighting + send to Mac */
                osk_caps_on = !osk_caps_on;
                ADBKeyDown(result);
                ADBKeyUp(result);
                XLOG("OSK: Caps Lock %s", osk_caps_on ? "ON" : "OFF");
            } else {
                /* Regular key - apply shift if enabled */
                if (osk_shift_active) {
                    ADBKeyDown(MAC_KEY_SHIFT);
                    ADBKeyDown(result);
                    ADBKeyUp(result);
                    ADBKeyUp(MAC_KEY_SHIFT);
                    osk_shift_active = 0;  /* v029: Reset shift after one character */
                    XLOG("OSK typed SHIFT+0x%02x (staying open)", result);
                } else {
                    ADBKeyDown(result);
                    ADBKeyUp(result);
                    XLOG("OSK typed key 0x%02x (staying open)", result);
                }
            }
            /* Don't close - user can type more characters! */
        } else if (action == 2) {
            /* B pressed - close OSK */
            osk_active = 0;
            osk_shift_active = 0;  /* v029: Reset shift state */
            XLOG("OSK closed (B pressed)");
        }

        /* Run emulation in background */
        if (basilisk_initialized) {
            timer_tick();
            BasiliskRun();
            video_refresh();
        }

        /* Draw OSK overlay on top of emulation */
        if (sf2000_frame_buffer) {
            DrawOSK(sf2000_frame_buffer);
            DrawFPS(sf2000_frame_buffer);
        }
    } else {
        /* Emulation mode */
        poll_input();

        if (basilisk_initialized) {
            /* Frameskip logic */
            static int skip_counter = 0;
            int should_skip = (opt_frameskip > 0 && skip_counter < opt_frameskip);
            skip_counter++;
            if (skip_counter > opt_frameskip) skip_counter = 0;

            /* Increment timer */
            timer_tick();

            /* Run CPU */
            BasiliskRun();

            /* Refresh video (unless skipping) */
            if (!should_skip) {
                video_refresh();
            }
        }

        /* Draw FPS overlay */
        if (sf2000_frame_buffer) {
            DrawFPS(sf2000_frame_buffer);
        }
    }

    /* FPS counter - using real time like QPSX */
    fps_frame_count++;
    unsigned long now = get_time_ms();
    if (fps_last_time == 0) {
        fps_last_time = now;
    } else {
        unsigned long elapsed = now - fps_last_time;
        if (elapsed >= 1000) {
            fps_current = (fps_frame_count * 1000) / elapsed;
            fps_frame_count = 0;

            /* Update average (ring buffer) */
            fps_history[fps_history_idx] = fps_current;
            fps_history_idx = (fps_history_idx + 1) % 10;
            if (fps_history_count < 10) fps_history_count++;

            int sum = 0;
            for (int i = 0; i < fps_history_count; i++) sum += fps_history[i];
            fps_avg = sum / fps_history_count;

            fps_last_time = now;
        }
    }

    /* v032: Draw mode change notification (over all other content) */
    if (sf2000_frame_buffer && !menu_active) {
        DrawNotification(sf2000_frame_buffer);
    }

    /* Send frame to frontend */
    if (sf2000_frame_buffer) {
        video_cb(sf2000_frame_buffer, SCREEN_WIDTH, SCREEN_HEIGHT, SCREEN_WIDTH * 2);
    } else {
        static uint16_t black_frame[SCREEN_WIDTH * SCREEN_HEIGHT] = {0};
        video_cb(black_frame, SCREEN_WIDTH, SCREEN_HEIGHT, SCREEN_WIDTH * 2);
    }

    /* v027B: VBL AUDIO HOOK - audio is triggered via VideoInterrupt() during VBL
     * The AudioInterrupt() is called automatically during emulation in a safe
     * CPU context. We just need to read the buffer here and output to frontend.
     *
     * ALWAYS output audio to frontend - with real samples or silence. */
    if (audio_batch_cb && basilisk_initialized) {
        static int16_t silence_buffer[512 * 2] = {0};  /* 512 stereo samples */
        int samples = 0;
        int16_t *output_buf = silence_buffer;

        /* Get audio samples generated during VBL (if SPU enabled and not in menu) */
        if (opt_spu_enabled && !menu_active) {
            samples = sf2000_audio_get_samples();
            if (samples > 0) {
                int16_t *real_buf = sf2000_audio_get_buffer();
                if (real_buf) {
                    output_buf = real_buf;
                    /* Cap to 512 samples per frame to prevent buffer bloat */
                    if (samples > 512) samples = 512;
                }
            }
            sf2000_audio_clear();
        }

        /* ALWAYS output something - silence if no real samples */
        if (samples <= 0) {
            samples = 368;  /* ~1 frame at 22050 Hz / 60 fps */
            output_buf = silence_buffer;
        }

        audio_batch_cb(output_buf, samples);
    }

    libretro_frame_count++;
}

int retro_load_game(const struct retro_game_info *info) {
    XLOG_ENTER("retro_load_game");

    if (info && info->path) {
        /* Copy disk path */
        strncpy(disk_path, info->path, sizeof(disk_path) - 1);
        disk_path[sizeof(disk_path) - 1] = '\0';
        strncpy(sf2000_disk_path, info->path, sizeof(sf2000_disk_path) - 1);
        sf2000_disk_path[sizeof(sf2000_disk_path) - 1] = '\0';
        XLOG("  disk_path: %s", disk_path);

        /* Extract game name for per-game config */
        ExtractGameName(info->path);
        XLOG("  game_name: %s", current_game_name);
    } else {
        disk_path[0] = '\0';
        sf2000_disk_path[0] = '\0';
        current_game_name[0] = '\0';
        XLOG("  No disk provided (boot ROM only)");
    }

    /* v021: Initialize default keymaps before loading config */
    InitDefaultKeymaps();

    /* Build config paths and load configs */
    BuildGameConfigPath();
    LoadGlobalConfig();
    int game_cfg_loaded = LoadGameConfig();

    /* Decide whether to show menu on start:
     * - If always_start_menu is ON: always show menu
     * - If always_start_menu is OFF: use start_menu_game from game config */
    if (opt_always_start_menu) {
        menu_active = 1;
        XLOG("  Menu ON (always_start_menu)");
    } else if (game_cfg_loaded) {
        menu_active = opt_start_menu_game;
        XLOG("  Menu %s (start_menu_game)", menu_active ? "ON" : "OFF");
    } else {
        menu_active = 1;  /* No game config = show menu */
        XLOG("  Menu ON (no game config)");
    }

    /* Copy loaded options to exports for video/main */
    sf2000_opt_resolution = opt_resolution;
    sf2000_opt_scaling = opt_scaling;
    sf2000_opt_cpu_type = opt_cpu_type;
    sf2000_opt_ram_size = opt_ram_size;
    sf2000_opt_gfx_boost = opt_gfx_boost;
    sf2000_opt_timing = opt_timing;
    sf2000_opt_modelid = opt_modelid;  /* v030: Model ID */

    /* v020: Will sync SPU enabled after init (audio needs to be initialized first) */

    /* Initialize Basilisk II */
    XLOG("  Calling BasiliskInit...");
    XLOG("    rom_path: %s", rom_path);
    XLOG("    disk_path: %s", disk_path[0] ? disk_path : "(none)");

    if (!BasiliskInit(rom_path, disk_path)) {
        XLOG("ERROR: BasiliskInit returned false!");
        return 0;  /* false */
    }

    /* v020: Sync SPU enabled setting now that audio is initialized */
    sf2000_audio_set_enabled(opt_spu_enabled != 0);
    XLOG("  SPU Audio: %s", opt_spu_enabled ? "ON" : "OFF");

    basilisk_initialized = true;
    XLOG_EXIT("retro_load_game");
    XLOG("Basilisk II ready to run!");
    return 1;  /* true */
}

void retro_unload_game(void) {
    XLOG("retro_unload_game()");

    if (basilisk_initialized) {
        BasiliskExit();
        basilisk_initialized = false;
    }
}

unsigned retro_get_region(void) {
    return RETRO_REGION_PAL;
}

int retro_load_game_special(unsigned type, const struct retro_game_info *info, size_t num) {
    (void)type;
    (void)info;
    (void)num;
    return 0;  /* false */
}

size_t retro_serialize_size(void) {
    /* v035: Save states disabled - disk state cannot be reliably saved
     * Return 1 byte so libretro knows we "support" it but it's a no-op */
    return 1;
}

int retro_serialize(void *data, size_t size) {
    /* v035: Save states disabled - disk state cannot be reliably saved
     * Write 1 dummy byte to satisfy libretro API */
    if (data && size >= 1) {
        ((uint8_t*)data)[0] = 0x00;
    }
    return 1;  /* Report success but do nothing */
}

int retro_unserialize(const void *data, size_t size) {
    /* v035: Save states disabled - do nothing on load */
    (void)data;
    (void)size;
    return 1;  /* Report success but do nothing */
}

void retro_cheat_reset(void) {
    /* No cheats */
}

void retro_cheat_set(unsigned index, int enabled, const char *code) {
    (void)index;
    (void)enabled;
    (void)code;
}

void *retro_get_memory_data(unsigned id) {
    (void)id;
    return NULL;
}

size_t retro_get_memory_size(unsigned id) {
    (void)id;
    return 0;
}
