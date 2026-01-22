/*
 * SF2000 Diagnostic/Logging System for Basilisk II
 * Based on uae4all sf2000_diag.h
 *
 * Provides xlog() output which is flushed immediately (important for crashes)
 */

#ifndef SF2000_DIAG_H
#define SF2000_DIAG_H

#ifdef SF2000

#ifdef __cplusplus
extern "C" {
#endif

/* External functions from sf2000_multicore debug.c */
extern void dbg_show_noblock(unsigned short background_color, const char *fmt, ...);
extern void xlog(const char *fmt, ...);
extern void lcd_bsod(const char *fmt, ...);
extern void dly_tsk(int ms);

/* Diagnostic macros */
#define XLOG(fmt, ...) xlog("BASILISK: " fmt "\n", ##__VA_ARGS__)
#define XLOG_STEP(step, msg) xlog("BASILISK: [%d] %s\n", step, msg)

/* Fatal error - blue screen of death */
#define XLOG_FATAL(msg) lcd_bsod("BASILISK FATAL:\n%s", msg)

/* Helper for function entry/exit logging */
#define XLOG_ENTER(func) xlog("BASILISK: >>> %s\n", func)
#define XLOG_EXIT(func) xlog("BASILISK: <<< %s\n", func)

/* Hex dump helper for debugging */
static inline void xlog_hex(const char *label, const void *data, int len) {
    const unsigned char *p = (const unsigned char *)data;
    xlog("BASILISK: %s [%d bytes]: ", label, len);
    for (int i = 0; i < len && i < 32; i++) {
        xlog("%02X ", p[i]);
    }
    xlog("\n");
}

#ifdef __cplusplus
}
#endif

#else /* not SF2000 */

#include <stdio.h>
#define XLOG(fmt, ...) printf("BASILISK: " fmt "\n", ##__VA_ARGS__)
#define XLOG_STEP(step, msg) printf("BASILISK: [%d] %s\n", step, msg)
#define XLOG_FATAL(msg) printf("BASILISK FATAL: %s\n", msg)
#define XLOG_ENTER(func) printf("BASILISK: >>> %s\n", func)
#define XLOG_EXIT(func) printf("BASILISK: <<< %s\n", func)
static inline void xlog_hex(const char *label, const void *data, int len) {
    const unsigned char *p = (const unsigned char *)data;
    printf("BASILISK: %s [%d bytes]: ", label, len);
    for (int i = 0; i < len && i < 32; i++) {
        printf("%02X ", p[i]);
    }
    printf("\n");
}

#endif /* SF2000 */

#endif /* SF2000_DIAG_H */
