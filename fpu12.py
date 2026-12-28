#!/usr/bin/env python3
"""fpu12.py IN.s OUT.s: rewrites a 68080 asm file for V4 cores from 12969 on.

Those cores run the old FPU only on fp0-fp7 and two-operand; e0-e23 and the three-operand forms
give wrong results without a trap. The new FPU ($FCxx, sheet NEWFPU of CPUTest/decoder_cpu_12.ods)
has three operands and F0-F31, F0-F7 being fp0-fp7. vasm doesn't know it, so every FPU instruction
that names a register becomes dc.w, with the source text as its comment. eN is F(N+8).

    word 1  $FC00 | A<<8 | B<<7 | D<<6 | <ea>     A/B/D: bit 4 of the ea/B/D register
    word 2  B<<12 | D<<8 | R FF op5               R FF: 0 00 long, 0 01 single, 0 10 double, 1 11 register
    op5     1 Fload <ea>,B   2 Fstore B,<ea>   8 FADD  9 FSUB  11 FMUL  12 FDIV   (D = B op <ea>)
            13 one-operand group, B field = 0 FSQRT 1 FNEG 2 FABS 3 FCMP 4 FTST 5 FINT 6 FINTRZ, D = destination

Public symbols get the suffix V12 and includes of raster/*.inc point at v12/raster/, so the copy links
beside the original. fmovem, fpcr/fpsr moves, fbcc, fscc and two-operand instructions on fp0-fp7 alone are
left to the old FPU. --forms lists the
instruction forms used instead of writing a file."""
import re, sys

OPS = {'fadd': 8, 'fsub': 9, 'fmul': 11, 'fdiv': 12}
ONE = {'fsqrt': 0, 'fneg': 1, 'fabs': 2, 'fint': 5, 'fintrz': 6}
FMT = {'l': 0x00, 's': 0x20, 'd': 0x40}
FR = 0xE0
FCMP_BANK_D = True		# FCMP's second register is in the D field; which bank bit extends it is unproven
KEEP = re.compile(r'fmovem|fb[a-z]+|fs(f|t|eq|ne|gt|ge|lt|le|gl|gle|ngt|nge|nlt|nle|ngl|ngle|ogt|oge|olt|ole|ogl|or|un|ueq|ugt|uge|ult|ule|sf|st|seq|sne)$|fnop')

class Skip(Exception): pass

def split_ops(s):
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch == '(': depth += 1
        if ch == ')': depth -= 1
        if ch == ',' and depth == 0: out.append(cur.strip()); cur = ''
        else: cur += ch
    return out + [cur.strip()]

def reg(t):
    m = re.fullmatch(r'(fp|e)(\d+)', t)
    if not m: return None
    n = int(m.group(2))
    if n > (7 if m.group(1) == 'fp' else 23): raise ValueError('register ' + t)
    return n if m.group(1) == 'fp' else n + 8

def ea(t, size):
    """-> (form name, 6-bit ea field, extension as dc operands)"""
    m = re.fullmatch(r'd([0-7])', t)
    if m: return 'Dn', int(m.group(1)), []
    m = re.fullmatch(r'\(a([0-7])\)\+', t)
    if m: return '(An)+', 0x18 | int(m.group(1)), []
    m = re.fullmatch(r'-\(a([0-7])\)', t)
    if m: return '-(An)', 0x20 | int(m.group(1)), []
    m = re.fullmatch(r'\(a([0-7])\)', t)
    if m: return '(An)', 0x10 | int(m.group(1)), []
    m = re.fullmatch(r'(.*)\(a([0-7]),([da])([0-7])(?:\.([wl]))?(?:\*([1248]))?\)', t)
    if m:
        d, an, k, xn, sz, sc = m.groups()
        brief = (k == 'a') << 15 | int(xn) << 12 | (sz == 'l') << 11 | {None: 0, '1': 0, '2': 1, '4': 2, '8': 3}[sc] << 9
        return '(An,Xn)', 0x30 | int(an), ['dc.w $%04x+((%s)&$ff)' % (brief, d or '0')]
    m = re.fullmatch(r'(.+)\(a([0-7])\)', t)
    if m: return 'd16(An)', 0x28 | int(m.group(2)), ['dc.w ' + m.group(1)]
    m = re.fullmatch(r'#(.+)', t)
    if m: return '#imm', 0x3C, ['dc.l ' + m.group(1)] if size != 'd' else None
    raise ValueError('operand ' + t)

def enc(op, fmt, eaf, b, d=0, eabank=0):
    return ['dc.w $%04x,$%04x' % (0xFC00 | eabank << 8 | (b >> 4) << 7 | (d >> 4) << 6 | eaf,
                                    (b & 15) << 12 | (d & 15) << 8 | fmt | op)]

def source(t, size):
    """An <ea> source: a register, or memory/immediate/Dn in the given size -> (form, fmt, ea field, bank, extension)"""
    r = reg(t)
    if r is not None:
        if size: raise ValueError('size on a register operand')
        return 'F', FR, r & 15, r >> 4, []
    if size == 'w':
        if not t.startswith('#'): raise ValueError('.w memory operand')
        size = 'l'								# no word format: the immediate is stored as a long
    if size not in FMT: raise ValueError('size .' + size)
    form, f, ext = ea(t, size)
    if ext is None: raise ValueError('operand ' + t)
    return form + '.' + size, FMT[size], f, 0, ext

def translate(mn, ops, forms):
    base, _, size = mn.partition('.')
    if KEEP.fullmatch(base) or any(o in ('fpcr', 'fpsr', 'fpiar') for o in ops): raise Skip
    if len(ops) <= 2 and not any(re.fullmatch(r'e\d+', o) for o in ops): raise Skip	# two-operand on fp0-fp7 still works
    single = False
    if base not in ('fsub', 'fsqrt') and re.fullmatch(r'f[sd](move|add|sub|mul|div|neg|abs|sqrt)', base):
        base = 'f' + base[2:]; single = True	# nothing in the new set rounds to single
    r = [reg(o) for o in ops]
    def note(s): forms[s] = forms.get(s, 0) + 1
    if base in ('fmove', 'fmoverz') and len(ops) == 2:
        if r[1] is not None and base == 'fmove':
            form, fmt, f, bank, ext = source(ops[0], size)
            note('Fload ' + form)
            return enc(1, fmt, f, r[1], 0, bank) + ext
        if r[0] is not None and r[1] is None:
            if size not in FMT: raise ValueError('size .' + size)
            form, f, ext = ea(ops[1], size)
            if form == '#imm': raise ValueError('store to immediate')
            note('Fstore%s %s.%s' % ('' if size != 'l' else ' (rz)' if base == 'fmoverz' else ' (fpcr)', form, size))
            return enc(2, FMT[size], f, r[0]) + ext
    if base in OPS and len(ops) in (2, 3) and r[-1] is not None and (len(ops) == 2 or r[1] is not None):
        form, fmt, f, bank, ext = source(ops[0], size)
        note('%s %s' % (base.upper(), form))
        return enc(OPS[base], fmt, f, r[-2] if len(ops) == 3 else r[-1], r[-1], bank) + ext
    if base in ONE and len(ops) in (1, 2) and r[-1] is not None:
        form, fmt, f, bank, ext = source(ops[0], size)
        note('%s %s' % (base.upper(), form))
        return enc(13, fmt, f, ONE[base], r[-1], bank) + ext
    if base == 'fcmp' and len(ops) == 2 and r[1] is not None:
        form, fmt, f, bank, ext = source(ops[0], size)
        note('FCMP ' + form)
        w = enc(13, fmt, f, 3, r[1], bank)
        if not FCMP_BANK_D and r[1] > 15: w = ['dc.w $%04x,$%s' % (int(w[0][6:10], 16) ^ 0xC0, w[0][12:])]
        return w + ext
    if base == 'ftst' and len(ops) == 1:
        form, fmt, f, bank, ext = source(ops[0], size)
        note('FTST ' + form)
        return enc(13, fmt, f, 4, 0, bank) + ext
    raise ValueError('no rule')

def publics(lines):
    return {m.group(1) for l in lines for m in [re.match(r'\s+public\s+(_\w+)', l)] if m}

def main(argv):
    listing = '--forms' in argv
    args = [a for a in argv if a != '--forms']
    if len(args) != (1 if listing else 2): sys.exit(__doc__)
    src = args[0]
    lines = open(src).read().split('\n')
    pub = publics(lines)
    forms, out = {}, []
    for ln, line in enumerate(lines, 1):
        code, sep, comment = line.partition(';')
        if pub: code = re.sub(r'\b(_\w+)\b', lambda m: m.group(1) + 'V12' if m.group(1) in pub else m.group(1), code)
        code = re.sub(r'(include\s+")raster/(\w+\.inc")', r'\1v12/raster/\2', code)
        m = re.match(r'(\s+)(f[a-z]+(?:\.[a-z])?)\s+(\S.*?)\s*$', code)
        if m:
            try:
                w = translate(m.group(2), split_ops(m.group(3)), forms)
                out.append('%s%s\t; %s' % (m.group(1), ('\n' + m.group(1)).join(w), ' '.join(line.split())))
                continue
            except Skip: pass
            except ValueError as e:
                sys.exit('%s:%d: %s: %s' % (src, ln, e, code.strip()))
        out.append(code + sep + comment)
    if listing:
        for k in sorted(forms): print('%5d  %s' % (forms[k], k))
    else:
        open(args[1], 'w').write('\n'.join(out))

if __name__ == '__main__':
    main(sys.argv[1:])
