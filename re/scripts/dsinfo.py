"""Look up data-segment (DS=3108) offsets of the original SLICKS.EXE.

usage: python3 -I re/scripts/dsinfo.py OFF [OFF ...]          which global contains OFF (+ initial bytes)
       python3 -I re/scripts/dsinfo.py --dump OFF LEN         hex dump + words, relocated far pointers resolved
       python3 -I re/scripts/dsinfo.py --init NAME            C initializer for a global from re/port/globals.tsv
       python3 -I re/scripts/dsinfo.py --code SEG:OFF LEN     hex dump of code bytes (e.g. CS-resident tables)
OFF/LEN are hex (with or without 0x). Bytes past the initialised data (0x%x) are zero (BSS).
Relocated words (segment fixups) are marked: 3108 = DS (far data pointer), other = code segment.
"""
import os, re, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXE = os.path.join(ROOT, 'ghidra/SLICKS_UNPACKED.EXE')
DS = 0x3108

d = open(EXE, 'rb').read()
hdr = struct.unpack('<H', d[8:10])[0] * 16
nrel, relofs = struct.unpack('<H', d[6:8])[0], struct.unpack('<H', d[0x18:0x1a])[0]
image = d[hdr:]
relocs = set()
for i in range(nrel):
    o, s = struct.unpack('<HH', d[relofs + 4 * i: relofs + 4 * i + 4])
    relocs.add((s - 0) * 16 + o)          # image offset of a fixed-up word (load seg 0 -> our 0x1000 base)
DSIMG = (DS - 0x1000) * 16
INIT_END = len(image) - DSIMG

def ds_bytes(off, n):
    b = bytearray(n)
    for i in range(n):
        p = DSIMG + off + i
        if p < len(image):
            b[i] = image[p]
    return bytes(b)

def is_reloc_ds(off):
    return (DSIMG + off) in {r - 0x10000 for r in ()} or (DSIMG + off - 0x10000 * 0) in relocs_img

# relocation entries are relative to the load segment; Ghidra loads at 0x1000, file image starts at seg 0
relocs_img = relocs
def reloc_at(off):
    return (DSIMG + off) in relocs_img

def load_globals():
    G = []
    p = os.path.join(ROOT, 're/port/globals.tsv')
    for l in open(p).read().splitlines()[1:]:
        f = l.split('\t')
        G.append(dict(off=int(f[0], 16), name=f[1], type=f[2], size=int(f[3]), max_len=int(f[4]),
                      owner=f[5], users=f[6], comment=f[7] if len(f) > 7 else ''))
    return G

def load_strings():
    S = {}
    for l in open(os.path.join(ROOT, 're/data/ds_strings.txt')).read().splitlines()[1:]:
        o, s = l.split('\t', 1); S[int(o, 16)] = s
    return S

def load_funcs():
    F = {}
    for l in open(os.path.join(ROOT, 're/export/protos.tsv')):
        e, n = l.split('\t')[:2]
        s, o = e.split(':'); F[(int(s, 16), int(o, 16))] = n
    return F

def describe_ptr(seg, off, G, S, F):
    if seg == DS:
        if off in S:
            return '"%s"' % S[off]
        for g in G:
            if g['off'] <= off < g['off'] + max(g['size'], 1):
                return '&%s+%d' % (g['name'], off - g['off'])
        return 'DS:%04x' % off
    n = F.get((seg, off))
    return n if n else '%04x:%04x (code)' % (seg, off)

def dump(off, n, G, S, F):
    b = ds_bytes(off, n)
    for i in range(0, n, 16):
        chunk = b[i:i + 16]
        print('%04x  %-48s %s' % (off + i, ' '.join('%02x' % x for x in chunk),
                                 ''.join(chr(x) if 32 <= x < 127 else '.' for x in chunk)))
    print('words:', ' '.join('%04x' % struct.unpack('<H', b[i:i + 2])[0] for i in range(0, n - 1, 2)))
    for i in range(0, n - 1):
        if reloc_at(off + i):
            seg = struct.unpack('<H', b[i:i + 2])[0] + 0x1000
            poff = struct.unpack('<H', ds_bytes(off + i - 2, 2))[0]
            print('  reloc @%04x: far ptr %04x:%04x -> %s' % (off + i - 2, seg, poff, describe_ptr(seg, poff, G, S, F)))
    if off + n > INIT_END:
        print('  (bytes from DS:%04x on are BSS = 0)' % INIT_END)

BASE = {'char': ('b', 1), 'uchar': ('B', 1), 'byte': ('B', 1), 'bool': ('B', 1), 'undefined1': ('B', 1),
        'short': ('h', 2), 'int': ('h', 2), 'ushort': ('H', 2), 'uint': ('H', 2), 'word': ('H', 2),
        'undefined2': ('H', 2), 'long': ('l', 4), 'ulong': ('L', 4), 'dword': ('L', 4), 'undefined4': ('L', 4)}

def c_init(g, G, S, F):
    t = g['type']
    dims = [int(x) for x in re.findall(r'\[(\d+)\]', t)]
    base = re.sub(r'\[\d+\]', '', t).strip()
    isptr = '*' in base
    if not isptr and base not in BASE:
        print('/* struct type %s: dump bytes with --dump %04x %x and write the initializer by hand */' % (base, g['off'], g['size']))
        dump(g['off'], g['size'], G, S, F)
        return
    esz = (2 if 'near' in base else 4) if isptr else BASE[base][1]
    count = 1
    for x in dims:
        count *= x
    vals = []
    for i in range(count):
        o = g['off'] + i * esz
        raw = ds_bytes(o, esz)
        if isptr and esz == 4:
            poff, seg = struct.unpack('<HH', raw)
            if reloc_at(o + 2):
                vals.append(describe_ptr(seg + 0x1000, poff, G, S, F))
            else:
                vals.append('0' if poff == 0 and seg == 0 else 'MK_FP(0x%04x,0x%04x)' % (seg, poff))
        else:
            fmt = 'H' if isptr else BASE[base][0]
            v = struct.unpack('<' + fmt, raw)[0]
            vals.append(str(v) if v < 10 or fmt in 'bhl' else hex(v))
    if g['off'] >= INIT_END:
        print('/* %s is BSS (zero-initialised) */' % g['name'])
    if base in ('char', 'uchar') and dims:
        n = dims[-1]
        rows = count // n
        lits = []
        for k in range(rows):
            raw = ds_bytes(g['off'] + k * n, n)
            txt = raw.split(b'\0')[0]
            if any(raw[len(txt):]) or any(c < 32 or c > 126 for c in txt):
                lits = None; break
            lits.append('"%s"' % txt.decode('latin1').replace('\\', '\\\\').replace('"', '\\"'))
        if lits is not None:
            if len(dims) == 1:
                print('%s = %s;' % (g['name'], lits[0]))
            else:
                print('%s = {%s};' % (g['name'], ', '.join(lits)))
            return
    if not dims:
        print('%s = %s;' % (g['name'], vals[0]))
        return
    # nest by dims
    def nest(vs, ds):
        if len(ds) == 1:
            return '{' + ', '.join(vs) + '}'
        step = len(vs) // ds[0]
        return '{' + ', '.join(nest(vs[k * step:(k + 1) * step], ds[1:]) for k in range(ds[0])) + '}'
    print('%s = %s;' % (g['name'], nest(vals, dims)))

def main():
    a = sys.argv[1:]
    if not a:
        print(__doc__ % INIT_END); return
    G, S, F = load_globals(), load_strings(), load_funcs()
    if a[0] == '--dump':
        dump(int(a[1], 16), int(a[2], 16), G, S, F); return
    if a[0] == '--code':
        s, o = a[1].split(':'); n = int(a[2], 16)
        p = (int(s, 16) - 0x1000) * 16 + int(o, 16)
        b = image[p:p + n]
        for i in range(0, n, 16):
            print('%s:%04x  %s' % (s, int(o, 16) + i, ' '.join('%02x' % x for x in b[i:i + 16])))
        print('words:', ' '.join('%04x' % struct.unpack('<H', b[i:i + 2])[0] for i in range(0, n - 1, 2)))
        return
    if a[0] == '--init':
        for g in G:
            if g['name'] == a[1]:
                c_init(g, G, S, F); return
        print('no global named', a[1]); return
    for x in a:
        off = int(x, 16)
        hit = [g for g in G if g['off'] <= off < g['off'] + max(g['size'], 1)]
        if off in S:
            print('%04x: string literal "%s"' % (off, S[off]))
        if not hit:
            prev = [g for g in G if g['off'] <= off]
            p = prev[-1] if prev else None
            print('%04x: no known global%s' % (off, (' (previous: %s @%04x size %d, max_len %d, owner %s)' %
                  (p['name'], p['off'], p['size'], p['max_len'], p['owner'])) if p else ''))
        for g in hit:
            print('%04x: %s+%d  type %s size %d (max_len %d) owner %s users %s  %s' % (
                off, g['name'], off - g['off'], g['type'], g['size'], g['max_len'], g['owner'], g['users'], g['comment']))
        dump(off, 16, G, S, F)

if __name__ == '__main__':
    main()
