/*
 *  audio_sf2000.cpp - Audio support for SF2000 libretro
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 *
 *  Audio output via libretro audio_batch_cb()
 *
 *  v027B: VBL AUDIO HOOK - Audio is now triggered from VideoInterrupt()
 *         during the 60Hz VBL. This ensures AudioInterrupt() (which calls
 *         Execute68k) runs in a safe CPU context during emulation.
 *         sf2000_audio_process() no longer calls AudioInterrupt() directly!
 *
 *  v026: Buffer size reduced, re-entry guard added (still crashed)
 */

#include "sysdeps.h"
#include "cpu_emulation.h"
#include "main.h"
#include "prefs.h"
#include "audio.h"
#include "audio_defs.h"

#define DEBUG 0
#include "debug.h"

// Supported sample rates, sizes and channel counts (defined in audio.cpp)
#include <vector>
using std::vector;
extern vector<uint32> audio_sample_rates;
extern vector<uint16> audio_sample_sizes;
extern vector<uint16> audio_channel_counts;

// Audio configuration
#define AUDIO_SAMPLE_RATE   22050   // Hz
#define AUDIO_CHANNELS      2       // Stereo
#define AUDIO_SAMPLE_SIZE   16      // bits
#define AUDIO_BUFFER_SIZE   512     // v026: Reduced from 4096! (~23ms vs 186ms)
                                    // QPSX uses 256, UAE4ALL uses 1024

// Audio buffer for libretro output
static int16_t audio_buffer[AUDIO_BUFFER_SIZE * 2];  // *2 for stereo
static int audio_buffer_samples = 0;  // Number of stereo sample pairs ready

// SPU enable flag (can be toggled via menu)
static bool spu_enabled = true;

// Byte swap for big-endian Mac audio to little-endian output
static inline int16_t swap16(int16_t x) {
    return ((x & 0xFF) << 8) | ((x >> 8) & 0xFF);
}

/*
 *  External interface for libretro
 */

extern "C" void sf2000_audio_set_enabled(bool enabled) {
    spu_enabled = enabled;
}

extern "C" bool sf2000_audio_get_enabled(void) {
    return spu_enabled;
}

/*
 * v027B: Get number of audio samples in buffer
 * Audio is now triggered via VBL hook in VideoInterrupt().
 * This function does NOT call AudioInterrupt() - that's handled
 * automatically during emulation via the 60Hz interrupt.
 */
extern "C" int sf2000_audio_get_samples(void) {
    if (!audio_open || !spu_enabled) {
        return 0;
    }
    return audio_buffer_samples;
}

/* v024: Legacy function - DEPRECATED in v027B!
 * In v027B, audio is triggered via VBL hook - don't call AudioInterrupt here. */
extern "C" int sf2000_audio_process(void) {
    /* v027B: Don't call AudioInterrupt() - VBL hook handles it */
    return audio_buffer_samples;
}

// v024: Get audio buffer pointer (does NOT trigger AudioInterrupt)
// Call sf2000_audio_process() first, then this to get the buffer
extern "C" int16_t* sf2000_audio_get_buffer(void) {
    return audio_buffer;
}

// v024: Clear audio buffer samples count (call after sending to libretro)
extern "C" void sf2000_audio_clear(void) {
    audio_buffer_samples = 0;
}

// Legacy callback - DEPRECATED, kept for compatibility
// Returns number of stereo sample pairs available
extern "C" int sf2000_audio_callback(int16_t **buffer_out) {
    if (!audio_open || !spu_enabled) {
        *buffer_out = NULL;
        return 0;
    }

    // v024: Don't call AudioInterrupt here - use sf2000_audio_process() instead
    // AudioInterrupt() calls Execute68k() which can cause re-entry crash

    *buffer_out = audio_buffer;
    int samples = audio_buffer_samples;
    audio_buffer_samples = 0;  // Reset for next frame
    return samples;
}

/*
 *  Initialization
 */

void AudioInit(void) {
    D(bug("AudioInit()\n"));

    // Set up supported audio formats
    // Use 22050 Hz, 16-bit stereo (standard Mac audio)
    audio_sample_rates.clear();
    audio_sample_rates.push_back(AUDIO_SAMPLE_RATE << 16);  // 16.16 fixed point

    audio_sample_sizes.clear();
    audio_sample_sizes.push_back(AUDIO_SAMPLE_SIZE);

    audio_channel_counts.clear();
    audio_channel_counts.push_back(AUDIO_CHANNELS);

    // Set initial audio status
    AudioStatus.sample_rate = AUDIO_SAMPLE_RATE << 16;
    AudioStatus.sample_size = AUDIO_SAMPLE_SIZE;
    AudioStatus.channels = AUDIO_CHANNELS;
    AudioStatus.mixer = 0;
    AudioStatus.num_sources = 0;

    // Number of frames per audio block
    // At 22050 Hz and 60 fps, we need ~367 samples per frame
    // v026: Match buffer size for proper timing
    audio_frames_per_block = AUDIO_BUFFER_SIZE;  // 512 samples

    // Component feature flags
    audio_component_flags =
        k16BitIn | kStereoIn |      // Input capabilities
        k16BitOut | kStereoOut |    // Output capabilities
        kRateConvert;               // Can convert sample rates

    // Clear audio buffer
    audio_buffer_samples = 0;
    memset(audio_buffer, 0, sizeof(audio_buffer));

    // Audio is now ready
    audio_open = true;
    AudioAvailable = true;

    D(bug("AudioInit: sample_rate=%d, sample_size=%d, channels=%d\n",
          AUDIO_SAMPLE_RATE, AUDIO_SAMPLE_SIZE, AUDIO_CHANNELS));
}

/*
 *  Deinitialization
 */

void AudioExit(void) {
    D(bug("AudioExit()\n"));
    audio_open = false;
    AudioAvailable = false;
    audio_buffer_samples = 0;
}

/*
 *  First source added, start audio stream
 */

void audio_enter_stream(void) {
    D(bug("audio_enter_stream()\n"));
    // Nothing to do - libretro handles streaming
}

/*
 *  Last source removed, stop audio stream
 */

void audio_exit_stream(void) {
    D(bug("audio_exit_stream()\n"));
    // Nothing to do - libretro handles streaming
}

/*
 *  MacOS audio interrupt, read next data block
 *  This is called to get audio samples from the Mac Sound Manager
 */

void AudioInterrupt(void) {
    D(bug("AudioInterrupt\n"));

    if (!audio_open || !spu_enabled) {
        return;
    }

    // Get data from Mac mixer
    if (AudioStatus.mixer && audio_data) {
        M68kRegisters r;
        r.a[0] = audio_data + adatStreamInfo;
        r.a[1] = AudioStatus.mixer;
        Execute68k(audio_data + adatGetSourceData, &r);
        D(bug(" GetSourceData() returns %08lx\n", r.d[0]));

        // Get stream info
        uint32 stream_info = ReadMacInt32(audio_data + adatStreamInfo);
        if (stream_info) {
            // Read audio data info from SoundComponentData struct
            int sample_count = ReadMacInt32(stream_info + scd_sampleCount);
            uint32 buffer_ptr = ReadMacInt32(stream_info + scd_buffer);
            int num_channels = ReadMacInt16(stream_info + scd_numChannels);
            int sample_size = ReadMacInt16(stream_info + scd_sampleSize);

            D(bug(" stream_info: samples=%d, buffer=0x%08x, channels=%d, size=%d\n",
                  sample_count, buffer_ptr, num_channels, sample_size));

            if (buffer_ptr && sample_count > 0) {
                // Calculate how many stereo samples to output
                int output_samples = sample_count;
                if (output_samples > AUDIO_BUFFER_SIZE) {
                    output_samples = AUDIO_BUFFER_SIZE;
                }

                // Convert Mac audio (big-endian) to libretro (little-endian)
                uint8 *src = Mac2HostAddr(buffer_ptr);

                if (sample_size == 16) {
                    // 16-bit signed big-endian to little-endian
                    int16_t *src16 = (int16_t *)src;
                    for (int i = 0; i < output_samples * num_channels; i++) {
                        audio_buffer[i] = swap16(src16[i]);
                    }
                } else if (sample_size == 8) {
                    // 8-bit unsigned to 16-bit signed
                    // Mac 8-bit audio is unsigned centered at 128
                    uint8 *src8 = src;
                    for (int i = 0; i < output_samples * num_channels; i++) {
                        int sample = (src8[i] - 128) * 256;
                        audio_buffer[i] = (int16_t)sample;
                    }
                }

                // If mono, duplicate to stereo
                if (num_channels == 1) {
                    // Work backwards to avoid overwriting
                    for (int i = output_samples - 1; i >= 0; i--) {
                        audio_buffer[i * 2 + 1] = audio_buffer[i];
                        audio_buffer[i * 2] = audio_buffer[i];
                    }
                    audio_buffer_samples = output_samples;
                } else {
                    audio_buffer_samples = output_samples;
                }

                D(bug(" Copied %d stereo samples to audio buffer\n", audio_buffer_samples));
            }
        }
    } else {
        WriteMacInt32(audio_data + adatStreamInfo, 0);
    }

    D(bug("AudioInterrupt done\n"));
}

/*
 *  Set audio volume (no-op for now, libretro handles volume)
 */

void audio_set_speaker_mute(bool mute) {
    // No-op
}

void audio_set_speaker_volume(uint32 vol) {
    // No-op
}

void audio_set_main_volume(uint32 vol) {
    // No-op
}

void audio_set_main_mute(bool mute) {
    // No-op
}

uint32 audio_get_speaker_volume(void) {
    return 0x00800080;  // Full volume (16.16 for left and right)
}

uint32 audio_get_main_volume(void) {
    return 0x00800080;
}

bool audio_get_main_mute(void) {
    return false;
}

bool audio_get_speaker_mute(void) {
    return false;
}

/*
 *  Set audio parameters
 */

bool audio_set_sample_rate(int index) {
    D(bug("audio_set_sample_rate(%d)\n", index));
    if (index >= 0 && index < (int)audio_sample_rates.size()) {
        AudioStatus.sample_rate = audio_sample_rates[index];
        return true;
    }
    return false;
}

bool audio_set_sample_size(int index) {
    D(bug("audio_set_sample_size(%d)\n", index));
    if (index >= 0 && index < (int)audio_sample_sizes.size()) {
        AudioStatus.sample_size = audio_sample_sizes[index];
        return true;
    }
    return false;
}

bool audio_set_channels(int index) {
    D(bug("audio_set_channels(%d)\n", index));
    if (index >= 0 && index < (int)audio_channel_counts.size()) {
        AudioStatus.channels = audio_channel_counts[index];
        return true;
    }
    return false;
}
