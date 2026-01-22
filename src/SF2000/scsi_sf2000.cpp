/*
 *  scsi_sf2000.cpp - SCSI manager emulation for SF2000 (dummy)
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "prefs.h"
#include "scsi.h"

#define DEBUG 0
#include "debug.h"

// No SCSI support on SF2000

/*
 *  Initialization
 */

void SCSIInit(void) {
    D(bug("SCSIInit()\n"));
}

/*
 *  Deinitialization
 */

void SCSIExit(void) {
    D(bug("SCSIExit()\n"));
}

/*
 *  Check if device is connected
 */

bool SCSIDeviceAvailable(int id) {
    return false;  // No SCSI devices
}

/*
 *  Execute SCSI command
 */

int16 SCSICmd(int id, const uint8 *cmd, int cmd_length, uint8 *buffer, int buffer_length, bool reading) {
    return -1;  // No SCSI
}

/*
 *  Low-level SCSI functions (used by scsi.cpp)
 */

bool scsi_is_target_present(int id) {
    return false;
}

void scsi_set_cmd(int cmd_length, uint8 *cmd) {
    // No-op
}

bool scsi_set_target(int id, int lun) {
    return false;  // No SCSI
}

bool scsi_send_cmd(size_t data_length, bool reading, int sg_size, uint8 **sg_ptr, uint32 *sg_len, uint16 *stat, uint32 timeout) {
    if (stat)
        *stat = 2;  // Check condition
    return false;
}
