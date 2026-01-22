/*
 *  main.cpp - Startup/shutdown code
 *
 *  Basilisk II (C) 1997-2008 Christian Bauer
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include "sysdeps.h"

#include "cpu_emulation.h"
#include "xpram.h"
#include "timer.h"
#include "sony.h"
#include "disk.h"
#include "cdrom.h"
#include "scsi.h"
#include "extfs.h"
#include "audio.h"
#include "video.h"
#include "serial.h"
#include "ether.h"
#include "clip.h"
#include "adb.h"
#include "rom_patches.h"
#include "user_strings.h"
#include "prefs.h"
#include "main.h"

#define DEBUG 0
#include "debug.h"

/* SF2000 logging */
#ifdef SF2000
extern "C" void xlog(const char *fmt, ...);
#define INITLOG(fmt, ...) xlog("INIT: " fmt "\n", ##__VA_ARGS__)
#else
#define INITLOG(fmt, ...) do {} while(0)
#endif

#if ENABLE_MON
#include "mon.h"

static uint32 mon_read_byte_b2(uintptr adr)
{
	return ReadMacInt8(adr);
}

static void mon_write_byte_b2(uintptr adr, uint32 b)
{
	WriteMacInt8(adr, b);
}
#endif


/*
 *  Initialize everything, returns false on error
 */

bool InitAll(void)
{
	INITLOG(">>> InitAll starting");

	// Check ROM version
	INITLOG("[1] CheckROM...");
	if (!CheckROM()) {
		INITLOG("ERROR: CheckROM FAILED!");
		ErrorAlert(STR_UNSUPPORTED_ROM_TYPE_ERR);
		return false;
	}
	INITLOG("  CheckROM OK, ROMVersion=%d", ROMVersion);

#if EMULATED_68K
	// Set CPU and FPU type (UAE emulation)
	INITLOG("[2] Setting CPU/FPU...");
	switch (ROMVersion) {
		case ROM_VERSION_64K:
		case ROM_VERSION_PLUS:
		case ROM_VERSION_CLASSIC:
			CPUType = 0;
			FPUType = 0;
			TwentyFourBitAddressing = true;
			INITLOG("  Classic ROM, CPU=0, 24bit");
			break;
		case ROM_VERSION_II:
			CPUType = PrefsFindInt32("cpu");
			if (CPUType < 2) CPUType = 2;
			if (CPUType > 4) CPUType = 4;
			FPUType = PrefsFindBool("fpu") ? 1 : 0;
			if (CPUType == 4) FPUType = 1;
			TwentyFourBitAddressing = true;
			INITLOG("  ROM_II, CPU=%d, FPU=%d, 24bit", CPUType, FPUType);
			break;
		case ROM_VERSION_32:
			CPUType = PrefsFindInt32("cpu");
			if (CPUType < 2) CPUType = 2;
			if (CPUType > 4) CPUType = 4;
			FPUType = PrefsFindBool("fpu") ? 1 : 0;
			if (CPUType == 4) FPUType = 1;
			TwentyFourBitAddressing = false;
			INITLOG("  ROM_32, CPU=%d, FPU=%d, 32bit", CPUType, FPUType);
			break;
		default:
			INITLOG("  UNKNOWN ROM version!");
			break;
	}
	CPUIs68060 = false;
#endif

	// Load XPRAM
	INITLOG("[3] XPRAMInit...");
	XPRAMInit();
	INITLOG("  XPRAMInit done");

	// Load XPRAM default values if signature not found
	if (XPRAM[0x0c] != 0x4e || XPRAM[0x0d] != 0x75
	 || XPRAM[0x0e] != 0x4d || XPRAM[0x0f] != 0x63) {
		D(bug("Loading XPRAM default values\n"));
		memset(XPRAM, 0, 0x100);
		XPRAM[0x0c] = 0x4e;	// "NuMc" signature
		XPRAM[0x0d] = 0x75;
		XPRAM[0x0e] = 0x4d;
		XPRAM[0x0f] = 0x63;
		XPRAM[0x01] = 0x80;	// InternalWaitFlags = DynWait (don't wait for SCSI devices upon bootup)
		XPRAM[0x10] = 0xa8;	// Standard PRAM values
		XPRAM[0x11] = 0x00;
		XPRAM[0x12] = 0x00;
		XPRAM[0x13] = 0x22;
		XPRAM[0x14] = 0xcc;
		XPRAM[0x15] = 0x0a;
		XPRAM[0x16] = 0xcc;
		XPRAM[0x17] = 0x0a;
		XPRAM[0x1c] = 0x00;
		XPRAM[0x1d] = 0x02;
		XPRAM[0x1e] = 0x63;
		XPRAM[0x1f] = 0x00;
		XPRAM[0x08] = 0x13;
		XPRAM[0x09] = 0x88;
		XPRAM[0x0a] = 0x00;
		XPRAM[0x0b] = 0xcc;
		XPRAM[0x76] = 0x00;	// OSDefault = MacOS
		XPRAM[0x77] = 0x01;
	}

	// Set boot volume
	int16 i16 = PrefsFindInt32("bootdrive");
	XPRAM[0x78] = i16 >> 8;
	XPRAM[0x79] = i16 & 0xff;
	i16 = PrefsFindInt32("bootdriver");
	XPRAM[0x7a] = i16 >> 8;
	XPRAM[0x7b] = i16 & 0xff;

	// Init drivers
	INITLOG("[4] SonyInit...");
	SonyInit();
	INITLOG("[5] DiskInit...");
	DiskInit();
	INITLOG("[6] CDROMInit...");
	CDROMInit();
	INITLOG("[7] SCSIInit...");
	SCSIInit();
	INITLOG("  Drivers done");

#if SUPPORTS_EXTFS
	INITLOG("[8] ExtFSInit...");
	ExtFSInit();
#else
	INITLOG("[8] ExtFS skipped");
#endif

	INITLOG("[9] SerialInit...");
	SerialInit();
	INITLOG("[10] EtherInit...");
	EtherInit();
	INITLOG("[11] TimerInit...");
	TimerInit();
	INITLOG("[12] ClipInit...");
	ClipInit();
	INITLOG("[13] ADBInit...");
	ADBInit();
	INITLOG("[14] AudioInit...");
	AudioInit();
	INITLOG("  Subsystems done");

	// Init video
	INITLOG("[15] VideoInit...");
	bool classic = (ROMVersion == ROM_VERSION_64K || ROMVersion == ROM_VERSION_PLUS || ROMVersion == ROM_VERSION_CLASSIC);
	INITLOG("  classic=%d", classic);
	if (!VideoInit(classic)) {
		INITLOG("ERROR: VideoInit FAILED!");
		return false;
	}
	INITLOG("  VideoInit OK");

	// Set default video mode in XPRAM
	INITLOG("[16] Setting XPRAM video...");
	XPRAM[0x56] = 0x42;
	XPRAM[0x57] = 0x32;
	INITLOG("  Checking VideoMonitors...");
	if (VideoMonitors.empty()) {
		INITLOG("ERROR: No VideoMonitors!");
		return false;
	}
	const monitor_desc &main_monitor = *VideoMonitors[0];
	XPRAM[0x58] = main_monitor.depth_to_apple_mode(main_monitor.get_current_mode().depth);
	XPRAM[0x59] = 0;
	INITLOG("  XPRAM video set");

#if EMULATED_68K
	INITLOG("[17] Init680x0...");
	if (!Init680x0()) {
		INITLOG("ERROR: Init680x0 FAILED!");
		return false;
	}
	INITLOG("  Init680x0 OK");
#endif

	INITLOG("[18] PatchROM...");
	if (!PatchROM()) {
		INITLOG("ERROR: PatchROM FAILED!");
		ErrorAlert(STR_UNSUPPORTED_ROM_TYPE_ERR);
		return false;
	}
	INITLOG("  PatchROM OK");

#if ENABLE_MON
	INITLOG("[19] mon_init...");
	mon_init();
	mon_read_byte = mon_read_byte_b2;
	mon_write_byte = mon_write_byte_b2;
#endif

	INITLOG("<<< InitAll SUCCESS");
	return true;
}


/*
 *  Deinitialize everything
 */

void ExitAll(void)
{
#if ENABLE_MON
	// Deinitialize mon
	mon_exit();
#endif

	// Save XPRAM
	XPRAMExit();

	// Exit video
	VideoExit();

	// Exit audio
	AudioExit();

	// Exit ADB
	ADBExit();

	// Exit clipboard
	ClipExit();

	// Exit Time Manager
	TimerExit();

	// Exit serial ports
	SerialExit();

	// Exit network
	EtherExit();

#if SUPPORTS_EXTFS
	// Exit external file system
	ExtFSExit();
#endif

	// Exit drivers
	SCSIExit();
	CDROMExit();
	DiskExit();
	SonyExit();
}


/*
 *  Display error/warning alert given the message string ID
 */

void ErrorAlert(int string_id)
{
	ErrorAlert(GetString(string_id));
}

void WarningAlert(int string_id)
{
	WarningAlert(GetString(string_id));
}
