/*
 *  ether_sf2000.cpp - Ethernet device driver for SF2000 (dummy)
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "cpu_emulation.h"
#include "macos_util.h"
#include "prefs.h"
#include "ether.h"

#define DEBUG 0
#include "debug.h"

// No Ethernet support on SF2000

// Ethernet address and data (defined in ether.cpp)
extern uint8 ether_addr[6];
extern uint32 ether_data;

/*
 *  Initialization
 */

bool ether_init(void) {
    D(bug("ether_init()\n"));
    return false;  // No Ethernet
}

/*
 *  Deinitialization
 */

void ether_exit(void) {
    D(bug("ether_exit()\n"));
}

/*
 *  Reset
 */

void ether_reset(void) {
    // No-op
}

/*
 *  Add multicast address
 */

int16 ether_add_multicast(uint32 pb) {
    return noErr;
}

/*
 *  Delete multicast address
 */

int16 ether_del_multicast(uint32 pb) {
    return noErr;
}

/*
 *  Attach protocol handler
 */

int16 ether_attach_ph(uint16 type, uint32 handler) {
    return noErr;
}

/*
 *  Detach protocol handler
 */

int16 ether_detach_ph(uint16 type) {
    return noErr;
}

/*
 *  Transmit raw ethernet packet
 */

int16 ether_write(uint32 wds) {
    return noErr;
}

/*
 *  Start/stop UDP thread (not supported)
 */

bool ether_start_udp_thread(int socket_fd) {
    return false;
}

void ether_stop_udp_thread(void) {
}

/*
 *  Ethernet interrupt
 */

void EtherInterrupt(void) {
    // No-op
}
