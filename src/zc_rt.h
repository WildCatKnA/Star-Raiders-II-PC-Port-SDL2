#ifndef SRII_ZC_RT_H
#define SRII_ZC_RT_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* Runtime support for src/zc_generated.c: a machine-translated (instruction
 * for instruction) C version of the original Z80 program. There is no Z80
 * interpreter core here -- the generated file contains one C label per
 * original instruction address.
 */

#define ZC_CF (1u << 0)
#define ZC_NF (1u << 1)
#define ZC_VF (1u << 2)
#define ZC_PF ZC_VF
#define ZC_XF (1u << 3)
#define ZC_HF (1u << 4)
#define ZC_YF (1u << 5)
#define ZC_ZF (1u << 6)
#define ZC_SF (1u << 7)

#define ZC_AUDIO_BUF 16384
#define ZC_TSTATES_PER_FRAME 69888

typedef struct {
    uint8_t A, F, B, C, D, E, H, L;
    uint8_t A2, F2, B2, C2, D2, E2, H2, L2;
    uint8_t I, R;
    bool IFF1, IFF2;
    uint8_t EI_DELAY;
    uint8_t IM;
    bool HALTED;
    uint16_t IX, IY, SP, PC;

    bool int_line;
    uint32_t tstates_frame;
    uint32_t frames;

    uint8_t mem[65536];
    uint8_t key_rows[8];
    uint8_t kempston;
    uint8_t border;
    uint8_t speaker;

    uint8_t audio_buf[ZC_AUDIO_BUF];
    volatile uint32_t audio_wr, audio_rd;
    uint32_t audio_accum;
} ZCpu;

#define BC16   ((uint16_t)((x->B << 8) | x->C))
#define SET_BC(v)  do { uint16_t _v = (uint16_t)(v); x->B = (uint8_t)(_v >> 8); x->C = (uint8_t)_v; } while (0)
#define DE16   ((uint16_t)((x->D << 8) | x->E))
#define SET_DE(v)  do { uint16_t _v = (uint16_t)(v); x->D = (uint8_t)(_v >> 8); x->E = (uint8_t)_v; } while (0)
#define HL16   ((uint16_t)((x->H << 8) | x->L))
#define SET_HL(v)  do { uint16_t _v = (uint16_t)(v); x->H = (uint8_t)(_v >> 8); x->L = (uint8_t)_v; } while (0)

static const uint8_t zc_szp_flags[256] = {
0x44,0x00,0x00,0x04,0x00,0x04,0x04,0x00,0x08,0x0c,0x0c,0x08,0x0c,0x08,0x08,0x0c,
  0x00,0x04,0x04,0x00,0x04,0x00,0x00,0x04,0x0c,0x08,0x08,0x0c,0x08,0x0c,0x0c,0x08,
  0x20,0x24,0x24,0x20,0x24,0x20,0x20,0x24,0x2c,0x28,0x28,0x2c,0x28,0x2c,0x2c,0x28,
  0x24,0x20,0x20,0x24,0x20,0x24,0x24,0x20,0x28,0x2c,0x2c,0x28,0x2c,0x28,0x28,0x2c,
  0x00,0x04,0x04,0x00,0x04,0x00,0x00,0x04,0x0c,0x08,0x08,0x0c,0x08,0x0c,0x0c,0x08,
  0x04,0x00,0x00,0x04,0x00,0x04,0x04,0x00,0x08,0x0c,0x0c,0x08,0x0c,0x08,0x08,0x0c,
  0x24,0x20,0x20,0x24,0x20,0x24,0x24,0x20,0x28,0x2c,0x2c,0x28,0x2c,0x28,0x28,0x2c,
  0x20,0x24,0x24,0x20,0x24,0x20,0x20,0x24,0x2c,0x28,0x28,0x2c,0x28,0x2c,0x2c,0x28,
  0x80,0x84,0x84,0x80,0x84,0x80,0x80,0x84,0x8c,0x88,0x88,0x8c,0x88,0x8c,0x8c,0x88,
  0x84,0x80,0x80,0x84,0x80,0x84,0x84,0x80,0x88,0x8c,0x8c,0x88,0x8c,0x88,0x88,0x8c,
  0xa4,0xa0,0xa0,0xa4,0xa0,0xa4,0xa4,0xa0,0xa8,0xac,0xac,0xa8,0xac,0xa8,0xa8,0xac,
  0xa0,0xa4,0xa4,0xa0,0xa4,0xa0,0xa0,0xa4,0xac,0xa8,0xa8,0xac,0xa8,0xac,0xac,0xa8,
  0x84,0x80,0x80,0x84,0x80,0x84,0x84,0x80,0x88,0x8c,0x8c,0x88,0x8c,0x88,0x88,0x8c,
  0x80,0x84,0x84,0x80,0x84,0x80,0x80,0x84,0x8c,0x88,0x88,0x8c,0x88,0x8c,0x8c,0x88,
  0xa0,0xa4,0xa4,0xa0,0xa4,0xa0,0xa0,0xa4,0xac,0xa8,0xa8,0xac,0xa8,0xac,0xac,0xa8,
  0xa4,0xa0,0xa0,0xa4,0xa0,0xa4,0xa4,0xa0,0xa8,0xac,0xac,0xa8,0xac,0xa8,0xa8,0xac,
};

static inline uint8_t zc_sz(uint8_t v) { return v ? (v & ZC_SF) : ZC_ZF; }

static inline uint8_t zc_rd(ZCpu *x, uint16_t a) { return x->mem[a]; }
static inline void zc_wr(ZCpu *x, uint16_t a, uint8_t v) { x->mem[a] = v; }
static inline uint16_t zc_rd16(ZCpu *x, uint16_t a) {
    return (uint16_t)(zc_rd(x, a) | ((uint16_t)zc_rd(x, (uint16_t)(a + 1)) << 8));
}
static inline void zc_wr16(ZCpu *x, uint16_t a, uint16_t v) {
    zc_wr(x, a, (uint8_t)v);
    zc_wr(x, (uint16_t)(a + 1), (uint8_t)(v >> 8));
}
static inline void zc_push16(ZCpu *x, uint16_t v) {
    x->SP = (uint16_t)(x->SP - 2);
    zc_wr16(x, x->SP, v);
}
static inline uint16_t zc_pop16(ZCpu *x) {
    uint16_t v = zc_rd16(x, x->SP);
    x->SP = (uint16_t)(x->SP + 2);
    return v;
}

static inline uint8_t zc_in(ZCpu *x, uint16_t port) {
    if ((port & 0xFF) == 0xFE) {
        uint8_t hi = (uint8_t)(port >> 8);
        uint8_t v = 0x1F | 0xE0;
        for (int r = 0; r < 8; r++) if ((hi & (1 << r)) == 0) v &= x->key_rows[r];
        return (uint8_t)(v | (1 << 6));
    }
    if ((port & 0x1F) == 0x1F) return x->kempston;
    return 0xFF;
}
static inline void zc_out(ZCpu *x, uint16_t port, uint8_t v) {
    if ((port & 1) == 0) {
        x->border = v & 7;
        x->speaker = (v >> 4) & 1;
    }
}
static inline uint8_t zc_in_flags(ZCpu *x, uint8_t v) {
    x->F = (uint8_t)((x->F & ZC_CF) | zc_szp_flags[v]);
    return v;
}

/* r = 0..7, pref = 0/0xDD/0xFD, disp = signed displacement for indexed ops. */
static inline uint8_t zc_r8(ZCpu *x, int r, int pref, int disp) {
    switch (r) {
        case 0: return x->B;
        case 1: return x->C;
        case 2: return x->D;
        case 3: return x->E;
        case 4: return pref == 0xDD ? (uint8_t)(x->IX >> 8) : (pref == 0xFD ? (uint8_t)(x->IY >> 8) : x->H);
        case 5: return pref == 0xDD ? (uint8_t)x->IX : (pref == 0xFD ? (uint8_t)x->IY : x->L);
        case 6: {
            uint16_t a = pref == 0xDD ? (uint16_t)(x->IX + disp)
                       : pref == 0xFD ? (uint16_t)(x->IY + disp) : HL16;
            return zc_rd(x, a);
        }
        default: return x->A;
    }
}
static inline void zc_w8(ZCpu *x, int r, int pref, int disp, uint8_t v) {
    switch (r) {
        case 0: x->B = v; break;
        case 1: x->C = v; break;
        case 2: x->D = v; break;
        case 3: x->E = v; break;
        case 4:
            if (pref == 0xDD) x->IX = (uint16_t)((x->IX & 0x00FF) | ((uint16_t)v << 8));
            else if (pref == 0xFD) x->IY = (uint16_t)((x->IY & 0x00FF) | ((uint16_t)v << 8));
            else x->H = v;
            break;
        case 5:
            if (pref == 0xDD) x->IX = (uint16_t)((x->IX & 0xFF00) | v);
            else if (pref == 0xFD) x->IY = (uint16_t)((x->IY & 0xFF00) | v);
            else x->L = v;
            break;
        case 6: {
            uint16_t a = pref == 0xDD ? (uint16_t)(x->IX + disp)
                       : pref == 0xFD ? (uint16_t)(x->IY + disp) : HL16;
            zc_wr(x, a, v);
            break;
        }
        default: x->A = v; break;
    }
}
static inline uint16_t zc_r16(ZCpu *x, int rp, int pref) {
    switch (rp) {
        case 0: return BC16;
        case 1: return DE16;
        case 2: return pref == 0xDD ? x->IX : (pref == 0xFD ? x->IY : HL16);
        default: return x->SP;
    }
}
static inline void zc_w16(ZCpu *x, int rp, int pref, uint16_t v) {
    switch (rp) {
        case 0: SET_BC(v); break;
        case 1: SET_DE(v); break;
        case 2:
            if (pref == 0xDD) x->IX = v;
            else if (pref == 0xFD) x->IY = v;
            else SET_HL(v);
            break;
        default: x->SP = v; break;
    }
}

static inline bool zc_cc(ZCpu *x, int n) {
    switch (n) {
        case 0: return !(x->F & ZC_ZF);
        case 1: return !!(x->F & ZC_ZF);
        case 2: return !(x->F & ZC_CF);
        case 3: return !!(x->F & ZC_CF);
        case 4: return !(x->F & ZC_PF);
        case 5: return !!(x->F & ZC_PF);
        case 6: return !(x->F & ZC_SF);
        default: return !!(x->F & ZC_SF);
    }
}

/* 8-bit ALU (same flag formulas as the Z80 core used by the classic port). */
static inline uint8_t zc_add_flags(uint8_t acc, uint8_t val, uint32_t res) {
    return zc_sz((uint8_t)res) | (res & (ZC_YF | ZC_XF)) | ((res >> 8) & ZC_CF) |
           ((acc ^ val ^ res) & ZC_HF) | ((((val ^ acc ^ 0x80) & (val ^ res)) >> 5) & ZC_VF);
}
static inline uint8_t zc_sub_flags(uint8_t acc, uint8_t val, uint32_t res) {
    return ZC_NF | zc_sz((uint8_t)res) | (res & (ZC_YF | ZC_XF)) | ((res >> 8) & ZC_CF) |
           ((acc ^ val ^ res) & ZC_HF) | ((((val ^ acc) & (res ^ acc)) >> 5) & ZC_VF);
}
static inline uint8_t zc_cp_flags(uint8_t acc, uint8_t val, uint32_t res) {
    return ZC_NF | zc_sz((uint8_t)res) | (val & (ZC_YF | ZC_XF)) | ((res >> 8) & ZC_CF) |
           ((acc ^ val ^ res) & ZC_HF) | ((((val ^ acc) & (res ^ acc)) >> 5) & ZC_VF);
}
static inline void zc_add8(ZCpu *x, uint8_t v) { uint32_t r = x->A + v; x->F = zc_add_flags(x->A, v, r); x->A = (uint8_t)r; }
static inline void zc_adc8(ZCpu *x, uint8_t v) { uint32_t r = x->A + v + (x->F & ZC_CF); x->F = zc_add_flags(x->A, v, r); x->A = (uint8_t)r; }
static inline void zc_sub8(ZCpu *x, uint8_t v) { uint32_t r = (uint32_t)((int)x->A - (int)v); x->F = zc_sub_flags(x->A, v, r); x->A = (uint8_t)r; }
static inline void zc_sbc8(ZCpu *x, uint8_t v) { uint32_t r = (uint32_t)((int)x->A - (int)v - (x->F & ZC_CF)); x->F = zc_sub_flags(x->A, v, r); x->A = (uint8_t)r; }
static inline void zc_and8(ZCpu *x, uint8_t v) { x->A &= v; x->F = zc_szp_flags[x->A] | ZC_HF; }
static inline void zc_xor8(ZCpu *x, uint8_t v) { x->A ^= v; x->F = zc_szp_flags[x->A]; }
static inline void zc_or8(ZCpu *x, uint8_t v) { x->A |= v; x->F = zc_szp_flags[x->A]; }
static inline void zc_cp8(ZCpu *x, uint8_t v) { uint32_t r = (uint32_t)((int)x->A - (int)v); x->F = zc_cp_flags(x->A, v, r); }
static inline void zc_neg8(ZCpu *x) { uint32_t r = (uint32_t)(0 - (int)x->A); x->F = zc_sub_flags(0, x->A, r); x->A = (uint8_t)r; }
static inline void zc_alu(ZCpu *x, int op, uint8_t v) {
    switch (op) {
        case 0: zc_add8(x, v); break;
        case 1: zc_adc8(x, v); break;
        case 2: zc_sub8(x, v); break;
        case 3: zc_sbc8(x, v); break;
        case 4: zc_and8(x, v); break;
        case 5: zc_xor8(x, v); break;
        case 6: zc_or8(x, v); break;
        default: zc_cp8(x, v); break;
    }
}

static inline uint8_t zc_inc8(ZCpu *x, uint8_t v) {
    uint8_t r = (uint8_t)(v + 1);
    uint8_t f = zc_sz(r) | (r & (ZC_XF | ZC_YF)) | ((r ^ v) & ZC_HF);
    if (r == 0x80) f |= ZC_VF;
    x->F = (uint8_t)(f | (x->F & ZC_CF));
    return r;
}
static inline uint8_t zc_dec8(ZCpu *x, uint8_t v) {
    uint8_t r = (uint8_t)(v - 1);
    uint8_t f = ZC_NF | zc_sz(r) | (r & (ZC_XF | ZC_YF)) | ((r ^ v) & ZC_HF);
    if (r == 0x7F) f |= ZC_VF;
    x->F = (uint8_t)(f | (x->F & ZC_CF));
    return r;
}
static inline void zc_daa(ZCpu *x) {
    uint8_t r = x->A;
    if (x->F & ZC_NF) {
        if (((x->A & 0xF) > 9) || (x->F & ZC_HF)) r = (uint8_t)(r - 6);
        if ((x->A > 0x99) || (x->F & ZC_CF)) r = (uint8_t)(r - 0x60);
    } else {
        if (((x->A & 0xF) > 9) || (x->F & ZC_HF)) r = (uint8_t)(r + 6);
        if ((x->A > 0x99) || (x->F & ZC_CF)) r = (uint8_t)(r + 0x60);
    }
    x->F &= ZC_CF | ZC_NF;
    if (x->A > 0x99) x->F |= ZC_CF;
    x->F |= (x->A ^ r) & ZC_HF;
    x->F |= zc_szp_flags[r];
    x->A = r;
}
static inline void zc_cpl(ZCpu *x) { x->A ^= 0xFF; x->F = (x->F & (ZC_SF | ZC_ZF | ZC_PF | ZC_CF)) | ZC_HF | ZC_NF | (x->A & (ZC_YF | ZC_XF)); }
static inline void zc_scf(ZCpu *x) { x->F = (x->F & (ZC_SF | ZC_ZF | ZC_PF | ZC_CF)) | ZC_CF | (x->A & (ZC_YF | ZC_XF)); }
static inline void zc_ccf(ZCpu *x) { x->F = ((x->F & (ZC_SF | ZC_ZF | ZC_PF | ZC_CF)) | ((x->F & ZC_CF) << 4) | (x->A & (ZC_YF | ZC_XF))) ^ ZC_CF; }

static inline void zc_rlca(ZCpu *x) { uint8_t r = (uint8_t)((x->A << 1) | (x->A >> 7)); x->F = ((x->A >> 7) & ZC_CF) | (x->F & (ZC_SF | ZC_ZF | ZC_PF)) | (r & (ZC_YF | ZC_XF)); x->A = r; }
static inline void zc_rrca(ZCpu *x) { uint8_t r = (uint8_t)((x->A >> 1) | (x->A << 7)); x->F = (x->A & ZC_CF) | (x->F & (ZC_SF | ZC_ZF | ZC_PF)) | (r & (ZC_YF | ZC_XF)); x->A = r; }
static inline void zc_rla(ZCpu *x) { uint8_t r = (uint8_t)((x->A << 1) | (x->F & ZC_CF)); x->F = ((x->A >> 7) & ZC_CF) | (x->F & (ZC_SF | ZC_ZF | ZC_PF)) | (r & (ZC_YF | ZC_XF)); x->A = r; }
static inline void zc_rra(ZCpu *x) { uint8_t r = (uint8_t)((x->A >> 1) | ((x->F & ZC_CF) << 7)); x->F = (x->A & ZC_CF) | (x->F & (ZC_SF | ZC_ZF | ZC_PF)) | (r & (ZC_YF | ZC_XF)); x->A = r; }

static inline uint8_t zc_shift(ZCpu *x, int op, uint8_t v) {
    switch (op) {
        case 0: { uint8_t r = (uint8_t)((v << 1) | (v >> 7)); x->F = zc_szp_flags[r] | ((v >> 7) & ZC_CF); return r; }
        case 1: { uint8_t r = (uint8_t)((v >> 1) | (v << 7)); x->F = zc_szp_flags[r] | (v & ZC_CF); return r; }
        case 2: { uint8_t r = (uint8_t)((v << 1) | (x->F & ZC_CF)); x->F = zc_szp_flags[r] | ((v >> 7) & ZC_CF); return r; }
        case 3: { uint8_t r = (uint8_t)((v >> 1) | ((x->F & ZC_CF) << 7)); x->F = zc_szp_flags[r] | (v & ZC_CF); return r; }
        case 4: { uint8_t r = (uint8_t)(v << 1); x->F = zc_szp_flags[r] | ((v >> 7) & ZC_CF); return r; }
        case 5: { uint8_t r = (uint8_t)((v >> 1) | (v & 0x80)); x->F = zc_szp_flags[r] | (v & ZC_CF); return r; }
        case 6: { uint8_t r = (uint8_t)((v << 1) | 1); x->F = zc_szp_flags[r] | ((v >> 7) & ZC_CF); return r; }
        default: { uint8_t r = (uint8_t)(v >> 1); x->F = zc_szp_flags[r] | (v & ZC_CF); return r; }
    }
    return v;
}
static inline void zc_bit(ZCpu *x, uint8_t v, int b) {
    uint8_t f = (uint8_t)((x->F & ZC_CF) | ZC_HF | (v & (ZC_SF | ZC_YF | ZC_XF)));
    if (!(v & (1 << b))) f |= ZC_ZF | ZC_PF;
    x->F = f;
}

static inline void zc_add16_hl(ZCpu *x, uint16_t v) {
    uint16_t acc = HL16;
    uint32_t r = acc + v;
    SET_HL(r);
    x->F = (uint8_t)((x->F & (ZC_SF | ZC_ZF | ZC_VF)) |
           (((acc ^ r ^ v) >> 8) & ZC_HF) | ((r >> 16) & ZC_CF) |
           ((r >> 8) & (ZC_YF | ZC_XF)));
}
static inline void zc_add16_idx(ZCpu *x, uint16_t idx, uint16_t v, bool is_ix) {
    uint32_t r = idx + v;
    uint16_t res = (uint16_t)r;
    if (is_ix) x->IX = res; else x->IY = res;
    x->F = (uint8_t)((x->F & (ZC_SF | ZC_ZF | ZC_VF)) |
           (((idx ^ r ^ v) >> 8) & ZC_HF) | ((r >> 16) & ZC_CF) |
           ((r >> 8) & (ZC_YF | ZC_XF)));
}
static inline void zc_adc16(ZCpu *x, uint16_t v) {
    uint16_t acc = HL16;
    uint32_t r = acc + v + (x->F & ZC_CF);
    SET_HL(r);
    x->F = (uint8_t)((((v ^ acc ^ 0x8000) & (v ^ r) & 0x8000) >> 13) |
           (((acc ^ r ^ v) >> 8) & ZC_HF) | ((r >> 16) & ZC_CF) |
           ((r >> 8) & (ZC_SF | ZC_YF | ZC_XF)) | ((r & 0xFFFF) ? 0 : ZC_ZF));
}
static inline void zc_sbc16(ZCpu *x, uint16_t v) {
    uint16_t acc = HL16;
    uint32_t r = acc - v - (x->F & ZC_CF);
    SET_HL(r);
    x->F = (uint8_t)(ZC_NF | (((v ^ acc) & (acc ^ r) & 0x8000) >> 13) |
           (((acc ^ r ^ v) >> 8) & ZC_HF) | ((r >> 16) & ZC_CF) |
           ((r >> 8) & (ZC_SF | ZC_YF | ZC_XF)) | ((r & 0xFFFF) ? 0 : ZC_ZF));
}
static inline void zc_ex_de_hl(ZCpu *x) { uint16_t t = DE16; SET_DE(HL16); SET_HL(t); }
static inline void zc_ex_sp_hl(ZCpu *x) {
    uint8_t l = zc_rd(x, x->SP), h = zc_rd(x, (uint16_t)(x->SP + 1));
    zc_wr(x, x->SP, x->L); zc_wr(x, (uint16_t)(x->SP + 1), x->H);
    x->L = l; x->H = h;
}

static inline uint8_t zc_rrd(ZCpu *x, uint8_t v) {
    uint8_t l = x->A & 0x0F;
    x->A = (uint8_t)((x->A & 0xF0) | (v & 0x0F));
    x->F = (uint8_t)((x->F & ZC_CF) | zc_szp_flags[x->A]);
    return (uint8_t)((v >> 4) | (l << 4));
}
static inline uint8_t zc_rld(ZCpu *x, uint8_t v) {
    uint8_t l = x->A & 0x0F;
    x->A = (uint8_t)((x->A & 0xF0) | (v >> 4));
    x->F = (uint8_t)((x->F & ZC_CF) | zc_szp_flags[x->A]);
    return (uint8_t)((v << 4) | l);
}

static inline bool zc_ldi_ldd(ZCpu *x, uint8_t v, bool dec) {
    uint8_t r = (uint8_t)(x->A + v);
    SET_BC(BC16 - 1);
    x->F = (uint8_t)((x->F & (ZC_SF | ZC_ZF | ZC_CF)) | ((r & 2) ? ZC_YF : 0) |
           ((r & 8) ? ZC_XF : 0) | (BC16 ? ZC_VF : 0));
    if (dec) { SET_DE(DE16 - 1); SET_HL(HL16 - 1); }
    else { SET_DE(DE16 + 1); SET_HL(HL16 + 1); }
    return BC16 != 0;
}
static inline bool zc_cpi_cpd(ZCpu *x, uint8_t v, bool dec) {
    uint32_t r = (uint32_t)((int)x->A - (int)v);
    SET_BC(BC16 - 1);
    uint8_t f = (uint8_t)((x->F & ZC_CF) | ZC_NF | zc_sz((uint8_t)r));
    if ((r & 0xF) > ((uint32_t)x->A & 0xF)) { f |= ZC_HF; r--; }
    if (r & 2) f |= ZC_YF;
    if (r & 8) f |= ZC_XF;
    if (BC16) f |= ZC_VF;
    x->F = f;
    if (dec) SET_HL(HL16 - 1); else SET_HL(HL16 + 1);
    return (BC16 != 0) && !(f & ZC_ZF);
}
static inline bool zc_ini_ind(ZCpu *x, uint8_t val, bool dec) {
    uint8_t b = x->B;
    uint8_t f = zc_sz(b);
    f |= b & (ZC_XF | ZC_YF);
    if (val & ZC_SF) f |= ZC_NF;
    uint32_t t = (uint32_t)x->C + val;
    if (t & 0x100) f |= ZC_HF | ZC_CF;
    f |= zc_szp_flags[(uint8_t)(t & 7) ^ b] & ZC_PF;
    x->F = f;
    x->B = (uint8_t)(b - 1);
    if (dec) SET_HL(HL16 - 1); else SET_HL(HL16 + 1);
    return x->B != 0;
}
static inline bool zc_outi_outd(ZCpu *x, uint8_t val, bool dec) {
    uint8_t b = x->B;
    uint8_t f = zc_sz(b);
    f |= b & (ZC_XF | ZC_YF);
    if (val & ZC_SF) f |= ZC_NF;
    uint32_t t = (uint32_t)x->L + val;
    if (t & 0x100) f |= ZC_HF | ZC_CF;
    f |= zc_szp_flags[(uint8_t)(t & 7) ^ b] & ZC_PF;
    x->F = f;
    x->B = (uint8_t)(b - 1);
    if (dec) SET_HL(HL16 - 1); else SET_HL(HL16 + 1);
    return x->B != 0;
}

static inline void zc_ex_af(ZCpu *x) {
    uint8_t t = x->A; x->A = x->A2; x->A2 = t;
    t = x->F; x->F = x->F2; x->F2 = t;
}
static inline void zc_exx(ZCpu *x) {
    uint8_t t;
    t = x->B; x->B = x->B2; x->B2 = t;
    t = x->C; x->C = x->C2; x->C2 = t;
    t = x->D; x->D = x->D2; x->D2 = t;
    t = x->E; x->E = x->E2; x->E2 = t;
    t = x->H; x->H = x->H2; x->H2 = t;
    t = x->L; x->L = x->L2; x->L2 = t;
}
static inline void zc_inc_r(ZCpu *x) { x->R = (uint8_t)((x->R & 0x80) | ((x->R + 1) & 0x7F)); }
static inline uint8_t zc_a_ir(ZCpu *x, uint8_t v) {
    x->A = v;
    x->F = (uint8_t)((x->F & ZC_CF) | zc_sz(v) | (v & (ZC_YF | ZC_XF)) | (x->IFF2 ? ZC_PF : 0));
    return v;
}
static inline void zc_audio_push(ZCpu *x) {
    uint32_t next = (x->audio_wr + 1) % ZC_AUDIO_BUF;
    if (next == x->audio_rd) x->audio_rd = (x->audio_rd + 1) % ZC_AUDIO_BUF;
    x->audio_buf[x->audio_wr] = x->speaker ? 0xD8 : 0x28;
    x->audio_wr = next;
}

void zc_step(ZCpu *x);
void zc_frame(ZCpu *x);
void zc_init(ZCpu *x);
void zc_load_game(ZCpu *x);
void zc_set_key(ZCpu *x, int row, int bit, bool pressed);
void zc_set_kempston(ZCpu *x, uint8_t mask, bool pressed);
int zc_audio_read(ZCpu *x, uint8_t *dst, int max_samples);
typedef struct {
    bool smooth;    /* mild edge-preserving smoothing */
    bool declash;   /* soften 8x8 attribute colour blocks */
    bool crt;       /* CRT TV scanlines/mask */
    bool bloom;     /* soft glow/bloom */
} ZcRenderOpts;

void zc_render_rgba(const ZCpu *x, uint32_t *pixels, int pitch_pixels, const ZcRenderOpts *opts);

#endif
