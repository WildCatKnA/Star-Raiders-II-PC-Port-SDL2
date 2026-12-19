#ifndef SPECTRUM_H
#define SPECTRUM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define SPEC_AUDIO_BUF 16384

typedef struct {
    uint8_t mem[65536];
    uint8_t key_rows[8]; /* active-low bits, 0x1F = no key pressed in low 5 bits */
    uint8_t kempston;    /* bit0 right,1 left,2 down,3 up,4 fire */
    uint8_t border;
    uint8_t speaker;
    uint32_t tstates;
    uint32_t frame_tstates;
    bool int_active;
    uint32_t int_hold;
    /* for host */
    bool quit;
    /* simple beeper audio ring buffer (8-bit unsigned samples) */
    uint8_t audio_buf[SPEC_AUDIO_BUF];
    volatile uint32_t audio_wr;
    volatile uint32_t audio_rd;
    uint32_t audio_accum;
} Spectrum;

void spectrum_init(Spectrum *s);
bool spectrum_load_rom(Spectrum *s, const char *path);
void spectrum_load_embedded_rom(Spectrum *s);
void spectrum_load(Spectrum *s, uint16_t addr, const uint8_t *data, size_t len);
bool spectrum_load_file(Spectrum *s, uint16_t addr, const char *path);
void spectrum_reset_to(Spectrum *s, uint16_t pc, uint16_t sp);
void spectrum_frame(Spectrum *s);
typedef struct {
    bool smooth;
    bool declash;
    bool crt;
    bool bloom;
} SpecRenderOpts;

void spectrum_render_rgba(const Spectrum *s, uint32_t *pixels, int pitch_pixels, const SpecRenderOpts *opts);
void spectrum_set_key(Spectrum *s, int row, int bit, bool pressed);
void spectrum_set_kempston(Spectrum *s, uint8_t mask, bool pressed);
int spectrum_audio_read(Spectrum *s, uint8_t *dst, int max_samples);

#endif
