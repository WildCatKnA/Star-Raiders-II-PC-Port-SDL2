#!/usr/bin/env python3
"""Translate a raw Z80 program into concrete C instructions.

Every byte address in the selected range gets its own C label. The generated
zc_generated.c contains no Z80 decoder/interpreter: each original opcode is
emitted as C statements operating directly on ZCpu registers and memory.
"""
import argparse
import sys
from pathlib import Path

R8 = ['B', 'C', 'D', 'E', 'H', 'L', 'M', 'A']
COND = ['NZ', 'Z', 'NC', 'C', 'PO', 'PE', 'P', 'M']
ALU = ['ADD A', 'ADC A', 'SUB', 'SBC A', 'AND', 'XOR', 'OR', 'CP']
SHIFT = ['RLC', 'RRC', 'RL', 'RR', 'SLA', 'SRA', 'SLL', 'SRL']


def hx(v, n=4):
    return f'0x{v:0{n}X}'


def s8(v):
    return v - 256 if v >= 128 else v


class Gen:
    def __init__(self, ranges, cycles_path=None):
        self.mem = bytearray(65536)
        for path, addr in ranges:
            data = Path(path).read_bytes()
            self.mem[addr:addr + len(data)] = data
        self.ranges = ranges
        self.cycles = [0] * 65536
        if cycles_path:
            raw = Path(cycles_path).read_bytes()
            for a in range(65536):
                self.cycles[a] = raw[a * 2] | (raw[a * 2 + 1] << 8)

    def b(self, a):
        return self.mem[a & 0xFFFF]

    def w(self, a):
        return self.b(a) | (self.b(a + 1) << 8)

    def imm8(self, a):
        return f'zc_rd(x,{hx(a & 0xFFFF)})'

    def imm16(self, a):
        return f'zc_rd16(x,{hx(a & 0xFFFF)})'

    def rel(self, pc, off_addr):
        # JR/DJNZ target computed from runtime immediate (supports SMC/patched data)
        return f'(uint16_t)({hx((pc + 2) & 0xFFFF)} + (int8_t){self.imm8(off_addr)})'

    def inc_r(self, n=1):
        if n == 1:
            return 'zc_inc_r(x); '
        return f'x->R=(uint8_t)((x->R&0x80)|((x->R+{n})&0x7F)); '

    def t(self, n):
        return f'x->tstates_frame+={n}; '

    def pc(self, a):
        return f'x->PC={hx(a & 0xFFFF)}; return;'

    @staticmethod
    def r8(r, pref, disp):
        return f'zc_r8(x,{r},{pref if pref else 0},{disp})'

    @staticmethod
    def w8(r, pref, disp, v):
        return f'zc_w8(x,{r},{pref if pref else 0},{disp},{v})'

    def emit(self, pc):
        op = self.b(pc)
        pref = 0
        disp = 0
        at = pc
        extra_r = 0
        extra_cycles = 0
        if op in (0xDD, 0xFD):
            pref = op
            extra_r = 1
            extra_cycles = 4
            nxt = self.b(pc + 1)
            if nxt == 0xCB:
                disp = s8(self.b(pc + 2))
                extra_r = 2  # DD/FD prefix, CB prefix, final opcode
                code, length, cycles = self.decode_cb(pc + 3, pref, disp)
                length += 3  # prefix, CB, displacement
            elif nxt in (0xDD, 0xFD):
                code, length, cycles = '/* DD/FD prefix chain: NOP */ ', 2, 8
            else:
                needs_disp = self.index_needs_disp(nxt)
                if needs_disp:
                    disp = s8(self.b(pc + 2))
                code, length, cycles = self.decode_base(pc + 1, pref, disp, nxt)
                length += 1
        elif op == 0xCB:
            extra_r = 1
            code, length, cycles = self.decode_cb(pc + 1, 0, 0)
            length += 1
        elif op == 0xED:
            extra_r = 1
            code, length, cycles = self.decode_ed(pc + 1)
            length += 1
        else:
            code, length, cycles = self.decode_base(pc, 0, 0, op)
        # Cycle counts measured from the classic emulator are exact for the
        # paths actually taken by the game. Instructions with explicit timing
        # code (conditional jumps, block repeats) keep their own accounting.
        if 'x->tstates_frame+=' not in code and self.cycles[pc]:
            cycles = self.cycles[pc]
            extra_cycles = 0
        no_fallthrough = code.startswith('!')
        if no_fallthrough:
            code = code[1:]
            trailing = ''
        else:
            trailing = self.pc(pc + length)
        # '!!' means the emitted code accounts for R, T-states and PC itself
        # (used by repeating block instructions which re-fetch their opcode).
        suppress = no_fallthrough and code.startswith('!')
        if suppress:
            code = code[1:]
        r_inc = self.inc_r(1 + extra_r)
        prefix = '' if suppress else f'{r_inc}{self.t(extra_cycles + cycles)}'
        return f'{prefix}{code}{trailing}'

    def index_needs_disp(self, op):
        # Any (HL) operand becomes (IX+d)/(IY+d) when DD/FD prefixed.
        if 0x40 <= op <= 0x7F and ((op & 7) == 6 or ((op >> 3) & 7) == 6):
            return True
        if 0x80 <= op <= 0xBF and (op & 7) == 6:
            return True
        return op in (0x34, 0x35, 0x36)

    def decode_cb(self, pc, pref, disp):
        op = self.b(pc)
        r = op & 7
        y = (op >> 3) & 7
        x = op >> 6
        rr = self.r8(r, pref, disp)
        if pref:
            cycles = 23 if r == 6 else 8
            if x == 1:
                cycles = 20 if r == 6 else 8
        else:
            cycles = 15 if r == 6 else 8
        if x == 0:
            if r == 6:
                code = f'zc_w8(x,6,{pref if pref else 0},{disp},zc_shift(x,{y},{rr})); '
            else:
                code = f'zc_w8(x,{r},{pref if pref else 0},{disp},zc_shift(x,{y},{rr})); '
        elif x == 1:
            code = f'zc_bit(x,{rr},{y}); '
        elif x == 2:
            code = f'zc_w8(x,{r},{pref if pref else 0},{disp},(uint8_t)({rr}&~(1u<<{y}))); '
        else:
            code = f'zc_w8(x,{r},{pref if pref else 0},{disp},(uint8_t)({rr}|(1u<<{y}))); '
        return code, 1, cycles

    def decode_ed(self, pc):
        op = self.b(pc)
        # IN r,(C) and OUT (C),r (including undocumented NOP-output forms)
        in_regs = {0x40:0, 0x48:1, 0x50:2, 0x58:3, 0x60:4, 0x68:5, 0x78:7}
        if op in in_regs:
            return f'zc_w8(x,{in_regs[op]},0,0,zc_in_flags(x,zc_in(x,BC16))); ', 1, 12
        out_regs = {0x41:0, 0x49:1, 0x51:2, 0x59:3, 0x61:4, 0x69:5, 0x71:6, 0x79:7}
        if op in out_regs:
            return f'zc_out(x,BC16,zc_r8(x,{out_regs[op]},0,0)); ', 1, 12
        if op == 0x70:
            return 'zc_out(x,BC16,0); ', 1, 12
        if op in (0x42, 0x52, 0x62, 0x72):
            rp = (op >> 4) & 3
            return f'zc_sbc16(x,zc_r16(x,{rp},0)); ', 1, 15
        if op in (0x4A, 0x5A, 0x6A, 0x7A):
            rp = (op >> 4) & 3
            return f'zc_adc16(x,zc_r16(x,{rp},0)); ', 1, 15
        if op in (0x43, 0x53, 0x63, 0x73):
            rp = (op >> 4) & 3
            return f'zc_wr16(x,{self.imm16(pc+1)},zc_r16(x,{rp},0)); ', 3, 20
        if op in (0x4B, 0x5B, 0x6B, 0x7B):
            rp = (op >> 4) & 3
            return f'zc_w16(x,{rp},0,zc_rd16(x,{self.imm16(pc+1)})); ', 3, 20
        if op in (0x44, 0x4C, 0x54, 0x5C, 0x64, 0x6C, 0x74, 0x7C):
            return 'zc_neg8(x); ', 1, 8
        if op in (0x45, 0x4D, 0x55, 0x5D, 0x65, 0x6D, 0x75, 0x7D):
            return '!x->IFF1=x->IFF2; x->PC=zc_pop16(x); return; ', 1, 14
        if op in (0x46, 0x4E, 0x56, 0x5E, 0x66, 0x6E, 0x76, 0x7E):
            im = {0x46:0,0x4E:1,0x56:2,0x5E:2,0x66:0,0x6E:1,0x76:2,0x7E:2}[op]
            return f'x->IM={im}; ', 1, 8
        if op == 0x47: return 'x->I=x->A; ', 1, 9
        if op == 0x4F: return 'x->R=x->A; ', 1, 9
        if op == 0x57: return 'zc_a_ir(x,x->I); ', 1, 9
        if op == 0x5F: return 'zc_a_ir(x,x->R); ', 1, 9
        if op == 0x67: return f'zc_wr(x,HL16,zc_rrd(x,zc_rd(x,HL16))); ', 1, 18
        if op == 0x6F: return f'zc_wr(x,HL16,zc_rld(x,zc_rd(x,HL16))); ', 1, 18
        # Block transfer/search/I/O. Repeating forms re-fetch their opcode on
        # every iteration (with a real M1, so R advances by 2 and INT can be
        # sampled), hence they are emitted as one step per iteration.
        if op in (0xA0, 0xA8, 0xB0, 0xB8):
            dec = str(op in (0xA8, 0xB8)).lower()
            loop = op in (0xB0, 0xB8)
            if loop:
                return (f'!!{{uint8_t v=zc_rd(x,HL16);zc_wr(x,DE16,v);'
                        f'bool more=zc_ldi_ldd(x,v,{dec});'
                        f'x->R=(uint8_t)((x->R&0x80)|((x->R+2)&0x7F));'
                        f'if(more){{x->tstates_frame+=21;}}'
                        f'else{{x->tstates_frame+=16;x->PC={hx(pc + 1)};}}return;}} ', 1, 0)
            return (f'{{uint8_t v=zc_rd(x,HL16);zc_wr(x,DE16,v);zc_ldi_ldd(x,v,{dec});}} ', 1, 16)
        if op in (0xA2, 0xAA, 0xB2, 0xBA):
            dec = str(op in (0xAA, 0xBA)).lower()
            loop = op in (0xB2, 0xBA)
            if loop:
                return (f'!!{{uint8_t v=zc_rd(x,HL16);bool more=zc_cpi_cpd(x,v,{dec});'
                        f'x->R=(uint8_t)((x->R&0x80)|((x->R+2)&0x7F));'
                        f'if(more){{x->tstates_frame+=21;}}'
                        f'else{{x->tstates_frame+=16;x->PC={hx(pc + 1)};}}return;}} ', 1, 0)
            return (f'{{uint8_t v=zc_rd(x,HL16);zc_cpi_cpd(x,v,{dec});}} ', 1, 16)
        if op in (0xA4, 0xAC, 0xB4, 0xBC):
            dec = str(op in (0xAC, 0xBC)).lower()
            loop = op in (0xB4, 0xBC)
            vv = 'zc_in(x,BC16)'
            if loop:
                return (f'!!{{uint8_t v={vv};zc_wr(x,HL16,v);bool more=zc_ini_ind(x,v,{dec});'
                        f'x->R=(uint8_t)((x->R&0x80)|((x->R+2)&0x7F));'
                        f'if(more){{x->tstates_frame+=21;}}'
                        f'else{{x->tstates_frame+=16;x->PC={hx(pc + 1)};}}return;}} ', 1, 0)
            return (f'{{uint8_t v={vv};zc_wr(x,HL16,v);zc_ini_ind(x,v,{dec});}} ', 1, 16)
        if op in (0xA6, 0xAE, 0xB6, 0xBE):
            dec = str(op in (0xAE, 0xBE)).lower()
            loop = op in (0xB6, 0xBE)
            vv = 'zc_rd(x,HL16)'
            if loop:
                return (f'!!{{uint8_t v={vv};zc_out(x,BC16,v);bool more=zc_outi_outd(x,v,{dec});'
                        f'x->R=(uint8_t)((x->R&0x80)|((x->R+2)&0x7F));'
                        f'if(more){{x->tstates_frame+=21;}}'
                        f'else{{x->tstates_frame+=16;x->PC={hx(pc + 1)};}}return;}} ', 1, 0)
            return (f'{{uint8_t v={vv};zc_out(x,BC16,v);zc_outi_outd(x,v,{dec});}} ', 1, 16)
        return '/* ED unsupported */ ', 1, 8

    def decode_base(self, pc, pref, disp, op):
        p = pref if pref else 0
        d = disp
        # --- control / misc ---
        if op == 0x00: return ' ', 1, 4
        if op == 0x08: return 'zc_ex_af(x); ', 1, 4
        if op == 0x10:
            return (f'!x->B=(uint8_t)(x->B-1); if(x->B){{x->tstates_frame+=13;x->PC={self.rel(pc,pc+1)};}} '
                    f'else {{x->tstates_frame+=8;x->PC={hx((pc + 2) & 0xFFFF)};}} return; ', 2, 0)
        if op == 0x18:
            return f'!x->PC={self.rel(pc,pc+1)}; return; ', 2, 12
        if op in (0x20, 0x28, 0x30, 0x38):
            n = (op - 0x20) // 8
            # JR cc,e: 12 cycles if taken, 7 if not taken
            return (f'!if(zc_cc(x,{n})) {{x->tstates_frame+=12;x->PC={self.rel(pc,pc+1)};}} '
                    f'else {{x->tstates_frame+=7;x->PC={hx((pc + 2) & 0xFFFF)};}} return; ', 2, 0)
        if op == 0x76:
            return f'x->HALTED=true; x->PC={hx((pc + 1) & 0xFFFF)}; ', 1, 4
        if op == 0xF3: return 'x->IFF1=x->IFF2=false; ', 1, 4
        if op == 0xFB: return 'x->IFF1=x->IFF2=true; x->EI_DELAY=1; ', 1, 4
        if op == 0xC3: return f'!x->PC={self.imm16(pc+1)}; return; ', 3, 10
        if op == 0xE9:
            if p == 0xDD: return '!x->PC=x->IX; return; ', 1, 8
            if p == 0xFD: return '!x->PC=x->IY; return; ', 1, 8
            return '!x->PC=HL16; return; ', 1, 4
        if op == 0xCD:
            nxt = (pc + 3) & 0xFFFF
            return f'!{{ uint16_t nn={self.imm16(pc+1)}; zc_push16(x,{hx(nxt)}); x->PC=nn; return; }} ', 3, 17
        if op in (0xC0,0xC8,0xD0,0xD8,0xE0,0xE8,0xF0,0xF8):
            n = (op >> 3) & 7
            # RET cc: 11 cycles if taken, 5 if not taken
            return f'if(zc_cc(x,{n})){{x->tstates_frame+=11;x->PC=zc_pop16(x);return;}} x->tstates_frame+=5; ', 1, 0
        if op == 0xC9: return '!x->PC=zc_pop16(x); return; ', 1, 10
        if op in (0xC2,0xCA,0xD2,0xDA,0xE2,0xEA,0xF2,0xFA):
            n = (op >> 3) & 7
            # JP cc,nn: 10 cycles either way
            return (f'if(zc_cc(x,{n})){{x->tstates_frame+=10;x->PC={self.imm16(pc+1)};return;}} '
                    f'x->tstates_frame+=10; ', 3, 0)
        if op in (0xC4,0xCC,0xD4,0xDC,0xE4,0xEC,0xF4,0xFC):
            n = (op >> 3) & 7
            nxt = (pc + 3) & 0xFFFF
            # CALL cc,nn: 17 cycles if taken, 10 if not taken
            return (f'if(zc_cc(x,{n})){{x->tstates_frame+=17;zc_push16(x,{hx(nxt)});x->PC={self.imm16(pc+1)};return;}} '
                    f'x->tstates_frame+=10; ', 3, 0)
        if op in (0xC7,0xCF,0xD7,0xDF,0xE7,0xEF,0xF7,0xFF):
            v = ((op >> 3) & 7) * 8
            return f'!zc_push16(x,{hx((pc+1)&0xFFFF)}); x->PC={hx(v)}; return; ', 1, 11
        if op in (0xC1,0xD1,0xE1,0xF1):
            rp = (op >> 4) & 3
            if rp == 3: return '{uint16_t v=zc_pop16(x);x->A=(uint8_t)(v>>8);x->F=(uint8_t)v;} ', 1, 10
            return f'zc_w16(x,{rp},{p},zc_pop16(x)); ', 1, 10
        if op in (0xC5,0xD5,0xE5,0xF5):
            rp = (op >> 4) & 3
            if rp == 3: return 'zc_push16(x,(uint16_t)((x->A<<8)|x->F)); ', 1, 11
            return f'zc_push16(x,zc_r16(x,{rp},{p})); ', 1, 11
        if op == 0xE3:
            if p:
                idx = 'x->IX' if p == 0xDD else 'x->IY'
                return (f'{{uint8_t l=zc_rd(x,x->SP),h=zc_rd(x,(uint16_t)(x->SP+1));'
                        f'zc_wr(x,x->SP,(uint8_t){idx});zc_wr(x,(uint16_t)(x->SP+1),(uint8_t)({idx}>>8));'
                        f'{idx}=(uint16_t)((h<<8)|l);}} ', 1, 23)
            return 'zc_ex_sp_hl(x); ', 1, 19
        if op == 0xD9: return 'zc_exx(x); ', 1, 4
        if op == 0xEB: return 'zc_ex_de_hl(x); ', 1, 4

        # --- 16-bit loads / arithmetic ---
        if op in (0x01,0x11,0x21,0x31):
            return f'zc_w16(x,{(op >> 4) & 3},{p},{self.imm16(pc+1)}); ', 3, 10
        if op in (0x03,0x13,0x23,0x33):
            return f'zc_w16(x,{(op >> 4) & 3},{p},(uint16_t)(zc_r16(x,{(op >> 4) & 3},{p})+1)); ', 1, 6
        if op in (0x0B,0x1B,0x2B,0x3B):
            return f'zc_w16(x,{(op >> 4) & 3},{p},(uint16_t)(zc_r16(x,{(op >> 4) & 3},{p})-1)); ', 1, 6
        if op in (0x09,0x19,0x29,0x39):
            rp = (op >> 4) & 3
            if p:
                idx = 'x->IX' if p == 0xDD else 'x->IY'
                if rp == 2:
                    src = idx
                else:
                    src = f'zc_r16(x,{rp},0)'
                return f'zc_add16_idx(x,{idx},{src},{str(p == 0xDD).lower()}); ', 1, 15
            return f'zc_add16_hl(x,zc_r16(x,{rp},0)); ', 1, 11
        if op == 0x22:
            return f'zc_wr16(x,{self.imm16(pc+1)},zc_r16(x,2,{p})); ', 3, 16
        if op == 0x2A:
            return f'zc_w16(x,2,{p},zc_rd16(x,{self.imm16(pc+1)})); ', 3, 16
        if op == 0x32: return f'zc_wr(x,{self.imm16(pc+1)},x->A); ', 3, 13
        if op == 0x3A: return f'x->A=zc_rd(x,{self.imm16(pc+1)}); ', 3, 13
        if op == 0x02: return 'zc_wr(x,BC16,x->A); ', 1, 7
        if op == 0x12: return 'zc_wr(x,DE16,x->A); ', 1, 7
        if op == 0x0A: return 'x->A=zc_rd(x,BC16); ', 1, 7
        if op == 0x1A: return 'x->A=zc_rd(x,DE16); ', 1, 7
        if op == 0xF9:
            if p == 0xDD: return '!x->SP=x->IX; x->PC='+hx((pc+2)&0xFFFF)+'; return; ', 2, 10
            if p == 0xFD: return '!x->SP=x->IY; x->PC='+hx((pc+2)&0xFFFF)+'; return; ', 2, 10
            return '!x->SP=HL16; x->PC='+hx((pc+1)&0xFFFF)+'; return; ', 1, 6
        if op == 0xDB:
            # IN A,(n) does NOT change flags on Z80 (only IN r,(C) does).
            return f'x->A=zc_in(x,(uint16_t)((x->A<<8)|{self.imm8(pc+1)})); ', 2, 11
        if op == 0xD3:
            return f'zc_out(x,(uint16_t)((x->A<<8)|{self.imm8(pc+1)}),x->A); ', 2, 11

        # --- accumulator rotates / decimal / flags ---
        if op == 0x07: return 'zc_rlca(x); ', 1, 4
        if op == 0x0F: return 'zc_rrca(x); ', 1, 4
        if op == 0x17: return 'zc_rla(x); ', 1, 4
        if op == 0x1F: return 'zc_rra(x); ', 1, 4
        if op == 0x27: return 'zc_daa(x); ', 1, 4
        if op == 0x2F: return 'zc_cpl(x); ', 1, 4
        if op == 0x37: return 'zc_scf(x); ', 1, 4
        if op == 0x3F: return 'zc_ccf(x); ', 1, 4

        # --- 8-bit load / ALU ---
        if 0x40 <= op <= 0x7F:
            src, dst = op & 7, (op >> 3) & 7
            if src == 6 and dst == 6:
                return 'x->HALTED=true; '
            # DD/FD: if one operand is (IX+d) (the HL slot), the other H/L
            # operand refers to real H/L, not IXH/IXL.
            uses_mem = (src == 6 or dst == 6)
            src_pref = 0 if (p and uses_mem and src in (4,5)) else p
            dst_pref = 0 if (p and uses_mem and dst in (4,5)) else p
            cyc = 4
            if p: cyc = 8
            if uses_mem: cyc = 19 if p else 7
            return f'zc_w8(x,{dst},{dst_pref},{d},zc_r8(x,{src},{src_pref},{d})); ', (2 if p and uses_mem else 1), cyc
        if 0x80 <= op <= 0xBF:
            opn = (op >> 3) & 7
            src = op & 7
            uses_mem = (src == 6)
            src_pref = 0 if (p and uses_mem and src in (4,5)) else p
            cyc = 19 if p and uses_mem else (8 if p else (7 if uses_mem else 4))
            ln = 2 if p and uses_mem else 1
            return f'zc_alu(x,{opn},zc_r8(x,{src},{src_pref},{d})); ', ln, cyc

        # --- immediate / inc / dec 8-bit ---
        if op in (0x06,0x0E,0x16,0x1E,0x26,0x2E,0x36,0x3E):
            r = (op >> 3) & 7
            if op == 0x36:
                imm_addr = pc + 2 if p else pc + 1
                return f'zc_w8(x,6,{p},{d},{self.imm8(imm_addr)}); ', 3 if p else 2, 19 if p else 10
            if p and r in (4,5):
                return f'zc_w8(x,{r},{p},{d},{self.imm8(pc+1)}); ', 3, 11
            return f'zc_w8(x,{r},{p},{d},{self.imm8(pc+1)}); ', (3 if p else 2), (11 if p else 7)
        if op in (0x04,0x0C,0x14,0x1C,0x24,0x2C,0x34,0x3C):
            r = (op >> 3) & 7
            cyc = 23 if p and r == 6 else (11 if p else (11 if r == 6 else 4))
            return f'zc_w8(x,{r},{p},{d},zc_inc8(x,{self.r8(r,p,d)})); ', (2 if p and r == 6 else 1), cyc
        if op in (0x05,0x0D,0x15,0x1D,0x25,0x2D,0x35,0x3D):
            r = (op >> 3) & 7
            cyc = 23 if p and r == 6 else (11 if p else (11 if r == 6 else 4))
            return f'zc_w8(x,{r},{p},{d},zc_dec8(x,{self.r8(r,p,d)})); ', (2 if p and r == 6 else 1), cyc
        if op in (0xC6,0xCE,0xD6,0xDE,0xE6,0xEE,0xF6,0xFE):
            return f'zc_alu(x,{(op >> 3) & 7},{self.imm8(pc+1)}); ', 2, 7
        return '/* unsupported opcode */ ', 1, 4

    def generate(self, path, start=0, end=0x10000):
        out = []
        out.append('/* AUTO-GENERATED by tools/z80_to_c.py -- do not edit. */\n')
        out.append('#include "zc_rt.h"\n\n')
        out.append('void zc_step(ZCpu *x) {\n')
        out.append('''    /* The Z80 samples INT one T-state before the opcode fetch. If an
     * instruction ends exactly 1 T-state into a new frame, the fetch was
     * started before INT was asserted, so it must not be accepted here. */
    if (x->int_line && x->IFF1 && !x->EI_DELAY && x->tstates_frame >= 2) {
        uint16_t vec = (uint16_t)((x->I << 8) | 0xFF);
        uint16_t isr = zc_rd16(x, vec);
        zc_inc_r(x); /* interrupt acknowledge M1 cycle */
        if (x->HALTED) x->PC = (uint16_t)(x->PC + 1);
        zc_push16(x, x->PC);
        x->PC = isr;
        x->IFF1 = x->IFF2 = false;
        x->HALTED = false;
        x->int_line = false;
        x->tstates_frame += 19;
        return;
    }
    /* EI enables interrupts after the following instruction executes. */
    if (x->EI_DELAY) x->EI_DELAY--;
    if (x->HALTED) { x->tstates_frame += 4; zc_inc_r(x); return; }
''')
        out.append('    static void * const dispatch[65536] = {\n')
        for a in range(0x10000):
            out.append(f'        &&L{a:04X},\n')
        out.append('    };\n')
        out.append('    goto *dispatch[x->PC];\n\n')
        for a in range(0x10000):
            if a < start or a >= end:
                out.append(f'L{a:04X}: goto Lmissing;\n')
        for a in range(start, end):
            out.append(f'L{a:04X}: {self.emit(a)}\n')
        out.append(f'Lmissing: x->tstates_frame+=4; zc_inc_r(x); x->PC=(uint16_t)(x->PC+1); return;\n')
        out.append('}\n')
        Path(path).write_text(''.join(out), encoding='utf-8')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--range', default='0x0000-0x10000')
    ap.add_argument('-o', '--output', default='src/zc_generated.c')
    ap.add_argument('--cycles', default='tools/zc_cycles.bin')
    ap.add_argument('--patch', action='append', default=[],
                    help='patch memory: ADDRESS=hexbytes (e.g. 0xFDFD=C3657F)')
    ap.add_argument('files', nargs='+', help='file@loadaddr')
    args = ap.parse_args()
    ranges = []
    for spec in args.files:
        path, addr = spec.rsplit('@', 1)
        ranges.append((path, int(addr, 0)))
    s, e = args.range.split('-')
    g = Gen(ranges, args.cycles)
    for patch in args.patch:
        addr_s, data_s = patch.split('=', 1)
        addr = int(addr_s, 0)
        data = bytes.fromhex(data_s)
        g.mem[addr:addr + len(data)] = data
    g.generate(args.output, int(s, 0), int(e, 0))
    print(f'wrote {args.output}')


if __name__ == '__main__':
    main()
