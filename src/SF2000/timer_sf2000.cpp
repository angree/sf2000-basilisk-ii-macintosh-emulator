/*
 *  timer_sf2000.cpp - Time-related functions for SF2000
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "timer.h"

#define DEBUG 0
#include "debug.h"

// Global tick counter (incremented by libretro at 60Hz)
static uint64 tick_counter = 0;

/*
 *  Return microseconds since boot
 */

uint64 GetTicks_usec(void) {
    // Each tick is 1/60 second = 16666 microseconds
    return tick_counter * 16667;
}

/*
 *  Delay for specified number of microseconds
 */

void Delay_usec(uint32 usec) {
    // Busy-wait (not great but simple)
    uint64 start = GetTicks_usec();
    while ((GetTicks_usec() - start) < usec) {
        // Spin
    }
}

/*
 *  Increment tick counter (called by libretro at 60Hz)
 */

void timer_tick(void) {
    tick_counter++;
}

/*
 *  v034: Get tick counter for save state
 */

uint64 timer_get_tick_counter(void) {
    return tick_counter;
}

/*
 *  v034: Set tick counter for save state restore
 */

void timer_set_tick_counter(uint64 value) {
    tick_counter = value;
}

/*
 *  Get current time in Mac format
 */

uint32 TimerDateTime(void) {
    // Return a fixed time for now (Mac epoch + some offset)
    // Mac epoch is 1904-01-01, Unix epoch is 1970-01-01
    // Difference is 2082844800 seconds
    return 2082844800 + (tick_counter / 60);
}

/*
 *  Get current time
 */

void timer_current_time(tm_time_t &t) {
    t = GetTicks_usec();
}

/*
 *  Add times
 */

void timer_add_time(tm_time_t &res, tm_time_t a, tm_time_t b) {
    res = a + b;
}

/*
 *  Subtract times
 */

void timer_sub_time(tm_time_t &res, tm_time_t a, tm_time_t b) {
    res = a - b;
}

/*
 *  Compare times
 */

int timer_cmp_time(tm_time_t a, tm_time_t b) {
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

/*
 *  Convert Mac time to host time
 */

void timer_mac2host_time(tm_time_t &res, int32 mactime) {
    // Mac time is in microseconds * -1 (negative means relative)
    if (mactime > 0) {
        // Absolute time in milliseconds
        res = (tm_time_t)mactime * 1000;
    } else {
        // Relative time in microseconds (already negative)
        res = (tm_time_t)(-mactime);
    }
}

/*
 *  Convert host time to Mac time
 */

int32 timer_host2mac_time(tm_time_t hosttime) {
    // Return microseconds
    return (int32)hosttime;
}
