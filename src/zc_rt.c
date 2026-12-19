#include "zc_rt.h"
#include <stdlib.h>
#include <stdio.h>
#include "rom48.h"
#include "game_data.h"

static const uint32_t zx_argb[16] = {
    0xFF000000, 0xFF0000D7, 0xFFD70000, 0xFFD700D7,
    0xFF00D700, 0xFF00D7D7, 0xFFD7D700, 0xFFD7D7D7,
    0xFF000000, 0xFF0000FF, 0xFFFF0000, 0xFFFF00FF,
    0xFF00FF00, 0xFF00FFFF, 0xFFFFFF00, 0xFFFFFFFF
};

static inline uint16_t screen_addr(int y, int xbyte) {
    return (uint16_t)(0x4000 | ((y & 0xC0) << 5) | ((y & 0x07) << 8) |
                      ((y & 0x38) << 2) | xbyte);
}

void zc_init(ZCpu *x) {
    memset(x, 0, sizeof(*x));
    /* Same power-on state as the Z80 core used by the classic port
     * (see z80_init() in src/z80.h). */
    x->A = x->F = x->B = x->C = x->D = x->E = x->H = x->L = 0xFF;
    x->A2 = x->F2 = x->B2 = x->C2 = x->D2 = x->E2 = x->H2 = x->L2 = 0xFF;
    for (int i = 0; i < 8; i++) x->key_rows[i] = 0xFF;
    x->IX = x->IY = x->SP = 0xFFFF;
    x->border = 0;
    x->speaker = 0;
    memcpy(x->mem, rom48, rom48_len > 0x4000 ? 0x4000 : rom48_len);
    zc_load_game(x);
    x->PC = 0x7530;
    x->SP = 0x752F;
    x->IFF1 = x->IFF2 = false;
    x->EI_DELAY = false;
    x->IM = 0;
    x->HALTED = false;
    x->I = 0;
    x->R = 0;
    x->int_line = false;
    /* Classic starts its frame counter at 1 because z80_prefetch() consumes
     * one T-state before the main loop. Keep the same offset so frame carry,
     * INT timing and instruction boundaries line up. */
    x->tstates_frame = 1;
    x->frames = 0;
    x->audio_wr = x->audio_rd = 0;
    x->audio_accum = 0;
}

void zc_load_game(ZCpu *x) {
    memcpy(x->mem + 0x7530, game_sr03, game_sr03_len);
    memcpy(x->mem + 0xF100, game_sr02, game_sr02_len);
    x->mem[0x5C48] = 0;
}

void zc_set_key(ZCpu *x, int row, int bit, bool pressed) {
    if (row < 0 || row > 7 || bit < 0 || bit > 4) return;
    if (pressed) x->key_rows[row] &= (uint8_t)~(1 << bit);
    else x->key_rows[row] |= (uint8_t)(1 << bit);
}

void zc_set_kempston(ZCpu *x, uint8_t mask, bool pressed) {
    if (pressed) x->kempston |= mask;
    else x->kempston &= (uint8_t)~mask;
}

void zc_frame(ZCpu *x) {
    x->frames++;
    /* Keep tstate carry from previous frame (instruction overshoot), like the
     * classic port's frame_tstates -= 69888. */
    if (x->tstates_frame >= ZC_TSTATES_PER_FRAME)
        x->tstates_frame -= ZC_TSTATES_PER_FRAME;
    else
        x->tstates_frame = 0;
    x->int_line = true; /* ULA asserts INT at the start of every frame */
    while (x->tstates_frame < ZC_TSTATES_PER_FRAME) {
        uint32_t before = x->tstates_frame;
        zc_step(x);
        /* INT is held active for 32 T-states from frame start. */
        if (x->int_line && x->tstates_frame >= 32) x->int_line = false;
        /* Audio: advance by actual T-states elapsed by this instruction. */
        uint32_t elapsed = x->tstates_frame - before;
        x->audio_accum += 44100u * elapsed;
        while (x->audio_accum >= 3500000u) {
            x->audio_accum -= 3500000u;
            zc_audio_push(x);
        }
    }
    /* carry (tstates_frame - ZC_TSTATES_PER_FRAME) is kept for next frame */
}

int zc_audio_read(ZCpu *x, uint8_t *dst, int max_samples) {
    int n = 0;
    while (n < max_samples && x->audio_rd != x->audio_wr) {
        dst[n++] = x->audio_buf[x->audio_rd];
        x->audio_rd = (x->audio_rd + 1) % ZC_AUDIO_BUF;
    }
    while (n < max_samples) dst[n++] = x->speaker ? 0xD8 : 0x28;
    return n;
}

static inline uint32_t rgba_pack(unsigned r, unsigned g, unsigned b) {
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void zc_render_rgba(const ZCpu *x, uint32_t *pixels, int pitch_pixels, const ZcRenderOpts *opts) {
    ZcRenderOpts def = { true, false, false, false };
    if (!opts) opts = &def;

    uint32_t src[192 * 256];
    uint8_t inkbits[192 * 256];
    for (int y = 0; y < 192; y++) {
        for (int xb = 0; xb < 32; xb++) {
            uint8_t pix = x->mem[screen_addr(y, xb)];
            uint8_t attr = x->mem[0x5800 + (y / 8) * 32 + xb];
            int bright = (attr & 0x40) ? 8 : 0;
            uint32_t ink = zx_argb[bright + (attr & 7)];
            uint32_t paper = zx_argb[bright + ((attr >> 3) & 7)];
            if (attr & 0x80 && ((x->frames / 16) & 1)) {
                uint32_t t = ink; ink = paper; paper = t;
            }
            for (int b = 7; b >= 0; b--) {
                int xx = xb * 8 + (7 - b);
                int on = (pix & (1 << b)) != 0;
                inkbits[y * 256 + xx] = (uint8_t)on;
                src[y * 256 + xx] = on ? ink : paper;
            }
        }
    }

    /* Optional de-clash: soften 8x8 attribute paper blocks only. */
    uint32_t stage1[192 * 256];
    memcpy(stage1, src, sizeof(src));
    if (opts->declash) {
        for (int y = 0; y < 192; y++) {
            for (int x0 = 0; x0 < 256; x0++) {
                if (inkbits[y * 256 + x0]) continue;
                uint32_t c = src[y * 256 + x0];
                unsigned r = ((c >> 16) & 0xFF) * 3, g = ((c >> 8) & 0xFF) * 3, bb = (c & 0xFF) * 3, w = 3;
                const int dx[4] = {-1, 1, 0, 0};
                const int dy[4] = {0, 0, -1, 1};
                for (int k = 0; k < 4; k++) {
                    int nx = x0 + dx[k], ny = y + dy[k];
                    if (nx < 0 || nx >= 256 || ny < 0 || ny >= 192) continue;
                    if (inkbits[ny * 256 + nx]) continue;
                    uint32_t nc = src[ny * 256 + nx];
                    r += (nc >> 16) & 0xFF; g += (nc >> 8) & 0xFF; bb += nc & 0xFF; w++;
                }
                stage1[y * 256 + x0] = rgba_pack(r / w, g / w, bb / w);
            }
        }
    }

    /* Optional mild smoothing (keeps more sharpness than before). */
    uint32_t stage2[192 * 256];
    if (opts->smooth) {
        for (int y = 0; y < 192; y++) {
            for (int x0 = 0; x0 < 256; x0++) {
                uint32_t c = stage1[y * 256 + x0];
                unsigned r = ((c >> 16) & 0xFF) * 8, g = ((c >> 8) & 0xFF) * 8, bb = (c & 0xFF) * 8, w = 8;
                const int dx[4] = {-1, 1, 0, 0};
                const int dy[4] = {0, 0, -1, 1};
                for (int k = 0; k < 4; k++) {
                    int nx = x0 + dx[k], ny = y + dy[k];
                    if (nx < 0 || nx >= 256 || ny < 0 || ny >= 192) continue;
                    uint32_t nc = stage1[ny * 256 + nx];
                    r += (nc >> 16) & 0xFF; g += (nc >> 8) & 0xFF; bb += nc & 0xFF; w++;
                }
                stage2[y * 256 + x0] = rgba_pack(r / w, g / w, bb / w);
            }
        }
    } else {
        memcpy(stage2, stage1, sizeof(stage1));
    }

    /* Output with optional CRT/bloom effects. */
    for (int y = 0; y < 192; y++) {
        uint32_t *row = pixels + y * pitch_pixels;
        int scan_dark = opts->crt && (y & 1);
        for (int x0 = 0; x0 < 256; x0++) {
            uint32_t c = stage2[y * 256 + x0];
            unsigned r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = (c & 0xFF);

            if (opts->bloom) {
                /* Small glow from bright neighbours (cheap). */
                unsigned br = 0, bg = 0, bbv = 0, bw = 0;
                for (int dy = -1; dy <= 1; dy++) {
                    int ny = y + dy; if (ny < 0 || ny >= 192) continue;
                    for (int dx = -1; dx <= 1; dx++) {
                        int nx = x0 + dx; if (nx < 0 || nx >= 256) continue;
                        if (dx == 0 && dy == 0) continue;
                        uint32_t nc = stage2[ny * 256 + nx];
                        unsigned nr = (nc >> 16) & 0xFF, ng = (nc >> 8) & 0xFF, nb = nc & 0xFF;
                        unsigned lum = (nr * 30 + ng * 59 + nb * 11) / 100;
                        if (lum > 80) { br += nr; bg += ng; bbv += nb; bw++; }
                    }
                }
                if (bw) {
                    r = (r * 85 + (br / bw) * 15) / 100;
                    g = (g * 85 + (bg / bw) * 15) / 100;
                    b = (b * 85 + (bbv / bw) * 15) / 100;
                }
            }

            if (opts->crt) {
                /* Horizontal scanlines only (a bit brighter) + subtle vignette. */
                if (scan_dark) { r = (r * 84) / 100; g = (g * 84) / 100; b = (b * 84) / 100; }
                int dx = x0 - 128; int dy = y - 96;
                int dist = (dx * dx * 100) / (128 * 128) + (dy * dy * 100) / (96 * 96);
                int vig = 100 - dist / 12; if (vig < 78) vig = 78;
                r = (r * vig) / 100; g = (g * vig) / 100; b = (b * vig) / 100;
            }

            row[x0] = rgba_pack(r, g, b);
        }
    }
}
