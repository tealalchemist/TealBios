// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// OSDAUDIO is part of the TealBios menu, not the original BIOS. It loads the
// OSDSOUND bank into SPU2 memory and plays the intro, ambience and menu sounds
// that OSDSYS requests over SIF commands.

#include <common/compiler.h>
#include <ipc/osd_audio.h>
#include <iop/ioman/ioman.h>
#include <iop/irx/module.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/hw/mmio.h>

#include <iop/shared/status_service.h>

struct iop_module_identity _irx_id =
{
    .name = "OSDAUDIO",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

enum
{
    BANK_CAPACITY = 96 * 1024,
    BANK_MAGIC = 0x31414254, // "TBA1", written by tools/bake_menu_audio.py
    BANK_RATE_MINIMUM = 8000,
    BANK_RATE_MAXIMUM = 48000,
    BANK_NOTE_LIMIT_MS = 30000,
    MIDI_NOTE_MAXIMUM = 127,
    SPU_ADPCM_BLOCK_SIZE = 16,
    SPU_PITCH_MAXIMUM = 0x3fff,
    SPU_VOLUME_MAXIMUM = 0x7fff,
    FADE_LIMIT_FRAMES = 600,
    SAMPLE_LIMIT = 8,
    VOICE_LIMIT = 8,
    MENU_VOICE = VOICE_LIMIT,
    AMBIENCE_VOICE = MENU_VOICE + 2,
    CHIME_VOICE = AMBIENCE_VOICE + 1,
    CHIME_VOICE_COUNT = 8,
    AMBIENCE_VOICES = ((1u << (CHIME_VOICE_COUNT + 1)) - 1) << AMBIENCE_VOICE,
    MENU_VOICES = (3u << MENU_VOICE) | AMBIENCE_VOICES,
    AMBIENCE_SAMPLE = 1,
    CHIME_SAMPLE = 2,
    BRIGHT_MENU_SAMPLE = 3,
    SPU_RAM_START = 0x4000, // SPU2 word address
    SPU_BASE = 0xbf900000,
    CORE = 0x400,
    DRY_LEFT = CORE + 0x188,
    WET_LEFT = CORE + 0x18c,
    DRY_RIGHT = CORE + 0x190,
    WET_RIGHT = CORE + 0x194,
    MIX = CORE + 0x198,
    ATTR = CORE + 0x19a,
    KEY_ON = CORE + 0x1a0,
    KEY_OFF = CORE + 0x1a4,
    TRANSFER_ADDRESS = CORE + 0x1a8,
    TRANSFER_DATA = CORE + 0x1ac,
    MASTER_LEFT = 0x788,
    MASTER_RIGHT = 0x78a,

    // Values written while the OSD plays. The MIX and ATTR bits are
    // undocumented in the references used here.
    MIX_BITS_10_11 = 0x0c00,
    ATTR_BIT_14 = 0x4000,
    MASTER_VOLUME = 0x3fff,
};

// Registers saved before the OSD plays and restored after. A register at +2
// holds voices 16-23, or for TRANSFER_ADDRESS the low half.
enum saved_register
{
    SAVED_DRY_LEFT,
    SAVED_DRY_RIGHT,
    SAVED_WET_LEFT,
    SAVED_WET_RIGHT,
    SAVED_MIX,
    SAVED_ATTR,
    SAVED_MASTER_LEFT,
    SAVED_MASTER_RIGHT,
    SAVED_TRANSFER_ADDRESS,
    SAVED_TRANSFER_ADDRESS_LOW,
    SAVED_DRY_LEFT_HIGH,
    SAVED_DRY_RIGHT_HIGH,
    SAVED_WET_LEFT_HIGH,
    SAVED_WET_RIGHT_HIGH,
    SAVED_REGISTER_COUNT,
};

struct bank_header
{
    u32 magic;
    u32 rate;
    u32 sample_count;
    u32 note_count;
};

struct bank_sample
{
    u32 offset;
    u32 length;
    u32 loop;
    u8 root;
    u8 role;
    u16 gain;
};

struct bank_note
{
    u32 start_ms;
    u32 end_ms;
    u8 sample;
    u8 pitch;
    u8 reserved[6];
};

STATIC_ASSERT(sizeof(struct bank_sample) == 16, "sample record size");
STATIC_ASSERT(sizeof(struct bank_note) == 16, "note record size");

static union
{
    struct bank_header header;
    u32 words[BANK_CAPACITY / 4];
    u8 bytes[BANK_CAPACITY];
} bank;
static const struct bank_sample *samples;
static const struct bank_note *notes;
static u16 pitches[VOICE_LIMIT];
static u16 started;
static u16 released;
static u32 stop_frame;
static u32 fade_end;
static u32 fade_duration;
static bool playing;
static u32 move_voice;
static const struct bank_sample *menu_sample;
static const struct bank_sample *bright_menu_sample;
static const struct bank_sample *ambience_sample;
static const struct bank_sample *chime_sample;
static bool ambience_playing;
static u32 chime_voice;

static const u16 saved_registers[SAVED_REGISTER_COUNT] =
{
    [SAVED_DRY_LEFT] = DRY_LEFT,
    [SAVED_DRY_RIGHT] = DRY_RIGHT,
    [SAVED_WET_LEFT] = WET_LEFT,
    [SAVED_WET_RIGHT] = WET_RIGHT,
    [SAVED_MIX] = MIX,
    [SAVED_ATTR] = ATTR,
    [SAVED_MASTER_LEFT] = MASTER_LEFT,
    [SAVED_MASTER_RIGHT] = MASTER_RIGHT,
    [SAVED_TRANSFER_ADDRESS] = TRANSFER_ADDRESS,
    [SAVED_TRANSFER_ADDRESS_LOW] = TRANSFER_ADDRESS + 2,
    [SAVED_DRY_LEFT_HIGH] = DRY_LEFT + 2,
    [SAVED_DRY_RIGHT_HIGH] = DRY_RIGHT + 2,
    [SAVED_WET_LEFT_HIGH] = WET_LEFT + 2,
    [SAVED_WET_RIGHT_HIGH] = WET_RIGHT + 2,
};
static u16 saved_values[SAVED_REGISTER_COUNT];

static u16 pitch_for(u32 rate, int semitones)
{
    static const u16 ratios[] =
    {
        4096, 4340, 4598, 4871, 5161, 5468, 5793, 6137, 6502, 6889, 7298, 7732,
    };

    int octave = semitones / 12;
    int index = semitones % 12;

    if (index < 0)
    {
        index += 12;
        --octave;
    }

    u32 pitch = (rate * ratios[index] + 24000) / 48000;

    if (octave >= 0)
    {
        pitch <<= octave;
    }
    else
    {
        pitch >>= -octave;
    }

    if (pitch == 0 || pitch > SPU_PITCH_MAXIMUM)
    {
        return 0;
    }

    return pitch;
}

static bool load_bank()
{
    const int fd = iop_open("rom0:OSDSOUND", IOP_OPEN_READ_ONLY, 0);

    if (fd < 0)
    {
        return false;
    }

    u32 size = 0;

    while (size < BANK_CAPACITY)
    {
        const int read = iop_read(fd, bank.bytes + size, BANK_CAPACITY - size);

        if (read <= 0)
        {
            break;
        }

        size += read;
    }

    iop_close(fd);

    const struct bank_header *header = &bank.header;
    const bool rate_valid = header->rate >= BANK_RATE_MINIMUM && header->rate <= BANK_RATE_MAXIMUM;
    const bool counts_valid = header->sample_count != 0 && header->sample_count <= SAMPLE_LIMIT
                              && header->note_count <= VOICE_LIMIT;

    if (size < sizeof(*header) || header->magic != BANK_MAGIC || !rate_valid || !counts_valid)
    {
        return false;
    }

    const u32 records_end = sizeof(*header) + (header->sample_count + header->note_count) * 16;

    if (size < records_end || (size & 15) != 0)
    {
        return false;
    }

    samples = (const void *)(bank.bytes + sizeof(*header));
    notes = (const void *)(samples + header->sample_count);

    for (u32 index = 0; index < header->sample_count; ++index)
    {
        const struct bank_sample *sample = &samples[index];
        const bool offset_valid = sample->offset >= records_end && sample->offset <= size;
        const bool length_valid = sample->length != 0 && sample->length <= size - sample->offset;
        const bool aligned = ((sample->offset | sample->length | sample->loop) % SPU_ADPCM_BLOCK_SIZE) == 0;
        const bool tuning_valid = sample->root <= MIDI_NOTE_MAXIMUM && sample->gain <= SPU_VOLUME_MAXIMUM;
        const bool sample_valid = offset_valid && length_valid && sample->loop <= sample->length && aligned
                                  && tuning_valid;

        if (!sample_valid)
        {
            return false;
        }

        if (sample->role == AMBIENCE_SAMPLE && sample->loop == sample->length)
        {
            ambience_sample = sample;
        }
        else if (sample->role == CHIME_SAMPLE && sample->loop == sample->length)
        {
            chime_sample = sample;
        }
        else if (sample->role == BRIGHT_MENU_SAMPLE && sample->loop == sample->length)
        {
            bright_menu_sample = sample;
        }
        else if (sample->role == 0 && sample->loop == sample->length && menu_sample == nullptr)
        {
            menu_sample = sample;
        }
    }

    for (u32 index = 0; index < header->note_count; ++index)
    {
        const struct bank_note *note = &notes[index];
        const bool timing_valid = note->end_ms > note->start_ms && note->end_ms <= BANK_NOTE_LIMIT_MS;

        if (note->sample >= header->sample_count || note->pitch > MIDI_NOTE_MAXIMUM || !timing_valid)
        {
            return false;
        }

        const u16 pitch = pitch_for(header->rate, (int)note->pitch - samples[note->sample].root);

        if (pitch == 0)
        {
            return false;
        }

        pitches[index] = pitch;
    }

    return true;
}

static void write_address(u32 reg, u32 address)
{
    iop_mmio_write16(SPU_BASE + reg, address >> 16);
    iop_mmio_write16(SPU_BASE + reg + 2, address);
}

static void prepare_spu()
{
    for (u32 index = 0; index < SAVED_REGISTER_COUNT; ++index)
    {
        saved_values[index] = iop_mmio_read16(SPU_BASE + saved_registers[index]);
    }

    const u32 voices = ((1u << bank.header.note_count) - 1) | MENU_VOICES;
    iop_mmio_write16(SPU_BASE + DRY_LEFT, saved_values[SAVED_DRY_LEFT] | voices);
    iop_mmio_write16(SPU_BASE + DRY_RIGHT, saved_values[SAVED_DRY_RIGHT] | voices);
    iop_mmio_write16(SPU_BASE + WET_LEFT, saved_values[SAVED_WET_LEFT] & ~voices);
    iop_mmio_write16(SPU_BASE + WET_RIGHT, saved_values[SAVED_WET_RIGHT] & ~voices);
    iop_mmio_write16(SPU_BASE + DRY_LEFT + 2, saved_values[SAVED_DRY_LEFT_HIGH] | (voices >> 16));
    iop_mmio_write16(SPU_BASE + DRY_RIGHT + 2, saved_values[SAVED_DRY_RIGHT_HIGH] | (voices >> 16));
    iop_mmio_write16(SPU_BASE + WET_LEFT + 2, saved_values[SAVED_WET_LEFT_HIGH] & ~(voices >> 16));
    iop_mmio_write16(SPU_BASE + WET_RIGHT + 2, saved_values[SAVED_WET_RIGHT_HIGH] & ~(voices >> 16));
    iop_mmio_write16(SPU_BASE + MIX, saved_values[SAVED_MIX] | MIX_BITS_10_11);
    iop_mmio_write16(SPU_BASE + ATTR, ATTR_BIT_14);
    iop_mmio_write16(SPU_BASE + MASTER_LEFT, MASTER_VOLUME);
    iop_mmio_write16(SPU_BASE + MASTER_RIGHT, MASTER_VOLUME);

    playing = true;
}

static void upload_samples()
{
    for (u32 index = 0; index < bank.header.sample_count; ++index)
    {
        const struct bank_sample *sample = &samples[index];
        write_address(TRANSFER_ADDRESS, SPU_RAM_START + sample->offset / 2);

        for (u32 offset = sample->offset; offset < sample->offset + sample->length; offset += 2)
        {
            const u16 word = bank.bytes[offset] | (u16)bank.bytes[offset + 1] << 8;
            iop_mmio_write16(SPU_BASE + TRANSFER_DATA, word);
        }
    }
}

static void stop_spu()
{
    if (!playing)
    {
        return;
    }

    iop_mmio_write16(SPU_BASE + KEY_OFF, started | MENU_VOICES);
    iop_mmio_write16(SPU_BASE + KEY_OFF + 2, MENU_VOICES >> 16);

    for (u32 index = 0; index < bank.header.note_count; ++index)
    {
        iop_mmio_write16(SPU_BASE + CORE + index * 16, 0);
        iop_mmio_write16(SPU_BASE + CORE + index * 16 + 2, 0);
    }

    for (u32 index = 0; index < SAVED_REGISTER_COUNT; ++index)
    {
        iop_mmio_write16(SPU_BASE + saved_registers[index], saved_values[index]);
    }

    playing = false;
    ambience_playing = false;
    started = 0;
    released = 0;
}

static u32 frame_at(u32 milliseconds)
{
    // NTSC advances 60,000/1,001 frames per second.
    return (milliseconds * 60 + 1000) / 1001;
}

static u32 advance(u32 frame)
{
    u16 key_on = 0;
    u16 key_off = 0;
    u32 next_frame = stop_frame;
    u32 gain_scale = 65536;

    if (fade_duration != 0)
    {
        // A quadratic taper leaves the last part of the transition nearly silent.
        const u32 remaining = (fade_end - frame) * 256 / fade_duration;
        gain_scale = remaining * remaining;
        const u32 fade_update = frame + 2;
        next_frame = fade_end;

        if (fade_update < fade_end)
        {
            next_frame = fade_update;
        }
    }

    for (u32 index = 0; index < bank.header.note_count; ++index)
    {
        const struct bank_note *note = &notes[index];
        const u16 voice = 1u << index;
        const u32 start = frame_at(note->start_ms);
        const u32 end = frame_at(note->end_ms);

        if (fade_duration != 0 || !(started & voice))
        {
            const u32 base = CORE + index * 16;
            const u16 gain = (samples[note->sample].gain * gain_scale) >> 17;
            iop_mmio_write16(SPU_BASE + base, gain);
            iop_mmio_write16(SPU_BASE + base + 2, gain);
        }

        if (frame >= end)
        {
            if ((started & voice) && !(released & voice))
            {
                key_off |= voice;
            }
        }
        else if (frame < start)
        {
            if (start < next_frame)
            {
                next_frame = start;
            }
        }
        else
        {
            if (!(started & voice))
            {
                const struct bank_sample *sample = &samples[note->sample];
                const u32 base = CORE + index * 16;
                const u32 address = CORE + 0x1c0 + index * 12;
                iop_mmio_write16(SPU_BASE + base + 4, pitches[index]);
                iop_mmio_write16(SPU_BASE + base + 6, 0x20ff);
                iop_mmio_write16(SPU_BASE + base + 8, 0x000e);
                write_address(address, SPU_RAM_START + sample->offset / 2);
                write_address(address + 4, SPU_RAM_START + (sample->offset + sample->loop) / 2);
                key_on |= voice;
            }

            if (end < next_frame)
            {
                next_frame = end;
            }
        }
    }

    if (key_on)
    {
        iop_mmio_write16(SPU_BASE + KEY_ON, key_on);
        started |= key_on;
    }

    if (key_off)
    {
        iop_mmio_write16(SPU_BASE + KEY_OFF, key_off);
        released |= key_off;
    }

    return next_frame + 1;
}

static void receive_menu_sound(void *packet, MAYBE_UNUSED void *argument)
{
    const struct iop_sif_command_header *command = packet;

    static const struct
    {
        int semitones;
        u32 level;
    } sounds[] =
    {
        {
            .semitones = 5,
            .level = 100,
        },
        {
            .semitones = 7,
            .level = 85,
        },
        {
            .semitones = 12,
            .level = 105,
        },
        {
            .semitones = -4,
            .level = 64,
        },
    };

    if (command->option >= ARRAY_SIZE(sounds))
    {
        return;
    }

    const bool bright = command->option != OSD_SOUND_BACK && bright_menu_sample != nullptr;
    const struct bank_sample *sample = menu_sample;

    if (bright)
    {
        sample = bright_menu_sample;
    }

    if (sample == nullptr)
    {
        return;
    }

    if (!playing)
    {
        prepare_spu();
    }

    const u32 index = MENU_VOICE + move_voice;
    move_voice ^= 1;
    const u32 voice = CORE + index * 16;
    const u32 address = CORE + 0x1c0 + index * 12;
    const u16 gain = sample->gain * sounds[command->option].level / 200;
    iop_mmio_write16(SPU_BASE + voice, gain);
    iop_mmio_write16(SPU_BASE + voice + 2, gain);
    int semitones = sounds[command->option].semitones;

    if (bright)
    {
        semitones -= 5;
    }

    iop_mmio_write16(SPU_BASE + voice + 4, pitch_for(bank.header.rate, semitones));
    iop_mmio_write16(SPU_BASE + voice + 6, 0x00ff);
    iop_mmio_write16(SPU_BASE + voice + 8, 0);
    write_address(address, SPU_RAM_START + sample->offset / 2);
    iop_mmio_write16(SPU_BASE + KEY_ON, 1u << index);
}

static void receive_ambience(void *packet, MAYBE_UNUSED void *argument)
{
    const struct iop_sif_command_header *command = packet;
    const bool chime = (command->option & OSD_AUDIO_AMBIENCE_CHIME) != 0;
    const u32 level = command->option & OSD_AUDIO_AMBIENCE_LEVEL_MASK;
    const u32 pitch_index = (command->option >> OSD_AUDIO_CHIME_PITCH_SHIFT) & OSD_AUDIO_CHIME_PITCH_MASK;
    static const int chime_pitches[] = {-11, -9, -8, -6, -5, -3, -2, 0};
    const struct bank_sample *sample = ambience_sample;

    if (chime)
    {
        sample = chime_sample;
    }

    if (level > 256)
    {
        return;
    }

    if (level == 0)
    {
        if (ambience_playing)
        {
            for (u32 index = AMBIENCE_VOICE; index < CHIME_VOICE + CHIME_VOICE_COUNT; ++index)
            {
                iop_mmio_write16(SPU_BASE + CORE + index * 16, 0);
                iop_mmio_write16(SPU_BASE + CORE + index * 16 + 2, 0);
            }

            iop_mmio_write16(SPU_BASE + KEY_OFF, (u16)AMBIENCE_VOICES);
            iop_mmio_write16(SPU_BASE + KEY_OFF + 2, AMBIENCE_VOICES >> 16);
            ambience_playing = false;
        }

        return;
    }

    if (sample == nullptr)
    {
        return;
    }

    if (!playing)
    {
        prepare_spu();
    }

    static const u8 chime_pan[CHIME_VOICE_COUNT][2] =
    {
        {8, 2}, {4, 8}, {8, 6}, {1, 8}, {6, 8}, {8, 1}, {3, 8}, {8, 4},
    };

    const u16 gain = sample->gain * level / 512;
    u32 index = AMBIENCE_VOICE;
    u16 left = gain * 3 / 4;
    u16 right = gain;
    int semitones = -19;
    u16 adsr2 = 0x00ff;

    if (chime)
    {
        index = CHIME_VOICE + chime_voice;
        left = gain * chime_pan[chime_voice][0] / 8;
        right = gain * chime_pan[chime_voice][1] / 8;
        semitones = chime_pitches[pitch_index];
        adsr2 = 0x34ff;
        chime_voice = (chime_voice + 1) % CHIME_VOICE_COUNT;
    }

    const u32 voice = CORE + index * 16;
    iop_mmio_write16(SPU_BASE + voice, left);
    iop_mmio_write16(SPU_BASE + voice + 2, right);
    const u32 address = CORE + 0x1c0 + index * 12;
    iop_mmio_write16(SPU_BASE + voice + 4, pitch_for(bank.header.rate, semitones));
    iop_mmio_write16(SPU_BASE + voice + 6, adsr2);
    iop_mmio_write16(SPU_BASE + voice + 8, 0);
    write_address(address, SPU_RAM_START + sample->offset / 2);
    iop_mmio_write16(SPU_BASE + KEY_ON + 2 * (index / 16), 1u << (index % 16));
    ambience_playing = true;
}

static u32 control_audio(int function, const u32 *words, u32 size)
{
    if (size != sizeof(u32))
    {
        return 0;
    }

    const u32 request = words[0];
    const u32 frame = request & 0xffff;

    if (function == OSD_AUDIO_FADE)
    {
        const u32 duration = request >> 16;

        if (duration == 0 || duration > FADE_LIMIT_FRAMES)
        {
            return 0;
        }

        fade_duration = duration;
        fade_end = frame + duration;

        if (fade_end < stop_frame)
        {
            stop_frame = fade_end;
        }
    }

    if (function == OSD_AUDIO_STOP || frame >= stop_frame)
    {
        stop_spu();
        return OSD_AUDIO_DONE;
    }

    if ((function != OSD_AUDIO_ADVANCE && function != OSD_AUDIO_FADE) || !playing)
    {
        return 0;
    }

    return advance(frame);
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (!load_bank())
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    for (u32 index = 0; index < bank.header.note_count; ++index)
    {
        const u32 end = frame_at(notes[index].end_ms);

        if (end > stop_frame)
        {
            stop_frame = end;
        }
    }

    if (stop_frame != 0)
    {
        stop_frame += 60;
    }

    if (!osd_status_start(OSD_AUDIO_SERVICE, 0, nullptr, control_audio))
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    prepare_spu();
    upload_samples();
    iop_sif_add_command_handler(OSD_AUDIO_AMBIENCE_COMMAND, receive_ambience, nullptr);
    iop_sif_add_command_handler(OSD_AUDIO_MENU_COMMAND, receive_menu_sound, nullptr);
    return IOP_MODULE_RESIDENT;
}
