/*
 *  video_sf2000.cpp - Video/graphics emulation for SF2000 libretro
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 *
 *  v005: Fixed monitor_desc registration - was completely missing!
 *        Mac renders at 512x384 8-bit, scaled to 320x240 RGB565
 *  v009: Added support for all bit depths (1, 2, 4, 8-bit) for 256 color mode
 *  v010: Changed Mac resolution to 640x480, lookup tables for 2:1 scaling
 *        with 2x2 area averaging for better quality
 *  v018: Fixed 512x384 scaling - dedicated LUT with bilinear interpolation
 *        512x384 uses 1.6:1 scale (8/5), 640x480 uses 2:1 scale
 *  v027B: VBL AUDIO HOOK - Trigger audio interrupt from VideoInterrupt()
 *         This ensures AudioInterrupt() runs in safe 60Hz interrupt context
 */

#include "sysdeps.h"

#include <string.h>
#include <vector>

#include "cpu_emulation.h"
#include "main.h"
#include "adb.h"
#include "macos_util.h"
#include "prefs.h"
#include "user_strings.h"
#include "video.h"
#include "video_defs.h"
#include "audio.h"      /* v027B: For AudioStatus in VBL audio hook */

#define DEBUG 0
#include "debug.h"

/* SF2000 logging */
#ifdef SF2000
extern "C" void xlog(const char *fmt, ...);
#define VLOG(fmt, ...) xlog("VIDEO: " fmt "\n", ##__VA_ARGS__)
#else
#define VLOG(fmt, ...) printf("VIDEO: " fmt "\n", ##__VA_ARGS__)
#endif

using std::vector;

/* Import settings from libretro-basilisk.cpp */
extern int sf2000_opt_resolution;  /* 0=512x384, 1=640x480 */
extern int sf2000_opt_scaling;     /* 0=nearest, 1=LUT */

/* v035: Zoom mode state from libretro-basilisk.cpp */
extern int zoom_active;     /* 0=normal scaled, 1=zoomed 1:1 */
extern int zoom_offset_x;   /* X offset into Mac framebuffer */
extern int zoom_offset_y;   /* Y offset into Mac framebuffer */

// Mac resolution - set at init based on sf2000_opt_resolution
static int MAC_SCREEN_WIDTH = 640;
static int MAC_SCREEN_HEIGHT = 480;

// SF2000 output resolution
#define SF2000_SCREEN_WIDTH  320
#define SF2000_SCREEN_HEIGHT 240

// Supported video modes
static vector<video_mode> VideoModes;

// Mac frame buffer (8-bit indexed)
static uint8 *the_buffer = NULL;
static uint32 the_buffer_size;

// Palette for 8-bit mode (256 colors, RGB565)
static uint16 mac_palette[256];

// Frame buffer provided by libretro (RGB565, 320x240)
uint16 *sf2000_frame_buffer = NULL;

// Current video depth for refresh
static video_depth current_depth = VDEPTH_8BIT;
static uint32 current_bytes_per_row = MAC_SCREEN_WIDTH;

/*
 * Lookup tables for scaling to 320x240
 * 640x480 -> 320x240: exact 2:1 scaling (simple)
 * 512x384 -> 320x240: 1.6:1 scaling (8/5) - needs bilinear interpolation
 */

// Simple LUT for nearest neighbor / 2:1 scaling
static uint16 scale_x_lut[SF2000_SCREEN_WIDTH];      // dst_x -> src_x base
static uint16 scale_y_lut[SF2000_SCREEN_HEIGHT];     // dst_y -> src_y base

// Bilinear interpolation LUT entry (for 512x384 scaling)
// Stores: source integer coord + fractional weight (0-255)
typedef struct {
    uint16 src_int;    // Integer source coordinate
    uint8 frac;        // Fractional weight (0-255, for lerp with next pixel)
} BilinearLutEntry;

static BilinearLutEntry bilinear_x_lut[SF2000_SCREEN_WIDTH];
static BilinearLutEntry bilinear_y_lut[SF2000_SCREEN_HEIGHT];

// Flag to track if lookup tables are initialized
static bool lut_initialized = false;
static bool is_512x384_mode = false;

/*
 *  SF2000 monitor_desc subclass
 *  This is REQUIRED by Basilisk II - main.cpp checks VideoMonitors vector
 */
class SF2000_monitor_desc : public monitor_desc {
public:
    SF2000_monitor_desc(const vector<video_mode> &available_modes,
                        video_depth default_depth,
                        uint32 default_id)
        : monitor_desc(available_modes, default_depth, default_id) {
        VLOG("SF2000_monitor_desc created");
    }

    ~SF2000_monitor_desc() {
        VLOG("SF2000_monitor_desc destroyed");
    }

    // Called by video driver to switch video mode
    virtual void switch_to_current_mode(void);

    // Called by video driver to set color palette
    virtual void set_palette(uint8 *pal, int num);

    bool video_open(void);
    void video_close(void);
};


/*
 *  Utility functions
 */

// Return bytes per row for requested depth
static uint32 bytes_per_row(uint32 width, video_depth depth) {
    switch (depth) {
        case VDEPTH_1BIT: return width / 8;
        case VDEPTH_2BIT: return width / 4;
        case VDEPTH_4BIT: return width / 2;
        case VDEPTH_8BIT: return width;
        case VDEPTH_16BIT: return width * 2;
        case VDEPTH_32BIT: return width * 4;
        default: return width;
    }
}

// Add mode to list
static void add_mode(uint32 width, uint32 height, uint32 resolution_id, video_depth depth) {
    video_mode mode;
    mode.x = width;
    mode.y = height;
    mode.resolution_id = resolution_id;
    mode.bytes_per_row = bytes_per_row(width, depth);
    mode.depth = depth;
    VideoModes.push_back(mode);
    VLOG("  Added mode: %dx%d, depth=%d, bpr=%d", width, height, depth, mode.bytes_per_row);
}

/*
 * Initialize scaling lookup tables
 * 512x384 -> 320x240: scale 1.6:1 (8/5) - bilinear interpolation
 * 640x480 -> 320x240: scale 2:1 exact - simple 2x2 averaging
 */
static void init_scale_lut(void) {
    VLOG("Initializing scaling lookup tables...");

    is_512x384_mode = (MAC_SCREEN_WIDTH == 512 && MAC_SCREEN_HEIGHT == 384);

    if (is_512x384_mode) {
        /*
         * 512x384 -> 320x240 bilinear LUT
         * Scale factor: 512/320 = 1.6 = 8/5
         * For dst pixel d, src coordinate = d * 8 / 5
         * Use 8-bit fixed point for fractional part
         */
        VLOG("  Initializing bilinear LUT for 512x384...");

        // X lookup with bilinear weights
        // src_x = dst_x * 512 / 320 = dst_x * 8 / 5
        for (int x = 0; x < SF2000_SCREEN_WIDTH; x++) {
            // Fixed point: multiply by 256 for fractional precision
            uint32 src_x_fp = (x * 512 * 256) / 320;
            bilinear_x_lut[x].src_int = src_x_fp >> 8;  // Integer part
            bilinear_x_lut[x].frac = src_x_fp & 0xFF;   // Fractional part (0-255)

            // Clamp to valid range
            if (bilinear_x_lut[x].src_int >= 511) {
                bilinear_x_lut[x].src_int = 510;
                bilinear_x_lut[x].frac = 255;
            }
        }

        // Y lookup with bilinear weights
        // src_y = dst_y * 384 / 240 = dst_y * 8 / 5
        for (int y = 0; y < SF2000_SCREEN_HEIGHT; y++) {
            uint32 src_y_fp = (y * 384 * 256) / 240;
            bilinear_y_lut[y].src_int = src_y_fp >> 8;
            bilinear_y_lut[y].frac = src_y_fp & 0xFF;

            if (bilinear_y_lut[y].src_int >= 383) {
                bilinear_y_lut[y].src_int = 382;
                bilinear_y_lut[y].frac = 255;
            }
        }

        // Also init simple LUT for nearest neighbor mode
        for (int x = 0; x < SF2000_SCREEN_WIDTH; x++) {
            scale_x_lut[x] = (x * 512) / 320;
            if (scale_x_lut[x] >= 512) scale_x_lut[x] = 511;
        }
        for (int y = 0; y < SF2000_SCREEN_HEIGHT; y++) {
            scale_y_lut[y] = (y * 384) / 240;
            if (scale_y_lut[y] >= 384) scale_y_lut[y] = 383;
        }

    } else {
        /*
         * 640x480 -> 320x240: exact 2:1 scaling
         * Simple integer mapping
         */
        VLOG("  Initializing simple LUT for 640x480...");

        for (int x = 0; x < SF2000_SCREEN_WIDTH; x++) {
            scale_x_lut[x] = x * 2;
            // Bilinear not needed for 2:1 but fill anyway
            bilinear_x_lut[x].src_int = x * 2;
            bilinear_x_lut[x].frac = 0;
        }
        for (int y = 0; y < SF2000_SCREEN_HEIGHT; y++) {
            scale_y_lut[y] = y * 2;
            bilinear_y_lut[y].src_int = y * 2;
            bilinear_y_lut[y].frac = 0;
        }
    }

    lut_initialized = true;
    VLOG("  LUT initialized for %dx%d -> %dx%d (mode=%s)",
         MAC_SCREEN_WIDTH, MAC_SCREEN_HEIGHT,
         SF2000_SCREEN_WIDTH, SF2000_SCREEN_HEIGHT,
         is_512x384_mode ? "bilinear" : "2x2avg");
}


/*
 *  Video mode switching
 */

void SF2000_monitor_desc::switch_to_current_mode(void) {
    VLOG("switch_to_current_mode");

    const video_mode &mode = get_current_mode();
    VLOG("  Mode: %dx%d, depth=%d", mode.x, mode.y, mode.depth);

    // Track current depth for video_refresh
    current_depth = mode.depth;
    current_bytes_per_row = mode.bytes_per_row;

    // Reallocate frame buffer if needed
    uint32 new_size = mode.bytes_per_row * mode.y;
    if (new_size != the_buffer_size && the_buffer != NULL) {
        free(the_buffer);
        the_buffer = (uint8 *)malloc(new_size);
        the_buffer_size = new_size;
        memset(the_buffer, 0, the_buffer_size);
    }

    // Update Mac frame base
    set_mac_frame_base(Host2MacAddr(the_buffer));
    VLOG("  mac_frame_base = 0x%08X", get_mac_frame_base());
}


/*
 *  Palette setting
 */

void SF2000_monitor_desc::set_palette(uint8 *pal, int num) {
    VLOG("set_palette: num=%d", num);

    // Convert Mac palette (RGB 8-8-8) to RGB565
    for (int i = 0; i < num && i < 256; i++) {
        uint8 r = pal[i * 3 + 0];
        uint8 g = pal[i * 3 + 1];
        uint8 b = pal[i * 3 + 2];
        mac_palette[i] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
    }
}


/*
 *  Open display
 */

bool SF2000_monitor_desc::video_open(void) {
    VLOG("video_open");

    const video_mode &mode = get_current_mode();
    VLOG("  Current mode: %dx%d, depth=%d", mode.x, mode.y, mode.depth);

    // v025: CRITICAL - Update current_depth and current_bytes_per_row for video_refresh!
    current_depth = mode.depth;
    current_bytes_per_row = mode.bytes_per_row;
    VLOG("  current_bytes_per_row = %d", current_bytes_per_row);

    // Allocate Mac frame buffer
    the_buffer_size = mode.bytes_per_row * mode.y;
    the_buffer = (uint8 *)malloc(the_buffer_size);
    if (the_buffer == NULL) {
        VLOG("ERROR: Cannot allocate Mac frame buffer (%d bytes)", the_buffer_size);
        return false;
    }
    memset(the_buffer, 0, the_buffer_size);
    VLOG("  the_buffer = %p (%d bytes)", the_buffer, the_buffer_size);

    // Set Mac frame buffer base address
    set_mac_frame_base(Host2MacAddr(the_buffer));
    VLOG("  mac_frame_base = 0x%08X", get_mac_frame_base());

    // Also set the global MacFrameBaseHost for compatibility
    extern uint32 MacFrameBaseHost;
    extern int32 MacFrameSize;
    extern int MacFrameLayout;
    MacFrameBaseHost = (uint32)the_buffer;
    MacFrameSize = the_buffer_size;
    MacFrameLayout = FLAYOUT_DIRECT;
    VLOG("  MacFrameBaseHost = 0x%08X", MacFrameBaseHost);

    // Set mouse to relative mode
    ADBSetRelMouseMode(true);

    return true;
}


/*
 *  Close display
 */

void SF2000_monitor_desc::video_close(void) {
    VLOG("video_close");

    if (the_buffer) {
        free(the_buffer);
        the_buffer = NULL;
    }
}


/*
 *  Initialization - called from InitAll()
 */

bool VideoInit(bool classic) {
    VLOG("VideoInit(classic=%d)", classic);

    if (classic) {
        VLOG("ERROR: Classic Mac not supported");
        return false;
    }

    // Set resolution based on config option
    if (sf2000_opt_resolution == 0) {
        MAC_SCREEN_WIDTH = 512;
        MAC_SCREEN_HEIGHT = 384;
        VLOG("Using 512x384 resolution");
    } else {
        MAC_SCREEN_WIDTH = 640;
        MAC_SCREEN_HEIGHT = 480;
        VLOG("Using 640x480 resolution");
    }

    // Clear mode list
    VideoModes.clear();

    // Add video modes at selected resolution
    VLOG("Adding video modes...");
    add_mode(MAC_SCREEN_WIDTH, MAC_SCREEN_HEIGHT, 0x80, VDEPTH_1BIT);   // B&W
    add_mode(MAC_SCREEN_WIDTH, MAC_SCREEN_HEIGHT, 0x80, VDEPTH_2BIT);   // 4 colors
    add_mode(MAC_SCREEN_WIDTH, MAC_SCREEN_HEIGHT, 0x80, VDEPTH_4BIT);   // 16 colors
    add_mode(MAC_SCREEN_WIDTH, MAC_SCREEN_HEIGHT, 0x80, VDEPTH_8BIT);   // 256 colors

    // Default mode - 8-bit (256 colors)
    video_depth default_depth = VDEPTH_8BIT;
    uint32 default_id = 0x80;

    VLOG("Creating SF2000_monitor_desc...");
    SF2000_monitor_desc *monitor = new SF2000_monitor_desc(VideoModes, default_depth, default_id);

    // CRITICAL: Add to VideoMonitors vector - this is what was missing!
    VLOG("Adding monitor to VideoMonitors vector...");
    VideoMonitors.push_back(monitor);
    VLOG("  VideoMonitors.size() = %d", (int)VideoMonitors.size());

    // Open the display
    VLOG("Opening video...");
    if (!monitor->video_open()) {
        VLOG("ERROR: video_open failed!");
        return false;
    }

    // Initialize palette to grayscale
    VLOG("Initializing grayscale palette...");
    for (int i = 0; i < 256; i++) {
        uint8 gray = 255 - i;  // Mac palette is inverted (0=white, 255=black)
        mac_palette[i] = ((gray >> 3) << 11) | ((gray >> 2) << 5) | (gray >> 3);
    }

    // Initialize scaling lookup tables - CRITICAL!
    init_scale_lut();

    // Allocate libretro output buffer
    VLOG("Allocating SF2000 frame buffer...");
    if (sf2000_frame_buffer == NULL) {
        sf2000_frame_buffer = (uint16 *)malloc(SF2000_SCREEN_WIDTH * SF2000_SCREEN_HEIGHT * 2);
        if (sf2000_frame_buffer) {
            memset(sf2000_frame_buffer, 0, SF2000_SCREEN_WIDTH * SF2000_SCREEN_HEIGHT * 2);
            VLOG("  sf2000_frame_buffer = %p", sf2000_frame_buffer);
        } else {
            VLOG("ERROR: Cannot allocate SF2000 frame buffer!");
        }
    }

    VLOG("VideoInit completed successfully");
    return true;
}


/*
 *  Deinitialization
 */

void VideoExit(void) {
    VLOG("VideoExit");

    // Close all monitors (we know they're all SF2000_monitor_desc)
    for (size_t i = 0; i < VideoMonitors.size(); i++) {
        SF2000_monitor_desc *monitor = static_cast<SF2000_monitor_desc *>(VideoMonitors[i]);
        if (monitor)
            monitor->video_close();
    }

    // Free SF2000 frame buffer
    if (sf2000_frame_buffer) {
        free(sf2000_frame_buffer);
        sf2000_frame_buffer = NULL;
    }
}


/*
 *  Get pixel value from Mac framebuffer based on current depth
 *  Mac uses MSB-first bit ordering for packed pixels
 */
static inline uint8 get_pixel(uint8 *buffer, int x, int y) {
    switch (current_depth) {
        case VDEPTH_1BIT: {
            // 8 pixels per byte, MSB is leftmost pixel
            int byte_offset = y * current_bytes_per_row + (x >> 3);
            int bit_pos = 7 - (x & 7);
            return (buffer[byte_offset] >> bit_pos) & 0x01;
        }
        case VDEPTH_2BIT: {
            // 4 pixels per byte
            int byte_offset = y * current_bytes_per_row + (x >> 2);
            int shift = (3 - (x & 3)) * 2;
            return (buffer[byte_offset] >> shift) & 0x03;
        }
        case VDEPTH_4BIT: {
            // 2 pixels per byte
            int byte_offset = y * current_bytes_per_row + (x >> 1);
            int shift = (1 - (x & 1)) * 4;
            return (buffer[byte_offset] >> shift) & 0x0F;
        }
        case VDEPTH_8BIT:
        default:
            // 1 pixel per byte
            return buffer[y * current_bytes_per_row + x];
    }
}

/*
 * Bilinear interpolation helper for RGB565
 * Interpolates between 4 pixels based on fractional weights fx, fy (0-255)
 */
static inline uint16 bilinear_rgb565(uint16 p00, uint16 p10, uint16 p01, uint16 p11,
                                      uint8 fx, uint8 fy) {
    // Extract RGB components
    uint32 r00 = p00 >> 11, r10 = p10 >> 11, r01 = p01 >> 11, r11 = p11 >> 11;
    uint32 g00 = (p00 >> 5) & 0x3F, g10 = (p10 >> 5) & 0x3F;
    uint32 g01 = (p01 >> 5) & 0x3F, g11 = (p11 >> 5) & 0x3F;
    uint32 b00 = p00 & 0x1F, b10 = p10 & 0x1F, b01 = p01 & 0x1F, b11 = p11 & 0x1F;

    // Bilinear interpolation: lerp in x, then lerp in y
    // Using fixed point (0-255 for weights)
    uint32 inv_fx = 255 - fx;
    uint32 inv_fy = 255 - fy;

    // Lerp top row (y=0)
    uint32 r_top = (r00 * inv_fx + r10 * fx) >> 8;
    uint32 g_top = (g00 * inv_fx + g10 * fx) >> 8;
    uint32 b_top = (b00 * inv_fx + b10 * fx) >> 8;

    // Lerp bottom row (y=1)
    uint32 r_bot = (r01 * inv_fx + r11 * fx) >> 8;
    uint32 g_bot = (g01 * inv_fx + g11 * fx) >> 8;
    uint32 b_bot = (b01 * inv_fx + b11 * fx) >> 8;

    // Lerp between rows
    uint32 r = (r_top * inv_fy + r_bot * fy) >> 8;
    uint32 g = (g_top * inv_fy + g_bot * fy) >> 8;
    uint32 b = (b_top * inv_fy + b_bot * fy) >> 8;

    return (r << 11) | (g << 5) | b;
}

/*
 *  Video refresh - convert Mac framebuffer to SF2000 RGB565 with scaling
 *  Called from retro_run() via video_refresh()
 *  v009: Supports all bit depths (1, 2, 4, 8-bit)
 *  v010: 640x480 to 320x240 using lookup tables with 2x2 area averaging
 *  v018: 512x384 to 320x240 using bilinear interpolation LUT
 *  v037: Added Sharp mode - fast path for uniform blocks, preserves edges
 */

void video_refresh(void) {
    if (the_buffer == NULL || sf2000_frame_buffer == NULL)
        return;

    if (!lut_initialized)
        return;

    uint16 *dst = sf2000_frame_buffer;

    /* v035: Zoom mode - 1:1 pixel copy from Mac framebuffer with offset */
    if (zoom_active) {
        for (int y = 0; y < SF2000_SCREEN_HEIGHT; y++) {
            int src_y = zoom_offset_y + y;
            for (int x = 0; x < SF2000_SCREEN_WIDTH; x++) {
                int src_x = zoom_offset_x + x;
                *dst++ = mac_palette[get_pixel(the_buffer, src_x, src_y)];
            }
        }
        return;
    }

    if (sf2000_opt_scaling == 0) {
        /* Nearest neighbor scaling - fast, works for both resolutions */
        for (int y = 0; y < SF2000_SCREEN_HEIGHT; y++) {
            int src_y = scale_y_lut[y];
            for (int x = 0; x < SF2000_SCREEN_WIDTH; x++) {
                int src_x = scale_x_lut[x];
                *dst++ = mac_palette[get_pixel(the_buffer, src_x, src_y)];
            }
        }
    } else if (is_512x384_mode) {
        /*
         * 512x384 -> 320x240: Bilinear interpolation
         * Scale factor 1.6:1 (8/5) - non-integer, needs proper filtering
         * Used for both Smooth and Sharp modes (Sharp falls back to bilinear for non-2:1)
         */
        for (int y = 0; y < SF2000_SCREEN_HEIGHT; y++) {
            int src_y = bilinear_y_lut[y].src_int;
            int src_y1 = src_y + 1;
            uint8 fy = bilinear_y_lut[y].frac;

            for (int x = 0; x < SF2000_SCREEN_WIDTH; x++) {
                int src_x = bilinear_x_lut[x].src_int;
                int src_x1 = src_x + 1;
                uint8 fx = bilinear_x_lut[x].frac;

                // Get 4 neighboring pixels
                uint16 p00 = mac_palette[get_pixel(the_buffer, src_x,  src_y)];
                uint16 p10 = mac_palette[get_pixel(the_buffer, src_x1, src_y)];
                uint16 p01 = mac_palette[get_pixel(the_buffer, src_x,  src_y1)];
                uint16 p11 = mac_palette[get_pixel(the_buffer, src_x1, src_y1)];

                // Bilinear interpolation
                *dst++ = bilinear_rgb565(p00, p10, p01, p11, fx, fy);
            }
        }
    } else if (sf2000_opt_scaling == 2) {
        /*
         * v037: Sharp mode for 640x480 -> 320x240
         * Fast path: if all 4 palette indices are same, use directly (no blending)
         * This preserves sharp edges for text/icons while being FASTER for flat areas
         */
        for (int y = 0; y < SF2000_SCREEN_HEIGHT; y++) {
            int src_y = scale_y_lut[y];
            int src_y1 = src_y + 1;

            for (int x = 0; x < SF2000_SCREEN_WIDTH; x++) {
                int src_x = scale_x_lut[x];
                int src_x1 = src_x + 1;

                // Get 4 palette indices first (cheaper than full RGB565 ops)
                uint8 i00 = get_pixel(the_buffer, src_x,  src_y);
                uint8 i10 = get_pixel(the_buffer, src_x1, src_y);
                uint8 i01 = get_pixel(the_buffer, src_x,  src_y1);
                uint8 i11 = get_pixel(the_buffer, src_x1, src_y1);

                // Fast path: all same index = uniform block
                if (i00 == i10 && i00 == i01 && i00 == i11) {
                    *dst++ = mac_palette[i00];
                } else {
                    // Mixed block - do 2x2 average
                    uint16 p00 = mac_palette[i00];
                    uint16 p10 = mac_palette[i10];
                    uint16 p01 = mac_palette[i01];
                    uint16 p11 = mac_palette[i11];

                    uint32 r = ((p00 >> 11) + (p10 >> 11) + (p01 >> 11) + (p11 >> 11)) >> 2;
                    uint32 g = (((p00 >> 5) & 0x3F) + ((p10 >> 5) & 0x3F) +
                                ((p01 >> 5) & 0x3F) + ((p11 >> 5) & 0x3F)) >> 2;
                    uint32 b = ((p00 & 0x1F) + (p10 & 0x1F) + (p01 & 0x1F) + (p11 & 0x1F)) >> 2;

                    *dst++ = (r << 11) | (g << 5) | b;
                }
            }
        }
    } else {
        /*
         * 640x480 -> 320x240: 2x2 area averaging (Smooth mode)
         * Exact 2:1 scaling - average each 2x2 block
         */
        for (int y = 0; y < SF2000_SCREEN_HEIGHT; y++) {
            int src_y = scale_y_lut[y];
            int src_y1 = src_y + 1;

            for (int x = 0; x < SF2000_SCREEN_WIDTH; x++) {
                int src_x = scale_x_lut[x];
                int src_x1 = src_x + 1;

                // Get 4 pixels from 2x2 block
                uint16 p00 = mac_palette[get_pixel(the_buffer, src_x,  src_y)];
                uint16 p10 = mac_palette[get_pixel(the_buffer, src_x1, src_y)];
                uint16 p01 = mac_palette[get_pixel(the_buffer, src_x,  src_y1)];
                uint16 p11 = mac_palette[get_pixel(the_buffer, src_x1, src_y1)];

                // Simple 2x2 average (equal weights)
                uint32 r = ((p00 >> 11) + (p10 >> 11) + (p01 >> 11) + (p11 >> 11)) >> 2;
                uint32 g = (((p00 >> 5) & 0x3F) + ((p10 >> 5) & 0x3F) +
                            ((p01 >> 5) & 0x3F) + ((p11 >> 5) & 0x3F)) >> 2;
                uint32 b = ((p00 & 0x1F) + (p10 & 0x1F) + (p01 & 0x1F) + (p11 & 0x1F)) >> 2;

                *dst++ = (r << 11) | (g << 5) | b;
            }
        }
    }
}


/*
 *  Set palette entry (called from video driver via monitor_desc)
 */

void video_set_palette(uint8 *pal, int num) {
    // Convert Mac palette (RGB 8-8-8) to RGB565
    for (int i = 0; i < num && i < 256; i++) {
        uint8 r = pal[i * 3 + 0];
        uint8 g = pal[i * 3 + 1];
        uint8 b = pal[i * 3 + 2];
        mac_palette[i] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
    }
}


/*
 *  Video interrupt (60Hz)
 *  v027B: VBL AUDIO HOOK - trigger audio interrupt here for safe Execute68k context
 */

void VideoInterrupt(void) {
    // Called during 60Hz interrupt - safe context for Execute68k!

    /* v027B: VBL AUDIO HOOK
     * Trigger audio interrupt here instead of from retro_run().
     * This ensures AudioInterrupt() (which calls Execute68k) runs
     * during emulation in a safe CPU context.
     * The audio interrupt will be processed right after VideoInterrupt
     * returns, in the same interrupt handling cycle (emul_op.cpp). */
    if (AudioStatus.num_sources > 0) {
        SetInterruptFlag(INTFLAG_AUDIO);
    }
}


/*
 *  Close full-screen mode
 */

void VideoQuitFullScreen(void) {
    // No-op on SF2000
}
