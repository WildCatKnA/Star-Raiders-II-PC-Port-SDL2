#include "spectrum.h"
#include <stdio.h>
#include <string.h>

#define CHIPS_IMPL
#include "z80.h"
#include "rom48.h"

#define TSTATES_PER_FRAME 69888
#define INT_HOLD_TSTATES 32
#define SCREEN_W 256
#define SCREEN_H 192

static uint8_t rd(void *user, uint16_t addr) {
    Spectrum *s = (Spectrum*)user;
    return s->mem[addr];
}
static void wr(void *user, uint16_t addr, uint8_t val) {
    Spectrum *s = (Spectrum*)user;
    /* Allow writes everywhere like a real 48K (ROM area writable in image only by us; but game may not need ROM writes) */
    s->mem[addr] = val;
}

static uint8_t in_port(void *user, uint16_t port) {
    Spectrum *s = (Spectrum*)user;
    /* Keyboard: ULA reads when A0 is low */
    if ((port & 0xFF) == 0xFE) {
        uint8_t hi = (port >> 8) & 0xFF;
        uint8_t v = 0x1F; /* bits 0-4 high = not pressed, bit 5-7 floating high */
        /* bits 6/7 floating: return 1s; bit 5 unused on 48k, return 1 */
        v |= 0xE0;
        for (int row = 0; row < 8; row++) {
            if ((hi & (1 << row)) == 0) {
                v &= s->key_rows[row]; /* pressed key pulls bit low */
            }
        }
        /* EAR bit 6: high */
        v |= (1 << 6);
        return v;
    }
    /* Kempston joystick */
    if ((port & 0x1F) == 0x1F) return s->kempston;
    /* Floating bus-ish default */
    return 0xFF;
}

static inline void spectrum_audio_push(Spectrum *s, uint8_t sample) {
    uint32_t next = (s->audio_wr + 1) % SPEC_AUDIO_BUF;
    if (next == s->audio_rd) {
        /* drop oldest sample */
        s->audio_rd = (s->audio_rd + 1) % SPEC_AUDIO_BUF;
    }
    s->audio_buf[s->audio_wr] = sample;
    s->audio_wr = next;
}

static void out_port(void *user, uint16_t port, uint8_t val) {
    Spectrum *s = (Spectrum*)user;
    if ((port & 0x01) == 0) { /* ULA port FE (any even port; simplify) */
        s->border = val & 0x07;
        s->speaker = (val >> 4) & 1;
    }
    /* Other ports ignored */
}

/* We keep a single global-ish cpu in a static for simplicity of chips z80.h API usage.
 * z80.h is header-only immediate-mode style: we tick with pins. */
static z80_t g_cpu;
static uint64_t g_pins;

void spectrum_init(Spectrum *s) {
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < 8; i++) s->key_rows[i] = 0xFF; /* all released, active-low */
    s->kempston = 0x00;
    s->border = 0;
    s->speaker = 0;
    s->tstates = 0;
    s->frame_tstates = 0;
    s->int_active = false;
    s->int_hold = 0;
    s->quit = false;
    s->audio_wr = 0;
    s->audio_rd = 0;
    s->audio_accum = 0;

    /* Load embedded 48K ROM by default (self-contained port). */
    spectrum_load_embedded_rom(s);

    memset(&g_cpu, 0, sizeof(g_cpu));
    g_pins = z80_init(&g_cpu);
}

bool spectrum_load_rom(Spectrum *s, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t n = fread(s->mem, 1, 0x4000, f);
    fclose(f);
    return n == 0x4000;
}

void spectrum_load_embedded_rom(Spectrum *s) {
    size_t n = rom48_len;
    if (n > 0x4000) n = 0x4000;
    memcpy(s->mem, rom48, n);
    if (n < 0x4000) memset(s->mem + n, 0xFF, 0x4000 - n);
}

void spectrum_load(Spectrum *s, uint16_t addr, const uint8_t *data, size_t len) {
    if ((size_t)addr + len > 65536) len = 65536 - addr;
    memcpy(&s->mem[addr], data, len);
}

bool spectrum_load_file(Spectrum *s, uint16_t addr, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || (long)addr + n > 65536) { fclose(f); return false; }
    fread(&s->mem[addr], 1, (size_t)n, f);
    fclose(f);
    return true;
}

void spectrum_reset_to(Spectrum *s, uint16_t pc, uint16_t sp) {
    (void)s;
    g_pins = z80_init(&g_cpu);
    /* Set PC/SP via prefetch-like trick: use z80_set_pc/sp if available? chips z80.h exposes struct fields. */
    g_cpu.pc = pc;
    g_cpu.sp = sp;
    /* AF, etc default zero from init; I is 0, IM0. Game sets IM2 itself (E9BF). */
    /* Force a prefetch so execution starts at pc */
    g_pins = z80_prefetch(&g_cpu, pc);
}

static void handle_bus(Spectrum *s) {
    if (g_pins & Z80_MREQ) {
        uint16_t addr = Z80_GET_ADDR(g_pins);
        if (g_pins & Z80_RD) {
            Z80_SET_DATA(g_pins, rd(s, addr));
        } else if (g_pins & Z80_WR) {
            wr(s, addr, Z80_GET_DATA(g_pins));
        }
    } else if (g_pins & Z80_IORQ) {
        uint16_t port = Z80_GET_ADDR(g_pins);
        if (g_pins & Z80_M1) {
            /* Interrupt acknowledge: IM2 vector.
             * For ZX Spectrum the data bus is typically 0xFF on ULA interrupt. */
            Z80_SET_DATA(g_pins, 0xFF);
        } else if (g_pins & Z80_RD) {
            Z80_SET_DATA(g_pins, in_port(s, port));
        } else if (g_pins & Z80_WR) {
            out_port(s, port, Z80_GET_DATA(g_pins));
        }
    }
}

void spectrum_frame(Spectrum *s) {
    uint32_t target = s->frame_tstates + TSTATES_PER_FRAME;
    /* Assert INT at frame start for 32 T-states */
    s->int_active = true;
    s->int_hold = INT_HOLD_TSTATES;
    g_pins |= Z80_INT;
    while (s->frame_tstates < target) {
        g_pins = z80_tick(&g_cpu, g_pins);
        handle_bus(s);
        s->frame_tstates++;
        s->tstates++;
        /* Audio: generate ~44100 Hz samples from beeper level */
        s->audio_accum += 44100;
        while (s->audio_accum >= 3500000) {
            s->audio_accum -= 3500000;
            spectrum_audio_push(s, s->speaker ? 0xD8 : 0x28);
        }
        if (s->int_active) {
            if (s->int_hold > 0) s->int_hold--;
            if (s->int_hold == 0) {
                s->int_active = false;
                g_pins &= ~Z80_INT;
            }
        }
    }
    s->frame_tstates -= TSTATES_PER_FRAME;
}

static const uint32_t zx_palette[16] = {
    0xFF000000, /* 0 black */
    0xFFCC0000, /* 1 blue (bright-ish in RGBA? we'll use standard-ish) */
    0xFF0000CC, /* 2 red */
    0xFFCC00CC, /* 3 magenta */
    0xFF00CC00, /* 4 green */
    0xFFCCCC00, /* 5 cyan */
    0xFF00CCCC, /* 6 yellow */
    0xFFCCCCCC, /* 7 white */
    0xFF000000, /* 8 bright black */
    0xFFFF0000, /* 9 bright blue */
    0xFF0000FF, /* 10 bright red */
    0xFFFF00FF, /* 11 bright magenta */
    0xFF00FF00, /* 12 bright green */
    0xFFFFFF00, /* 13 bright cyan */
    0xFF00FFFF, /* 14 bright yellow */
    0xFFFFFFFF  /* 15 bright white */
};
/* Note: palette above is ABGR-ish? We'll define carefully as 0xAABBGGRR for SDL texture in ARGB8888 on little endian.
 * SDL_PIXELFORMAT_ARGB8888 in memory on LE is BGRA bytes; easier use 0xAARRGGBB mapping via SDL_MapRGB logic. 
 * Instead use explicit ARGB8888 values as 0xAARRGGBB. */
static const uint32_t zx_argb[16] = {
    0xFF000000, 0xFF0000D7, 0xFFD70000, 0xFFD700D7,
    0xFF00D700, 0xFF00D7D7, 0xFFD7D700, 0xFFD7D7D7,
    0xFF000000, 0xFF0000FF, 0xFFFF0000, 0xFFFF00FF,
    0xFF00FF00, 0xFF00FFFF, 0xFFFFFF00, 0xFFFFFFFF
};

static inline uint16_t zx_screen_addr(int y, int x_byte) {
    /* y 0..191, x_byte 0..31 */
    return (uint16_t)(0x4000 | ((y & 0xC0) << 5) | ((y & 0x07) << 8) | ((y & 0x38) << 2) | x_byte);
}

static inline uint32_t spec_rgba_pack(unsigned r, unsigned g, unsigned b) {
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void spectrum_render_rgba(const Spectrum *s, uint32_t *pixels, int pitch_pixels, const SpecRenderOpts *opts) {
    (void)zx_palette;
    SpecRenderOpts def = { true, false, false, false };
    if (!opts) opts = &def;

    uint32_t src[SCREEN_H * SCREEN_W];
    uint8_t inkbits[SCREEN_H * SCREEN_W];
    for (int y = 0; y < SCREEN_H; y++) {
        for (int xbyte = 0; xbyte < 32; xbyte++) {
            uint8_t pix = s->mem[zx_screen_addr(y, xbyte)];
            uint8_t attr = s->mem[0x5800 + ((y / 8) * 32) + xbyte];
            int bright = (attr & 0x40) ? 8 : 0;
            uint32_t ink = zx_argb[bright + (attr & 0x07)];
            uint32_t paper = zx_argb[bright + ((attr >> 3) & 0x07)];
            if (attr & 0x80) {
                if (((s->tstates / (TSTATES_PER_FRAME * 16)) & 1) == 0) {
                    uint32_t t = ink; ink = paper; paper = t;
                }
            }
            for (int b = 7; b >= 0; b--) {
                int xx = xbyte * 8 + (7 - b);
                int on = (pix & (1 << b)) != 0;
                inkbits[y * SCREEN_W + xx] = (uint8_t)on;
                src[y * SCREEN_W + xx] = on ? ink : paper;
            }
        }
    }

    uint32_t stage1[SCREEN_H * SCREEN_W];
    memcpy(stage1, src, sizeof(src));
    if (opts->declash) {
        for (int y = 0; y < SCREEN_H; y++) {
            for (int x0 = 0; x0 < SCREEN_W; x0++) {
                if (inkbits[y * SCREEN_W + x0]) continue;
                uint32_t c = src[y * SCREEN_W + x0];
                unsigned r = ((c >> 16) & 0xFF) * 3, g = ((c >> 8) & 0xFF) * 3, bb = (c & 0xFF) * 3, w = 3;
                const int dx[4] = {-1,1,0,0}, dy[4] = {0,0,-1,1};
                for (int k=0;k<4;k++) {
                    int nx=x0+dx[k], ny=y+dy[k];
                    if(nx<0||nx>=SCREEN_W||ny<0||ny>=SCREEN_H) continue;
                    if (inkbits[ny*SCREEN_W+nx]) continue;
                    uint32_t nc=src[ny*SCREEN_W+nx];
                    r += (nc>>16)&0xFF; g += (nc>>8)&0xFF; bb += nc&0xFF; w++;
                }
                stage1[y*SCREEN_W+x0] = spec_rgba_pack(r/w,g/w,bb/w);
            }
        }
    }

    uint32_t stage2[SCREEN_H * SCREEN_W];
    if (opts->smooth) {
        for (int y = 0; y < SCREEN_H; y++) {
            for (int x0 = 0; x0 < SCREEN_W; x0++) {
                uint32_t c = stage1[y*SCREEN_W+x0];
                unsigned r=((c>>16)&0xFF)*8, g=((c>>8)&0xFF)*8, bb=(c&0xFF)*8, w=8;
                const int dx[4]={-1,1,0,0}, dy[4]={0,0,-1,1};
                for(int k=0;k<4;k++){
                    int nx=x0+dx[k], ny=y+dy[k];
                    if(nx<0||nx>=SCREEN_W||ny<0||ny>=SCREEN_H) continue;
                    uint32_t nc=stage1[ny*SCREEN_W+nx];
                    r += (nc>>16)&0xFF; g += (nc>>8)&0xFF; bb += nc&0xFF; w++;
                }
                stage2[y*SCREEN_W+x0]=spec_rgba_pack(r/w,g/w,bb/w);
            }
        }
    } else {
        memcpy(stage2, stage1, sizeof(stage1));
    }

    for (int y = 0; y < SCREEN_H; y++) {
        uint32_t *row = pixels + y * pitch_pixels;
        int scan_dark = opts->crt && (y & 1);
        for (int x0 = 0; x0 < SCREEN_W; x0++) {
            uint32_t c = stage2[y*SCREEN_W+x0];
            unsigned r=(c>>16)&0xFF, g=(c>>8)&0xFF, b=c&0xFF;
            if (opts->bloom) {
                unsigned br=0,bg=0,bbv=0,bw=0;
                for(int dy=-1;dy<=1;dy++){ int ny=y+dy; if(ny<0||ny>=SCREEN_H) continue;
                    for(int dx=-1;dx<=1;dx++){ int nx=x0+dx; if(nx<0||nx>=SCREEN_W) continue; if(dx==0&&dy==0) continue;
                        uint32_t nc=stage2[ny*SCREEN_W+nx]; unsigned nr=(nc>>16)&0xFF,ng=(nc>>8)&0xFF,nb=nc&0xFF;
                        unsigned lum=(nr*30+ng*59+nb*11)/100; if(lum>80){br+=nr;bg+=ng;bbv+=nb;bw++;}
                    }
                }
                if(bw){ r=(r*85 + (br/bw)*15)/100; g=(g*85 + (bg/bw)*15)/100; b=(b*85 + (bbv/bw)*15)/100; }
            }
            if (opts->crt) {
                /* Horizontal scanlines only (a bit brighter) + subtle vignette. */
                if (scan_dark) { r=r*84/100; g=g*84/100; b=b*84/100; }
                int dx=x0-128, dy=y-96;
                int dist=(dx*dx*100)/(128*128) + (dy*dy*100)/(96*96);
                int vig=100 - dist/12; if(vig<78) vig=78;
                r=r*vig/100; g=g*vig/100; b=b*vig/100;
            }
            row[x0]=spec_rgba_pack(r,g,b);
        }
    }
}

void spectrum_set_key(Spectrum *s, int row, int bit, bool pressed) {
    if (row < 0 || row > 7 || bit < 0 || bit > 4) return;
    if (pressed) s->key_rows[row] &= ~(1 << bit);
    else s->key_rows[row] |= (1 << bit);
}

void spectrum_set_kempston(Spectrum *s, uint8_t mask, bool pressed) {
    if (pressed) s->kempston |= mask;
    else s->kempston &= (uint8_t)~mask;
}

int spectrum_audio_read(Spectrum *s, uint8_t *dst, int max_samples) {
    int n = 0;
    while (n < max_samples && s->audio_rd != s->audio_wr) {
        dst[n++] = s->audio_buf[s->audio_rd];
        s->audio_rd = (s->audio_rd + 1) % SPEC_AUDIO_BUF;
    }
    /* If underrun, keep last level to avoid clicks */
    while (n < max_samples) {
        dst[n++] = s->speaker ? 0xD8 : 0x28;
    }
    return n;
}
