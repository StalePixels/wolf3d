/* song: Wolf's AdLib music (IMF, ID_SD.C SDL_ALService) converted into a
 * stream of AY register changes for the player in main memory (mus.c),
 * in code bank BANK_LOAD.
 *
 * load_audio reads the offsets of the music chunks from AUDIOHED.WL1 and
 * maps AUDIOT.WL1. The music chunks are the last LASTMUSIC chunks of the
 * file (WL_DEF.H: NUMSNDCHUNKS = 3 * NUMSOUNDS + LASTMUSIC); the v1.4
 * shareware file has 288 chunks, so its music starts at chunk 261, not
 * at AUDIOWL1.H's STARTMUSIC (207). Without either file the game runs
 * with no music.
 *
 * load_song converts song mus_req. A song chunk is a word, the length of
 * its IMF data, then the data: commands of 4 bytes, an OPL2 register, its
 * value and the 700 Hz ticks to the next command. The data is read into
 * pages MUS_SRC_PAGE on, so a command never crosses a page. The
 * conversion runs the commands frame by frame (700 / 50 ticks a frame at
 * 50 Hz) and keeps the OPL2 state of each of the 9 channels:
 *
 * - Pitch: the carrier's frequency, F-number * 49716 Hz / 2^(20 - block)
 *   times its multiple (0x20 bits 3:0), as an AY tone period at 1.75 MHz.
 * - Level: the carrier's total level (0x40) and its envelope (attack,
 *   decay, sustain level, release from 0x60 and 0x80, sustained or not
 *   from 0x20 bit 5, rates scaled by the key as 0x20 bit 4 says), in
 *   steps of 3 dB, as an AY volume. In additive mode (0xC0 bit 0) the
 *   louder operator's total level counts.
 * - An instrument whose modulator, at strong level and high feedback,
 *   runs at 4 times the carrier's frequency or more has no pitch: it
 *   plays on the AY's noise, with a noise period from the modulator's
 *   frequency.
 *
 * OPL2 channel n plays on AY chip n % 3, channel n / 3. Each frame the
 * registers that differ from the last frame go into the stream (mus.c
 * gives its format), from page mus_cache[] of the song on, at most
 * MUS_SONG_PAGES pages. Songs stay converted in pages MUS_PAGE to
 * MUS_PAGE + MUS_PAGES - 1; when a song does not fit in the pages after
 * the last one, every song there is dropped and the new one is converted
 * again at the start.
 *
 * This code runs at 0xC000. It maps the IMF data in MMU0 and the stream
 * in MMU1, and puts back what they held.
 */
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <arch/zxn/esxdos.h>

#include "irq/irq.h"
#include "file/file.h"
#include "../wolf.h"

#define SRC             ((const uint8_t *)0x0000)
#define OUT             ((uint8_t *)0x2000)
#define IMF_HZ          700

#define ENV_MAX         8192    /* 96 dB in steps of 3/256 dB */
#define EG_OFF          0
#define EG_ATTACK       1
#define EG_DECAY        2
#define EG_SUSTAIN      3
#define EG_RELEASE      4

/* 2 * 1.75 MHz * 2^20 / (16 * 49716 Hz): an AY period is this over
   F-number << block times the multiple * 2. */
#define PERIOD_K        4613736UL

/* WORKAROUND(z88dk bank-array-integer-range): the plain form is the array
   under its own name; zsdcc takes the high byte of a bank array address as
   (_a)/256, which z80asm warns about. Each array is reached through a
   pointer of that name. */

/* The OPL2 envelope rates (YM3812 decay times of 39280 ms and attack
   times of 2826 ms for 96 dB at rate 4, halved each 4 rates), as
   envelope steps a 50 Hz frame. Rate index: 4 * rate + the key offset. */
static const uint16_t decay_step_a[64] = {
    0, 0, 0, 0, 4, 5, 6, 7,
    8, 10, 13, 15, 17, 21, 25, 29,
    33, 42, 50, 58, 67, 83, 100, 117,
    133, 167, 200, 234, 267, 334, 400, 467,
    534, 667, 801, 934, 1068, 1335, 1602, 1869,
    2136, 2669, 3203, 3737, 4271, 5339, 6407, 7475,
    8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192,
    8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192
};
static const uint16_t attack_step_a[64] = {
    0, 0, 0, 0, 58, 72, 87, 101,
    116, 145, 174, 203, 232, 290, 348, 406,
    464, 580, 696, 812, 928, 1160, 1391, 1623,
    1855, 2319, 2783, 3247, 3710, 4638, 5566, 6493,
    7421, 8192, 8192, 8192, 8192, 8192, 8192, 8192,
    8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192,
    8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192,
    8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192
};
static const uint16_t *decay_step = decay_step_a;
static const uint16_t *attack_step = attack_step_a;

/* The OPL2 frequency multiple (0x20 bits 3:0) times 2. */
static const uint8_t mult2_a[16] = {
    1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30
};
static const uint8_t *mult2 = mult2_a;

/* The modulator's operator offset of each channel; the carrier's is 3 more. */
static const uint8_t mod_slot_a[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
static const uint8_t *mod_slot = mod_slot_a;

static uint32_t mus_offs_a[LASTMUSIC + 1];
static uint32_t *mus_offs = mus_offs_a;
static uint8_t opl_a[256];
static uint8_t *opl = opl_a;
static uint8_t eg_a[9];
static uint8_t *eg = eg_a;
static uint16_t env_a[9];
static uint16_t *env = env_a;
static uint16_t period_a[9];
static uint16_t *period = period_a;
static uint8_t noise_a[9];              /* noise period, 0: a pitched instrument */
static uint8_t *noise = noise_a;
static uint8_t dirty_a[9];              /* pitch to work out again */
static uint8_t *dirty = dirty_a;
static uint8_t ay_a[3 * 16];
static uint8_t *ay = ay_a;
static uint8_t ay_old_a[3 * 16];
static uint8_t *ay_old = ay_old_a;

static uint8_t frame_ticks, frame_rest, frame_hz;
static uint8_t next_page;

static uint8_t out_page, out_last, out_full;
static uint16_t out_off;
static uint16_t out_waits;              /* frames since the last group */

void *load_audio(void)
{
    struct esx_stat st;
    uint8_t h, r;
    uint16_t n;
    uint8_t head[4 * (LASTMUSIC + 1)];

    sys_map();
    mus_ok = 0;
    h = esx_f_open("AUDIOHED.WL1", ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (h == 0xFF)
        return 0;
    n = 0;
    if (!esx_f_fstat(h, &st) && st.size >= sizeof head + 4) {
        esx_f_seek(h, st.size - sizeof head, ESX_SEEK_SET);
        n = esx_f_read(h, head, sizeof head);
    }
    esx_f_close(h);
    if (n != sizeof head)
        return 0;
    memcpy(mus_offs, head, sizeof head);

    h = esx_f_open("AUDIOT.WL1", ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (h == 0xFF)
        return 0;
    fmap_audio.progress = 0;
    r = sp_file_map_load(&fmap_audio, h, fmap_pages, 1, fmap_vga.first + fmap_vga.n);
    if (r)
        return 0;

    frame_hz = sp_video_is_60hz() ? 60 : 50;
    frame_ticks = IMF_HZ / frame_hz;
    frame_rest = IMF_HZ % frame_hz;
    next_page = MUS_PAGE;
    ZXN_WRITE_REG(0x08, ZXN_READ_REG(0x08) | 0x02);     /* TurboSound on */
    ZXN_WRITE_REG(0x09, ZXN_READ_REG(0x09) | 0xE0);     /* the three AYs mono */
    mus_ok = 1;
    return 0;
}

/* The stream: a unit of one or two bytes, never across a page. */
static void unit2(uint8_t a, uint8_t b, uint8_t two)
{
    if (out_full)
        return;
    if (out_off > 8189) {
        OUT[out_off] = 0x7E;
        if (out_page == out_last) {
            out_full = 1;
            return;
        }
        ZXN_WRITE_MMU1(++out_page);
        out_off = 0;
    }
    OUT[out_off++] = a;
    if (two)
        OUT[out_off++] = b;
}

static void flush_waits(void)
{
    uint8_t n;

    while (out_waits) {
        n = out_waits > 128 ? 128 : (uint8_t)out_waits;
        unit2(0x7F + n, 0, 0);
        out_waits -= n;
    }
}

static void key_on(uint8_t ch)
{
    uint8_t m = mod_slot[ch], c = m + 3, c0 = opl[0xC0 + ch];

    eg[ch] = EG_ATTACK;
    noise[ch] = !(c0 & 1) && ((c0 >> 1) & 7) >= 6 && (opl[0x40 + m] & 63) <= 8 &&
        mult2[opl[0x20 + m] & 15] >= 4 * mult2[opl[0x20 + c] & 15];
    dirty[ch] = 1;
}

static void opl_write(uint8_t reg, uint8_t val)
{
    uint8_t ch;

    if (reg >= 0xB0 && reg <= 0xB8) {
        ch = reg - 0xB0;
        if ((val ^ opl[reg]) & 0x20) {
            if (val & 0x20)
                key_on(ch);
            else if (eg[ch] != EG_OFF)
                eg[ch] = EG_RELEASE;
        }
        dirty[ch] = 1;
    } else if (reg >= 0xA0 && reg <= 0xA8) {
        dirty[reg - 0xA0] = 1;
    } else if (reg >= 0x20 && reg <= 0x35) {
        memset(dirty, 1, 9);
    }
    opl[reg] = val;
}

static uint16_t period_of(uint16_t fnum, uint8_t block, uint8_t m2)
{
    uint32_t x = ((uint32_t)fnum << block) * m2;
    uint32_t p;

    if (!x)
        return 0;
    p = (PERIOD_K + (x >> 1)) / x;
    return p > 4095 ? 4095 : (uint16_t)p;
}

/* The envelope step of a frame for rate (4 bits) and key offset kof. The
   tables are for 50 Hz frames; a 60 Hz frame is 5/6 of one. */
static uint16_t step(const uint16_t *table, uint8_t rate, uint8_t kof)
{
    uint16_t t;

    if (!rate)
        return 0;
    rate = rate * 4 + kof;
    t = table[rate > 63 ? 63 : rate];
    if (frame_hz == 60)
        t -= t / 6;
    return t;
}

/* One frame of channel ch: pitch, envelope, AY registers. */
static void channel(uint8_t ch)
{
    uint8_t m = mod_slot[ch], c = m + 3;
    uint8_t b0 = opl[0xB0 + ch], block = (b0 >> 2) & 7, kof, rate, tl, vol;
    uint8_t chip = ch % 3, voice = ch / 3;
    uint16_t fnum = opl[0xA0 + ch] | ((uint16_t)(b0 & 3) << 8), sl, t;
    uint8_t *a = ay + chip * 16;

    if (dirty[ch]) {
        dirty[ch] = 0;
        period[ch] = period_of(fnum, block, mult2[opl[0x20 + c] & 15]);
        if (noise[ch]) {
            t = period_of(fnum, block, mult2[opl[0x20 + m] & 15]);
            noise[ch] = t > 31 ? 31 : t ? (uint8_t)t : 1;
        }
    }

    kof = (block << 1) | (uint8_t)(fnum >> 9);
    if (!(opl[0x20 + c] & 0x10))
        kof >>= 2;
    switch (eg[ch]) {
    case EG_ATTACK:
        t = step(attack_step, opl[0x60 + c] >> 4, kof);
        if (env[ch] <= t) {
            env[ch] = 0;
            eg[ch] = EG_DECAY;
        } else {
            env[ch] -= t;
        }
        break;
    case EG_DECAY:
        t = step(decay_step, opl[0x60 + c] & 15, kof);
        rate = opl[0x80 + c] >> 4;
        sl = rate == 15 ? 7936 : (uint16_t)rate << 8;
        env[ch] += t;
        if (env[ch] >= sl) {
            env[ch] = sl;
            eg[ch] = (opl[0x20 + c] & 0x20) ? EG_SUSTAIN : EG_RELEASE;
        }
        break;
    case EG_SUSTAIN:
        if (!(opl[0x20 + c] & 0x20))
            eg[ch] = EG_RELEASE;
        break;
    case EG_RELEASE:
        t = step(decay_step, opl[0x80 + c] & 15, kof);
        if (env[ch] >= ENV_MAX - t) {
            env[ch] = ENV_MAX;
            eg[ch] = EG_OFF;
        } else {
            env[ch] += t;
        }
        break;
    }

    vol = 0;
    if (eg[ch] != EG_OFF && fnum) {
        tl = opl[0x40 + c] & 63;
        if ((opl[0xC0 + ch] & 1) && (opl[0x40 + m] & 63) < tl)
            tl = opl[0x40 + m] & 63;
        t = ((uint16_t)tl << 6) + env[ch];
        if (t < 15 * 256)
            vol = 15 - (uint8_t)(t >> 8);
    }
    a[8 + voice] = vol;
    if (noise[ch]) {
        a[7] &= ~(0x08 << voice);
        if (vol)
            a[6] = noise[ch];
    } else {
        a[7] &= ~(0x01 << voice);
        a[voice * 2] = (uint8_t)period[ch];
        a[voice * 2 + 1] = (uint8_t)(period[ch] >> 8);
    }
}

/* Converts song mus_req into pages from next_page on. Returns its size in
   bytes, or 0 when it has no music or does not fit. */
static uint16_t convert(uint16_t cmds)
{
    uint32_t imf_time = 0, frame_end = 0;
    uint16_t ci = 0;
    uint8_t ch, chip, r, sel, group, first = 1, rest = 0;
    const uint8_t *p = SRC;
    uint16_t delay;

    memset(opl, 0, 256);
    memset(eg, EG_OFF, 9);
    for (ch = 0; ch < 9; ++ch)
        env[ch] = ENV_MAX;
    memset(noise, 0, 9);
    memset(dirty, 1, 9);
    memset(ay, 0, 3 * 16);

    out_page = next_page;
    out_last = next_page + MUS_SONG_PAGES - 1;
    if (out_last > MUS_PAGE + MUS_PAGES - 1)
        out_last = MUS_PAGE + MUS_PAGES - 1;
    out_full = 0;
    out_off = 0;
    out_waits = 0;
    ZXN_WRITE_MMU0(MUS_SRC_PAGE);
    ZXN_WRITE_MMU1(out_page);

    while (ci < cmds || frame_end < imf_time) {
        frame_end += frame_ticks;
        rest += frame_rest;
        if (rest >= frame_hz) {
            rest -= frame_hz;
            ++frame_end;
        }
        while (ci < cmds && imf_time < frame_end) {
            if (!(ci & 2047)) {
                ZXN_WRITE_MMU0(MUS_SRC_PAGE + (ci >> 11));
                p = SRC;
            }
            if (!(ci & 255))
                ui_progress(ci, cmds);
            opl_write(p[0], p[1]);
            delay = p[2] | ((uint16_t)p[3] << 8);
            imf_time += delay;
            p += 4;
            ++ci;
        }
        for (chip = 0; chip < 3; ++chip)
            ay[chip * 16 + 7] = 0x3F;
        for (ch = 0; ch < 9; ++ch)
            channel(ch);

        group = 0;
        for (chip = 0; chip < 3; ++chip) {
            sel = 0;
            for (r = 0; r < 11; ++r) {
                if (!first && ay[chip * 16 + r] == ay_old[chip * 16 + r])
                    continue;
                if (!group) {
                    flush_waits();
                    group = 1;
                }
                if (!sel) {
                    unit2(0x10 + chip, 0, 0);
                    sel = 1;
                }
                unit2(r, ay[chip * 16 + r], 1);
                ay_old[chip * 16 + r] = ay[chip * 16 + r];
            }
        }
        first = 0;
        ++out_waits;
        if (out_full)
            return 0;
    }
    flush_waits();
    unit2(0x7F, 0, 0);
    if (out_full)
        return 0;
    ui_progress(cmds, cmds);
    return (uint16_t)(out_page - next_page) * 8192 + out_off;
}

/* Every converted song is dropped; the next goes at the start. */
static void drop_all(void)
{
    memset(mus_cache, 0, LASTMUSIC);
    next_page = MUS_PAGE;
}

void *load_song(void)
{
    uint8_t s = mus_req, old0, old1, i;
    uint32_t off, len32;
    uint16_t len, done, n, size = 0;

    if (!mus_ok || s >= LASTMUSIC || mus_cache[s])
        return 0;
    off = mus_offs[s];
    len32 = mus_offs[s + 1] - off;
    old0 = ZXN_READ_REG(0x50);
    old1 = ZXN_READ_REG(0x51);
    sys_map();
    ui_step(UI_STEP_MUSIC);

    len = 0;
    if (len32 >= 6)
        sp_file_map_read(&fmap_audio, off, &len, 2);
    len &= 0xFFFC;
    if (len < 4 || len > len32 - 2 || len > MUS_SRC_PAGES * 8192U)
        goto out;
    for (done = 0, i = 0; done < len; done += n, ++i) {
        n = len - done > 8192 ? 8192 : len - done;
        if (sp_file_map_read_page(&fmap_audio, off + 2 + done, MUS_SRC_PAGE + i, 0, n))
            goto out;
    }

    if (next_page == MUS_PAGE + MUS_PAGES)
        drop_all();
    size = convert(len >> 2);
    if (!size && next_page + MUS_SONG_PAGES > MUS_PAGE + MUS_PAGES) {
        drop_all();
        size = convert(len >> 2);
    }
    if (size) {
        mus_cache[s] = next_page;
        next_page = out_page + 1;
    }
out:
    if (!size)
        mus_cache[s] = MUS_NONE;
    ZXN_WRITE_MMU0(old0);
    ZXN_WRITE_MMU1(old1);
    return 0;
}
