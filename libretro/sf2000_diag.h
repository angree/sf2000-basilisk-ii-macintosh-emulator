/*
 * SF2000 Diagnostic Display for Castaway
 * Based on UAE4ALL sf2000_diag.h
 */

#ifndef SF2000_DIAG_H
#define SF2000_DIAG_H

#ifdef SF2000

#ifdef __cplusplus
extern "C" {
#endif

/* External functions from sf2000_multicore debug.c (in linker/debug.o) */
extern void xlog(const char *fmt, ...);
extern void lcd_bsod(const char *fmt, ...);

/* Simple diagnostic macro */
#define XLOG(msg) xlog("CASTAWAY: %s\n", msg)
#define XLOGF(fmt, ...) xlog("CASTAWAY: " fmt "\n", ##__VA_ARGS__)

/* Fatal error - blue screen of death */
#define DIAG_FATAL(msg) lcd_bsod("CASTAWAY FATAL:\n%s", msg)

#ifdef __cplusplus
}
#endif

#else /* not SF2000 */

#define XLOG(msg)
#define XLOGF(fmt, ...)
#define DIAG_FATAL(msg)

#endif /* SF2000 */

#endif /* SF2000_DIAG_H */
