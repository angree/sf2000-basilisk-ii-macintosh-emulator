/*
 *  serial_sf2000.cpp - Serial device driver for SF2000 (dummy)
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "macos_util.h"
#include "prefs.h"
#include "serial.h"
#include "serial_defs.h"

#define DEBUG 0
#include "debug.h"

// No serial support on SF2000

// Serial port instances (defined in serial.cpp)
extern SERDPort *the_serd_port[2];

class SF2000SerialDriver : public SERDPort {
public:
    SF2000SerialDriver() : SERDPort() {}
    virtual ~SF2000SerialDriver() {}

    virtual int16 open(uint16 config) { return noErr; }
    virtual int16 prime_in(uint32 pb, uint32 dce) { return noErr; }
    virtual int16 prime_out(uint32 pb, uint32 dce) { return noErr; }
    virtual int16 control(uint32 pb, uint32 dce, uint16 code) { return noErr; }
    virtual int16 status(uint32 pb, uint32 dce, uint16 code) { return noErr; }
    virtual int16 close() { return noErr; }
};

/*
 *  Initialization
 */

void SerialInit(void) {
    D(bug("SerialInit()\n"));
    the_serd_port[0] = new SF2000SerialDriver();
    the_serd_port[1] = new SF2000SerialDriver();
}

/*
 *  Deinitialization
 */

void SerialExit(void) {
    D(bug("SerialExit()\n"));
    if (the_serd_port[0]) {
        delete the_serd_port[0];
        the_serd_port[0] = NULL;
    }
    if (the_serd_port[1]) {
        delete the_serd_port[1];
        the_serd_port[1] = NULL;
    }
}
