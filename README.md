# Basilisk II for SF2000/GB300

A port of the Basilisk II Macintosh 68k emulator for the SF2000 and GB300 handheld game consoles.

**Author:** Grzegorz Korycki (@the_q_dev on Telegram)

## Overview

This is a libretro core that emulates classic Macintosh computers (68020/68030/68040) on the SF2000 and GB300 handheld devices. It allows you to run Mac OS 7.x-8.1 and classic Macintosh software on these budget retro handhelds.

## Requirements

- **ROM File:** `mac.rom` - Place in `SD:\bios\` folder
- **Disk Image:** HFS disk image with Mac OS installed
- **Core File:** `core_87000000` - Place in `SD:\cores\macintosh\`

## Features

### Display Options

| Option | Values | Restart Required |
|--------|--------|------------------|
| **Resolution** | 512x384, 640x480 | Yes |
| **Scaling** | Nearest, LUT (bilinear) | Yes |
| **L/R Zoom** | Off, 4px, 8px, 16px, 32px | No |
| **Show FPS** | On/Off | No |
| **CPU Meter** | On/Off | No |

- **512x384**: Uses bilinear interpolation (1.6:1 scaling)
- **640x480**: Uses 2x2 area averaging (exact 2:1 scaling)
- **Zoom Mode**: Press L to toggle 1:1 pixel view, hold R + D-Pad to pan

### Performance Settings

| Option | Values | Description |
|--------|--------|-------------|
| **Frameskip** | 0-5 | Skip frames to improve speed |
| **GFX Boost** | 1-14 | CPU cycle throttling (higher = faster, less accurate) |

GFX Boost levels:
- **1-10**: Normal to aggressive (500K-50K cycles/frame)
- **11-14**: Extreme (40K-10K cycles/frame) - marked red in menu

### System Configuration (Restart Required)

| Option | Values |
|--------|--------|
| **CPU Type** | 68020, 68030, 68040 |
| **RAM Size** | 4MB, 8MB, 16MB, 32MB |
| **Model ID** | Auto, Mac IIci, Quadra 900, Quadra 650 |
| **Timing** | NTSC 60Hz, PAL 50Hz |

### Audio

| Option | Values |
|--------|--------|
| **SPU Audio** | On/Off |

- 22050 Hz sample rate, 16-bit stereo
- VBL-synced audio for stable playback

### Input Modes

The emulator supports two input modes for Player 1, switchable with **L+R**:

#### Mouse Mode
| Button | Action |
|--------|--------|
| D-Pad | Move mouse cursor |
| A | Left click |
| B | Command + Left click |
| X | Option key |
| Y | Return key |

#### Keyboard Mode
| Button | Default Key |
|--------|-------------|
| A | Space |
| B | Control |
| X | Option |
| Y | Return |
| L | Escape |
| R | Tab |
| D-Pad | Arrow keys |

### Player 2 Support

Player 2 always operates in keyboard mode with separate key mappings:
- Default: A=Z, B=X, X=C, Y=V, L=A, R=S, D-Pad=Arrows

### Key Customization

Both players have fully customizable key mappings:
- Access via **P1 Keys...** and **P2 Keys...** menu items
- On-screen keyboard with full QWERTY layout
- All modifier keys available (Ctrl, Option, Command, Shift, etc.)
- 10 buttons configurable per player

### Mouse Speed

13 speed levels available: x1, x2, x3, x4, x6, x8, x10, x12, x16, x20, x24, x28, x32

### Zoom Feature (v035)

When L/R Zoom is enabled (not "Off"):
- **L button**: Toggle between scaled view and 1:1 pixel view
- **R + D-Pad**: Pan the zoomed view
- Pan step size configurable (4px, 8px, 16px, 32px)
- View is centered when zoom is activated
- Clamped to screen boundaries

### Configuration System

- **Global Config**: `basilisk.cfg` - stores global settings
- **Per-Game Config**: `<game>.cfg` - individual game settings
- **Auto-Save**: Settings saved automatically on menu changes

### Menu Options

| Option | Description |
|--------|-------------|
| **Always Start Menu** | Show menu on every launch (global) |
| **Start Menu (Game)** | Show menu for this specific game |
| **Save Settings** | Manually save current configuration |

## Controls Summary

| Action | Button(s) |
|--------|-----------|
| Open Menu | START (hold) |
| Switch Mouse/Keyboard | L + R (together) |
| Toggle Zoom | L (when zoom enabled) |
| Pan Zoom | R + D-Pad (when zoomed) |

## Menu Navigation

| Button | Action |
|--------|--------|
| D-Pad Up/Down | Navigate menu items |
| A | Select / Change value |
| B | Back / Exit menu |
| L/R | Page up/down in long menus |

## Building from Source

### Prerequisites

- WSL (Windows Subsystem for Linux)
- MIPS32 toolchain (`mips32-mti-elf`)
- Multicore framework (sf2000_multicore or gb300_multicore)

### Build Scripts

Four build scripts are provided for different platforms:

| Script | Platform | Framework |
|--------|----------|-----------|
| `build_sf2000_mc.bat` | SF2000 | multicore official |
| `build_sf2000_frogui.bat` | SF2000 | FrogUI (Trademarked69) |
| `build_gb300_mc.bat` | GB300 | multicore official |
| `build_gb300_frogui.bat` | GB300 | FrogUI (Trademarked69) |

### Directory Structure

Required multicore directories:
- `C:\Temp\sf2000_multicore_official` - SF2000 multicore
- `C:\Temp\gb300_multicore` - GB300 multicore
- `C:\Temp_FrogUI\sf2000_multicore` - FrogUI (both platforms)

## Technical Specifications

- **Target Platform**: SF2000/GB300 (MIPS32 little-endian, no hardware FPU)
- **Output Resolution**: 320x240 RGB565
- **libretro API**: Full integration
- **Soft FPU**: Software floating-point emulation

## Version History

- **v035**: Added L/R Zoom feature, removed save states (disk state unreliable)
- **v034**: Save state improvements (reverted)
- **v033**: Initial save state support
- **v032**: L+R instant mode switching with notifications
- **v030**: Model ID selection
- **v028**: Player 2 support
- **v025**: Full key customization, 32MB RAM support

## Credits

- **Basilisk II**: Christian Bauer and contributors
- **SF2000 Port**: Grzegorz Korycki
- **libretro**: The libretro team
- **Multicore Framework**: madcock, Trademarked69

## License

This project is licensed under the GNU General Public License v2.0 - see the [LICENSE](LICENSE) file for details.

Basilisk II is Copyright (C) 1997-2008 Christian Bauer and licensed under GPL v2.
