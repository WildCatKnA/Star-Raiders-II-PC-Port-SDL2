#!/usr/bin/env python3
"""Небольшой дизассемблер Z80 (используется для разбора Star Raiders 2).

Примеры:
    python3 tools/z80dis.py --bin sr._03.bin --org 0x7530 --range 0x7530 0x7600
    python3 tools/z80dis.py --bin sr._03.bin --org 0x7530 --entry 0xE9BF
"""
import argparse
import sys

R8 = ['B', 'C', 'D', 'E', 'H', 'L', '(HL)', 'A']
R16 = ['BC', 'DE', 'HL', 'SP']
R16X = ['BC', 'DE', 'IX', 'SP']
R16Y = ['BC', 'DE', 'IY', 'SP']
COND = ['NZ', 'Z', 'NC', 'C', 'PO', 'PE', 'P', 'M']
ALU = ['ADD A', 'ADC A', 'SUB', 'SBC A', 'AND', 'XOR', 'OR', 'CP']
SHIFT = ['RLC', 'RRC', 'RL', 'RR', 'SLA', 'SRA', 'SLL', 'SRL']


class Dis:
    def __init__(self, data, org=0):
        self.data = data
        self.org = org

    def b(self, a):
        i = a - self.org
        return self.data[i] if 0 <= i < len(self.data) else 0

    def w(self, a):
        return self.b(a) | (self.b(a + 1) << 8)

    @staticmethod
    def hx(v, n=2):
        return f'0x{v:0{n}X}'

    def ix_disp(self, a):
        d = self.b(a)
        if d >= 128:
            d -= 256
        return d

    def dis(self, pc):
        """Возвращает (текст, длина)."""
        op = self.b(pc)
        if op in (0xDD, 0xFD):
            if self.b(pc + 1) == 0xCB:
                d = self.ix_disp(pc + 2)
                op3 = self.b(pc + 3)
                r = op3 & 7
                if r == 6:
                    reg = f'(I{"X" if op == 0xDD else "Y"}{self.sd(d)})'
                elif op == 0xDD:
                    reg = {'H': 'IXH', 'L': 'IXL'}.get(R8[r], R8[r])
                else:
                    reg = {'H': 'IYH', 'L': 'IYL'}.get(R8[r], R8[r])
                x = op3 >> 6
                y = (op3 >> 3) & 7
                if x == 0:
                    return (f'{SHIFT[y]} {reg}', 4)
                if x == 1:
                    return (f'BIT {y},{reg}', 4)
                if x == 2:
                    return (f'RES {y},{reg}', 4)
                return (f'SET {y},{reg}', 4)
            text, ln = self._dis(pc + 1, op)
            return (text, ln + 1)
        return self._dis(pc, None)

    def _dis(self, pc, pref):
        data = self.data
        p = pc - self.org
        if p < 0 or p >= len(data):
            return ('??? (вне образа)', 1)
        op = self.b(pc)

        # ---------- базовые инструкции ----------
        if op == 0x00:
            return ('NOP', 1)
        if op == 0x08:
            return ("EX AF,AF'", 1)
        if op == 0x10:
            d = self.b(pc + 1)
            d = d - 256 if d >= 128 else d
            return (f'DJNZ {self.hx((pc + 2 + d) & 0xFFFF, 4)}', 2)
        if op == 0x18:
            d = self.b(pc + 1)
            d = d - 256 if d >= 128 else d
            return (f'JR {self.hx((pc + 2 + d) & 0xFFFF, 4)}', 2)
        if op in (0x20, 0x28, 0x30, 0x38):
            d = self.b(pc + 1)
            d = d - 256 if d >= 128 else d
            return (f'JR {COND[(op - 0x20) // 8]},{self.hx((pc + 2 + d) & 0xFFFF, 4)}', 2)
        if op == 0x76:
            return ('HALT', 1)
        if op == 0xF3:
            return ('DI', 1)
        if op == 0xFB:
            return ('EI', 1)
        if 0x40 <= op <= 0x7F:
            dst = R8[(op >> 3) & 7]
            src = R8[op & 7]
            if dst == '(HL)' and src == '(HL)':
                return ('HALT', 1)
            if pref:
                if dst == '(HL)':
                    dst = f'({self.idx(pref, pc)})'
                elif src == '(HL)':
                    src = f'({self.idx(pref, pc)})'
                else:
                    dst = self.fix(pref, dst)
                    src = self.fix(pref, src)
                return (f'LD {dst},{src}', 2 if '(IX' in dst or '(IX' in src or '(IY' in dst or '(IY' in src else 1)
            return (f'LD {dst},{src}', 1)
        if 0x80 <= op <= 0xBF:
            src = R8[op & 7]
            if pref:
                if src == '(HL)':
                    src = f'({self.idx(pref, pc)})'
                    return (f'{ALU[(op >> 3) & 7]} {src}', 2)
                src = self.fix(pref, src)
                return (f'{ALU[(op >> 3) & 7]} {src}', 1)
            return (f'{ALU[(op >> 3) & 7]} {src}', 1)

        lo = op & 0x0F
        hi = (op >> 4) & 3
        if op < 0x40:
            # 0x01,11,21,31: LD rr,nn
            if lo == 1:
                rr = R16X if pref == 0xDD else (R16Y if pref == 0xFD else R16)
                return (f'LD {rr[hi]},{self.hx(self.w(pc + 1), 4)}', 3)
            # 0x09,19,29,39: ADD HL,rr
            if lo == 9:
                rr = R16X if pref == 0xDD else (R16Y if pref == 0xFD else R16)
                name = 'ADD IX,' if pref == 0xDD else ('ADD IY,' if pref == 0xFD else 'ADD HL,')
                return (f'{name}{rr[hi]}', 1)
            # 0x03,13,23,33: INC rr
            if lo == 3:
                rr = R16X if pref == 0xDD else (R16Y if pref == 0xFD else R16)
                return (f'INC {rr[hi]}', 1)
            if lo == 0xB:
                rr = R16X if pref == 0xDD else (R16Y if pref == 0xFD else R16)
                return (f'DEC {rr[hi]}', 1)
        # LD (nn),A / LD A,(nn)
        if op == 0x32:
            return (f'LD ({self.hx(self.w(pc + 1), 4)}),A', 3)
        if op == 0x3A:
            return (f'LD A,({self.hx(self.w(pc + 1), 4)})', 3)
        if op in (0x22, 0x2A):
            nm = 'IX' if pref == 0xDD else ('IY' if pref == 0xFD else 'HL')
            if op == 0x22:
                return (f'LD ({self.hx(self.w(pc + 1), 4)}),{nm}', 3)
            return (f'LD {nm},({self.hx(self.w(pc + 1), 4)})', 3)
        # INC/DEC r
        if op in (0x04, 0x0C, 0x14, 0x1C, 0x24, 0x2C, 0x34, 0x3C):
            r = R8[(op >> 3) & 7]
            if pref and r == '(HL)':
                return (f'INC ({self.idx(pref, pc)})', 2)
            return (f'INC {self.fix(pref, r)}', 1)
        if op in (0x05, 0x0D, 0x15, 0x1D, 0x25, 0x2D, 0x35, 0x3D):
            r = R8[(op >> 3) & 7]
            if pref and r == '(HL)':
                return (f'DEC ({self.idx(pref, pc)})', 2)
            return (f'DEC {self.fix(pref, r)}', 1)
        # LD r,n
        if op in (0x06, 0x0E, 0x16, 0x1E, 0x26, 0x2E, 0x36, 0x3E):
            r = R8[(op >> 3) & 7]
            if pref and r == '(HL)':
                return (f'LD ({self.idx(pref, pc)}),{self.hx(self.b(pc + 2))}', 3)
            if pref and r in ('H', 'L'):
                r = self.fix(pref, r)
            return (f'LD {r},{self.hx(self.b(pc + 1))}', 2)
        # rotates
        if op == 0x07:
            return ('RLCA', 1)
        if op == 0x0F:
            return ('RRCA', 1)
        if op == 0x17:
            return ('RLA', 1)
        if op == 0x1F:
            return ('RRA', 1)
        if op == 0x27:
            return ('DAA', 1)
        if op == 0x2F:
            return ('CPL', 1)
        if op == 0x37:
            return ('SCF', 1)
        if op == 0x3F:
            return ('CCF', 1)
        # CALL nn
        if op == 0xCD:
            return (f'CALL {self.hx(self.w(pc + 1), 4)}', 3)
        if op in (0xC4, 0xCC, 0xD4, 0xDC, 0xE4, 0xEC, 0xF4, 0xFC):
            return (f'CALL {COND[(op >> 3) & 7]},{self.hx(self.w(pc + 1), 4)}', 3)
        # JP
        if op == 0xC3:
            return (f'JP {self.hx(self.w(pc + 1), 4)}', 3)
        if op in (0xC2, 0xCA, 0xD2, 0xDA, 0xE2, 0xEA, 0xF2, 0xFA):
            return (f'JP {COND[(op >> 3) & 7]},{self.hx(self.w(pc + 1), 4)}', 3)
        if op == 0xE9:
            nm = 'IX' if pref == 0xDD else ('IY' if pref == 0xFD else 'HL')
            return (f'JP ({nm})', 1)
        # RET
        if op == 0xC9:
            return ('RET', 1)
        if op in (0xC0, 0xC8, 0xD0, 0xD8, 0xE0, 0xE8, 0xF0, 0xF8):
            return (f'RET {COND[(op >> 3) & 7]}', 1)
        # RST
        if op in (0xC7, 0xCF, 0xD7, 0xDF, 0xE7, 0xEF, 0xF7, 0xFF):
            return (f'RST {self.hx(op & 0x38)}', 1)
        # PUSH/POP
        if op in (0xC5, 0xD5, 0xE5, 0xF5):
            nm = {(0xC5): 'BC', (0xD5): 'DE', (0xE5): 'HL', (0xF5): 'AF'}[op]
            if op == 0xE5 and pref == 0xDD:
                nm = 'IX'
            if op == 0xE5 and pref == 0xFD:
                nm = 'IY'
            return (f'PUSH {nm}', 1)
        if op in (0xC1, 0xD1, 0xE1, 0xF1):
            nm = {(0xC1): 'BC', (0xD1): 'DE', (0xE1): 'HL', (0xF1): 'AF'}[op]
            if op == 0xE1 and pref == 0xDD:
                nm = 'IX'
            if op == 0xE1 and pref == 0xFD:
                nm = 'IY'
            return (f'POP {nm}', 1)
        # ALU n
        if op in (0xC6, 0xCE, 0xD6, 0xDE, 0xE6, 0xEE, 0xF6, 0xFE):
            return (f'{ALU[(op >> 3) & 7]} {self.hx(self.b(pc + 1))}', 2)
        # IN/OUT
        if op == 0xDB:
            return (f'IN A,({self.hx(self.b(pc + 1))})', 2)
        if op == 0xD3:
            return (f'OUT ({self.hx(self.b(pc + 1))}),A', 2)
        if op == 0xD9:
            return ('EXX', 1)
        if op == 0xEB:
            return ('EX DE,HL', 1)
        if op == 0xE3:
            if pref == 0xDD:
                return ('EX (SP),IX', 1)
            if pref == 0xFD:
                return ('EX (SP),IY', 1)
            return ('EX (SP),HL', 1)
        if op == 0xF9:
            nm = 'IX' if pref == 0xDD else ('IY' if pref == 0xFD else 'HL')
            return (f'LD SP,{nm}', 1)
        if op == 0xF1:
            return ('POP AF', 1)
        if op == 0xF5:
            return ('PUSH AF', 1)
        if op == 0xF2:
            return (f'JP P,{self.hx(self.w(pc + 1), 4)}', 3)
        if op == 0xCB:
            op2 = self.b(pc + 1)
            r = op2 & 7
            reg = R8[r]
            x = op2 >> 6
            y = (op2 >> 3) & 7
            if x == 0:
                return (f'{SHIFT[y]} {reg}', 2)
            if x == 1:
                return (f'BIT {y},{reg}', 2)
            if x == 2:
                return (f'RES {y},{reg}', 2)
            return (f'SET {y},{reg}', 2)
        if op == 0xED:
            return self.dis_ed(pc)

        if pref:
            # незадокументированные DD/FD с регистрами H/L
            # уже обработаны выше; прочее — как с префиксом-пустышкой
            return (f'DB {self.hx(op)} ; префикс {self.hx(pref)}', 1)
        return (f'DB {self.hx(op)}', 1)

    def fix(self, pref, r):
        if pref == 0xDD:
            return {'H': 'IXH', 'L': 'IXL', '(HL)': '(IX)'}.get(r, r)
        if pref == 0xFD:
            return {'H': 'IYH', 'L': 'IYL', '(HL)': '(IY)'}.get(r, r)
        return r

    def dis_ed(self, pc):
        op = self.b(pc + 1)
        if op == 0x47:
            return ('LD I,A', 2)
        if op == 0x4F:
            return ('LD R,A', 2)
        if op == 0x57:
            return ('LD A,I', 2)
        if op == 0x5F:
            return ('LD A,R', 2)
        if op == 0x45:
            return ('RETN', 2)
        if op == 0x4D:
            return ('RETI', 2)
        if op == 0x46:
            return ('IM 0', 2)
        if op == 0x56:
            return ('IM 1', 2)
        if op == 0x5E:
            return ('IM 2', 2)
        if op == 0x67:
            return ('RRD', 2)
        if op == 0x6F:
            return ('RLD', 2)
        if op == 0x44 or op == 0x4C or op == 0x54 or op == 0x5C or op == 0x64 or op == 0x6C or op == 0x74 or op == 0x7C:
            return ('NEG', 2)
        if op in (0x40, 0x48, 0x50, 0x58, 0x60, 0x68, 0x70, 0x78):
            return ('IN (C)', 2) if op == 0x70 else (f'IN {R8[(op >> 3) & 7]},(C)', 2)
        if op in (0x41, 0x49, 0x51, 0x59, 0x61, 0x69, 0x71, 0x79):
            return ('OUT (C),0', 2) if op == 0x71 else (f'OUT (C),{R8[(op >> 3) & 7]}', 2)
        if op in (0x42, 0x52, 0x62, 0x72):
            return (f'SBC HL,{R16[(op >> 4) & 3]}', 2)
        if op in (0x4A, 0x5A, 0x6A, 0x7A):
            return (f'ADC HL,{R16[(op >> 4) & 3]}', 2)
        if op in (0x43, 0x53, 0x63, 0x73):
            return (f'LD ({self.hx(self.w(pc + 2), 4)}),{R16[(op >> 4) & 3]}', 4)
        if op in (0x4B, 0x5B, 0x6B, 0x7B):
            return (f'LD {R16[(op >> 4) & 3]},({self.hx(self.w(pc + 2), 4)})', 4)
        if op in (0xA0, 0xA8, 0xB0, 0xB8, 0xA1, 0xA9, 0xB1, 0xB9, 0xA2, 0xAA, 0xB2, 0xBA, 0xA3, 0xAB, 0xB3, 0xBB):
            base = ['LDI', 'CPI', 'INI', 'OUTI', 'LDD', 'CPD', 'IND', 'OUTD',
                    'LDIR', 'CPIR', 'INIR', 'OTIR', 'LDDR', 'CPDR', 'INDR', 'OTDR']
            idx = {(0xA0, 0): 0, (0xA8, 0): 1, (0xB0, 0): 2, (0xB8, 0): 3,
                   (0xA0, 1): 4, (0xA8, 1): 5, (0xB0, 1): 6, (0xB8, 1): 7}
            key = (op & 0xF8, 0)
            name = {0xA0: 'LDI', 0xA1: 'CPI', 0xA2: 'INI', 0xA3: 'OUTI',
                    0xA8: 'LDD', 0xA9: 'CPD', 0xAA: 'IND', 0xAB: 'OUTD',
                    0xB0: 'LDIR', 0xB1: 'CPIR', 0xB2: 'INIR', 0xB3: 'OTIR',
                    0xB8: 'LDDR', 0xB9: 'CPDR', 0xBA: 'INDR', 0xBB: 'OTDR'}.get(op)
            if name:
                return (name, 2)
        if 0x40 <= op <= 0x7F:
            # недокументированные ED
            return (f'DB ED {self.hx(op)}', 2)
        return (f'DB ED {self.hx(op)}', 2)

    def sd(self, d):
        return f'+{d}' if d >= 0 else str(d)

    def idx(self, pref, pc):
        d = self.ix_disp(pc + 1)
        return f'I{"X" if pref == 0xDD else "Y"}{self.sd(d)}'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--bin', required=True)
    ap.add_argument('--org', type=lambda x: int(x, 0), default=0)
    ap.add_argument('--range', nargs=2, type=lambda x: int(x, 0))
    ap.add_argument('--entry', type=lambda x: int(x, 0))
    ap.add_argument('--count', type=lambda x: int(x, 0), default=64)
    a = ap.parse_args()
    data = open(a.bin, 'rb').read()
    d = Dis(data, a.org)
    if a.range:
        pc = a.range[0]
        while pc < a.range[1]:
            text, ln = d.dis(pc)
            raw = ' '.join(f'{d.b(pc + i):02X}' for i in range(ln))
            print(f'{pc:04X}: {raw:<12} {text}')
            pc += ln
    else:
        pc = a.entry if a.entry is not None else a.org
        for _ in range(a.count):
            text, ln = d.dis(pc)
            raw = ' '.join(f'{d.b(pc + i):02X}' for i in range(ln))
            print(f'{pc:04X}: {raw:<12} {text}')
            pc += ln


if __name__ == '__main__':
    main()
