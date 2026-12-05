"""Generate the shared scaffolding for the Open Watcom port.

Inputs : re/export/{protos.tsv,dsrefs.tsv,c/*.c}, re/data/structs/*.json, re/port/modules.tsv
Outputs: re/port/globals.tsv           every DS global used by game code, with owner module
         src/watcom/types.h                typedefs + game structs (from re/data/structs)
         src/watcom/<module>.h             prototypes + externs of the module's owned globals
         src/watcom/slicks.h               umbrella header (types.h, bcompat.h, all module headers)

Module headers are only (re)generated when they don't exist yet, unless --force-headers is given,
because porting agents edit them afterwards.

Run from repo root:  python3 -I re/scripts/gen_port.py [--force-headers]
"""
import glob, json, os, re, struct, sys
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, 'src/watcom')
EXP = os.path.join(ROOT, 're/export')
RTL_STRUCTS = {'FILE', 'ffblk', 'date', 'dostime', 'VIDEOREC', 'FarHeapBlock'}
BASE_SIZE = {'void': 0, 'char': 1, 'uchar': 1, 'byte': 1, 'short': 2, 'ushort': 2, 'int': 2, 'uint': 2,
             'long': 4, 'ulong': 4, 'word': 2, 'dword': 4, 'bool': 1, 'float': 4, 'double': 8,
             'undefined1': 1, 'undefined2': 2, 'undefined4': 4, 'undefined': 2}

# ---------------------------------------------------------------- type parsing
def parse_type(t):
    """'byte far *[4][17]' / 'uchar __near *' / 'char[21]' -> (base, ptrs list ('far'|'near'), dims)"""
    t = t.strip()
    dims = [int(x) for x in re.findall(r'\[(\d+)\]', t)]
    t = re.sub(r'\[\d+\]', '', t).replace('__near', 'near').replace('__far', 'far')
    toks = t.replace('*', ' * ').split()
    base, ptrs, quals = [], [], None
    for w in toks:
        if w in ('far', 'near'):
            quals = w
        elif w == '*':
            ptrs.append(quals or 'far'); quals = None
        else:
            base.append(w)
    b = ' '.join(base).replace('struct ', '').replace('const ', '')
    b = {'unsigned char': 'uchar', 'unsigned int': 'uint', 'unsigned long': 'ulong',
         'unsigned short': 'ushort', 'undefined': 'undefined2'}.get(b, b)
    return b, ptrs, dims

def c_decl(t, name):
    b, ptrs, dims = parse_type(t)
    stars = ''.join('__near *' if p == 'near' else '*' for p in ptrs)
    return '%s %s%s%s' % (b, stars, name, ''.join('[%d]' % d for d in dims))

def type_size(t, structs):
    b, ptrs, dims = parse_type(t)
    if ptrs:
        n = 2 if ptrs[-1] == 'near' else 4
    else:
        n = BASE_SIZE.get(b, structs.get(b, {}).get('size'))
        if n is None:
            return None
    for d in dims:
        n *= d
    return n

# ---------------------------------------------------------------- inputs
def load():
    mods = {}
    for l in open(os.path.join(ROOT, 're/port/modules.tsv')).read().splitlines()[1:]:
        e, n, m, a = l.split('\t'); mods[e] = (n, m, a)
    protos = {}
    for l in open(os.path.join(EXP, 'protos.tsv')):
        e, n, conv, p = l.rstrip('\n').split('\t'); protos[e] = (n, conv, p)
    structs, sglobals = {}, {}
    for f in sorted(glob.glob(os.path.join(ROOT, 're/data/structs/*.json'))):
        d = json.load(open(f))
        for s in d.get('structs', []):
            structs[s['name']] = s
        for g in d.get('globals', []):
            if 'type' in g:  # JSON syntax: bare '*' is near, 'far *' is far
                g['type'] = re.sub(r'(?<!far )\*', '__near *', g['type'])
            if g['address'].startswith('3108:'):
                sglobals[int(g['address'][5:], 16)] = g
    dsrefs = {}
    for l in open(os.path.join(EXP, 'dsrefs.tsv')).read().splitlines()[1:]:
        off, label, typ, ln, fns = l.split('\t')
        dsrefs[int(off, 16)] = (label, typ, int(ln) if ln else 0, fns.split(',') if fns else [])
    return mods, protos, structs, sglobals, dsrefs

def string_offsets():
    s = set()
    for l in open(os.path.join(ROOT, 're/data/ds_strings.txt')).read().splitlines()[1:]:
        s.add(int(l.split('\t')[0], 16))
    return s

# ---------------------------------------------------------------- globals table
def build_globals(mods, structs, sglobals, dsrefs):
    """name/type/size/users for every DS global that game (non-1000) code touches."""
    G = {}  # off -> dict
    for off, g in sglobals.items():
        G[off] = dict(name=g['name'], type=g.get('type', 'uchar'), comment=g.get('comment', ''),
                      size=type_size(g.get('type', 'uchar'), structs) or 1, users=Counter())
    strings = string_offsets()
    name2off = {v['name']: k for k, v in G.items()}
    # references found by Ghidra
    for off, (label, typ, ln, fns) in dsrefs.items():
        if off not in G:
            if label.startswith('s_') or (off in strings and not label.startswith(('DAT_', '_DAT_'))):
                continue  # string literal -> inlined at use site
            t = typ or 'uchar'
            if t in ('undefined1', 'undefined2', 'undefined4'):
                t = {'undefined1': 'uchar', 'undefined2': 'uint', 'undefined4': 'ulong'}[t]
            G[off] = dict(name='g_%04x' % off, type=t, comment='', size=ln or type_size(t, structs) or 1,
                          users=Counter())
        for e in fns:
            if e in mods:
                G[off]['users'][mods[e][1]] += 1
    # textual references in decompiled C (named globals + DAT_3108_xxxx)
    tok = re.compile(r'\b(g_[A-Za-z0-9_]+|_?DAT_3108_([0-9a-f]{4}))\b')
    for e, (n, m, a) in mods.items():
        src = open(os.path.join(EXP, 'c', e.replace(':', '_') + '.c')).read()
        for mt in set(tok.findall(src)):
            off = int(mt[1], 16) if mt[1] else name2off.get(mt[0])
            if off is None or off not in G:
                continue
            G[off]['users'][m] += 1
    # drop globals that no game module uses (CRT-only)
    G = {k: v for k, v in G.items() if v['users']}
    # compute max extent (gap to next global) for sizing unknown arrays
    offs = sorted(G)
    for i, o in enumerate(offs):
        G[o]['max_len'] = (offs[i + 1] - o) if i + 1 < len(offs) else 0x10000 - o
        G[o]['owner'] = sorted(G[o]['users'].items(), key=lambda kv: (-kv[1], kv[0]))[0][0]
        forced = owner_override(o, G[o]['name'])
        if forced:
            G[o]['owner'] = forced
    return G

# subsystem globals belong to the subsystem even if game code uses them more
PREFIX_OWNER = [('g_x_', 'xlib'), ('g_sb_', 'sound'), ('g_gus_', 'sound'), ('g_snd_', 'sound'),
                ('g_sample', 'sound'), ('g_voice', 'sound'), ('g_music', 'music'), ('g_xms_img', 'xmsimg'),
                ('g_xms', 'xms'), ('g_kbd', 'kbd'), ('g_key_last', 'kbd'), ('g_bios_tick', 'kbd'),
                ('g_font', 'font'), ('g_help', 'help'), ('g_timer', 'timer'), ('g_joy', 'joymouse'),
                ('g_mouse', 'joymouse'), ('g_res_', 'resfile'), ('g_sprite', 'sprite'), ('g_palette', 'palette'),
                ('g_vesa', 'vesa'), ('g_bmp', 'screenshot'), ('g_top10', 'top10')]

def owner_override(off, name):
    if 0x1d28 <= off < 0x1d9c:
        return 'xlib'
    for p, m in PREFIX_OWNER:
        if name.startswith(p):
            return m
    return None

# ---------------------------------------------------------------- emit
def emit_types(structs):
    out = ['/* Generated by re/scripts/gen_port.py from re/data/structs - shared types. */',
           '#ifndef TYPES_H', '#define TYPES_H', '',
           '/* Ghidra-style base types used throughout the port */',
           'typedef unsigned char  uchar;', 'typedef unsigned char  byte;',
           'typedef unsigned short ushort;', 'typedef unsigned int   uint;',
           'typedef unsigned long  ulong;', 'typedef unsigned int   word;',
           'typedef unsigned long  dword;', 'typedef unsigned char  bool;',
           'typedef unsigned char  undefined1;', 'typedef unsigned int   undefined2;',
           'typedef unsigned long  undefined4;', '',
           '#pragma pack(__push, 1)', '']
    names = [s for s in structs if s not in RTL_STRUCTS]
    done, order = set(), []
    def visit(n):
        if n in done or n not in structs:
            return
        done.add(n)
        for f in structs[n]['fields']:
            visit(parse_type(f['type'])[0])
        order.append(n)
    for n in names:
        visit(n)
    for n in order:
        s = structs[n]
        out.append('/* %s */' % s.get('comment', '').replace('*/', '* /'))
        out.append('typedef struct %s {' % n)
        pos = 0
        for f in sorted(s['fields'], key=lambda f: f['offset']):
            if f['offset'] > pos:
                out.append('    uchar _pad%02x[%d];' % (pos, f['offset'] - pos))
            c = (' /* %s */' % f['comment'].replace('*/', '* /')) if f.get('comment') else ''
            out.append('    %s; /* +%02x */%s' % (c_decl(f['type'], f['name']), f['offset'], c))
            pos = f['offset'] + type_size(f['type'], structs)
        if pos < s['size']:
            out.append('    uchar _pad%02x[%d];' % (pos, s['size'] - pos))
        out.append('} %s;' % n)
        out.append('typedef char _size_check_%s[(sizeof(%s) == %d) ? 1 : -1];' % (n, n, s['size']))
        out.append('')
    out += ['#pragma pack(__pop)', '', '#endif', '']
    return '\n'.join(out)

def emit_module_header(mod, funcs, globs):
    g = mod.upper() + '_H'
    out = ['/* %s.h - generated by re/scripts/gen_port.py; owned and edited by the module porter. */' % mod,
           '#ifndef ' + g, '#define ' + g, '']
    if globs:
        out.append('/* globals owned by %s.c (DS offset in original) */' % mod)
        for off, v in globs:
            c = (' ' + v['comment'].replace('*/', '* /')) if v['comment'] else ''
            out.append('extern %s; /* DS:%04x%s */' % (c_decl(v['type'], v['name']), off, c))
        out.append('')
    out.append('/* functions (original address) */')
    for e, n, p in funcs:
        out.append('%s; /* %s */' % (p, e))
    out += ['', '#endif', '']
    return '\n'.join(out)

def main():
    force = '--force-headers' in sys.argv
    mods, protos, structs, sglobals, dsrefs = load()
    G = build_globals(mods, structs, sglobals, dsrefs)
    with open(os.path.join(ROOT, 're/port/globals.tsv'), 'w') as o:
        o.write('dsoff\tname\ttype\tsize\tmax_len\towner\tusers\tcomment\n')
        for off in sorted(G):
            v = G[off]
            o.write('%04x\t%s\t%s\t%d\t%d\t%s\t%s\t%s\n' % (off, v['name'], v['type'], v['size'], v['max_len'],
                    v['owner'], ','.join('%s:%d' % kv for kv in v['users'].most_common()), v['comment']))
    os.makedirs(SRC, exist_ok=True)
    open(os.path.join(SRC, 'types.h'), 'w').write(emit_types(structs))
    bymod = defaultdict(list)
    for e, (n, m, a) in mods.items():
        bymod[m].append((e, n, protos[e][2]))
    gbymod = defaultdict(list)
    for off in sorted(G):
        gbymod[G[off]['owner']].append((off, G[off]))
    allmods = sorted(set(bymod) | set(gbymod))
    for m in allmods:
        p = os.path.join(SRC, m + '.h')
        if force or not os.path.exists(p):
            open(p, 'w').write(emit_module_header(m, bymod[m], gbymod[m]))
    hdr = ['/* slicks.h - umbrella header: include this from every module. Generated by gen_port.py. */',
           '#ifndef SLICKS_H', '#define SLICKS_H', '',
           '#include <stdio.h>', '#include <stdlib.h>', '#include <string.h>', '#include <conio.h>',
           '#include <dos.h>', '#include <i86.h>', '#include <malloc.h>', '',
           '#include "types.h"', '#include "bcompat.h"', '']
    hdr += ['#include "%s.h"' % m for m in allmods]
    hdr += ['', '#endif', '']
    open(os.path.join(SRC, 'slicks.h'), 'w').write('\n'.join(hdr))
    print('globals', len(G), 'modules', len(allmods), Counter(v['owner'] for v in G.values()).most_common())

if __name__ == '__main__':
    main()
