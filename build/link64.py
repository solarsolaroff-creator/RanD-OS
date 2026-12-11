import struct, sys

# Minimal ELF64 linker for the RanD OS x86-64 kernel (no libc, no lld).
# Usage: python3 link64.py out.elf in1.o [in2.o ...]
# Layout follows linker64.ld: base 1 MiB, 4K-aligned groups, one PT_LOAD.

outp = sys.argv[1]
inputs = sys.argv[2:]
E = '<'
base = 0x100000

SHT_PROGBITS, SHT_SYMTAB, SHT_NOBITS, SHT_RELA = 1, 2, 8, 4
SHF_ALLOC = 2

secs = []        # {'obj','sname','data','size','addralign','la'}
relocs = []      # (target_sec, offset, symref, type, addend, symname)
global_defs = {}  # name -> ('sec', section, off) | ('abs', value)
named = []        # (name, section, off)


def parse(path):
    d = bytearray(open(path, 'rb').read())
    hdr = struct.unpack_from(E + 'HHIQQQIHHHHHH', d, 16)
    e_shoff, e_shentsize, e_shnum, e_shstrndx = hdr[5], hdr[10], hdr[11], hdr[12]
    shs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        shs.append(struct.unpack_from(E + 'IIQQQQIIQQ', d, off))
    strtab = shs[e_shstrndx]
    sd = d[strtab[4]:strtab[4] + strtab[5]]

    def sname(sh):
        n = sh[0]
        e = sd.find(b'\x00', n)
        return sd[n:e].decode(errors='ignore')

    return d, shs, sname


for path in inputs:
    d, shs, sname = parse(path)
    # register alloc sections
    secmap = {}
    for i, sh in enumerate(shs):
        if sh[1] in (SHT_PROGBITS, SHT_NOBITS) and (sh[2] & SHF_ALLOC):
            data = bytearray(sh[5]) if sh[1] == SHT_NOBITS else bytearray(d[sh[4]:sh[4] + sh[5]])
            s = {'obj': path, 'sname': sname(sh), 'data': data, 'size': sh[5],
                 'addralign': sh[8] or 1, 'la': None}
            secs.append(s)
            secmap[i] = s

    # symbols
    local = []
    for sh in shs:
        if sh[1] != SHT_SYMTAB:
            continue
        ss = shs[sh[6]]
        symstr = d[ss[4]:ss[4] + ss[5]]
        for j in range(sh[5] // sh[9]):
            o = sh[4] + j * sh[9]
            nm_i, info, other, ndx, val, sz = struct.unpack_from(E + 'IBBHQQ', d, o)
            k = symstr.find(b'\x00', nm_i)
            nm = symstr[nm_i:k].decode(errors='ignore')
            local.append({'name': nm, 'shndx': ndx, 'value': val, 'bind': info >> 4})

    def ref(sym):
        if sym['shndx'] == 0:
            return ('undef', sym['name'])
        if sym['shndx'] >= 0xFF00:
            return ('abs', sym['value'])
        sec = secmap.get(sym['shndx'])
        if sec is None:
            return ('abs', sym['value'])
        return ('sec', sec, sym['value'])

    for symb in local:
        if symb['shndx'] == 0:
            continue
        r = ref(symb)
        if r[0] == 'sec' and symb['name']:
            global_defs.setdefault(symb['name'], r)
            named.append((symb['name'], r[1], r[2]))

    for sh in shs:
        if sh[1] != SHT_RELA:
            continue
        tgt = secmap.get(sh[7])
        if tgt is None:
            continue
        for j in range(sh[5] // sh[9]):
            o = sh[4] + j * sh[9]
            r_off, r_info, r_add = struct.unpack_from(E + 'QQq', d, o)
            rtype = r_info & 0xFFFFFFFF
            rsi = r_info >> 32
            rsym = ref(local[rsi]) if rsi < len(local) else ('undef', '?')
            nm = local[rsi]['name'] if rsi < len(local) else '?'
            relocs.append((tgt, r_off, rsym, rtype, r_add, nm))

# ---- layout ----
groups = [['.multiboot', '.text'],
          ['.rodata', '.rodata.str1.1', '.rodata.str1.4', '.rodata.cst8', '.rodata.cst16'],
          ['.data'], ['.bss']]
placed = set()
addr = base
for g in groups:
    addr = (addr + 0xFFF) & ~0xFFF
    for nm in g:
        for s in secs:
            if s['sname'] == nm and id(s) not in placed:
                a = s['addralign']
                addr = (addr + a - 1) & ~(a - 1)
                s['la'] = addr
                placed.add(id(s))
                addr += s['size']
for s in secs:
    if id(s) not in placed:
        a = s['addralign']
        addr = (addr + a - 1) & ~(a - 1)
        s['la'] = addr
        placed.add(id(s))
        addr += s['size']
end_addr = addr


def symaddr(r):
    if r is None:
        return None
    if r[0] == 'sec':
        return None if r[1]['la'] is None else r[1]['la'] + r[2]
    if r[0] == 'abs':
        return r[1]
    d = global_defs.get(r[1])
    if d is None:
        return None
    if d[0] == 'sec':
        return None if d[1]['la'] is None else d[1]['la'] + d[2]
    return d[1]


# ---- relocations ----
for (tgt, off, rsym, rtype, add, nm) in relocs:
    S = symaddr(rsym)
    if S is None:
        print('linker: undefined symbol', repr(nm))
        sys.exit(1)
    P = tgt['la'] + off
    data = tgt['data']
    if rtype == 1:          # R_X86_64_64
        struct.pack_into(E + 'Q', data, off, (S + add) & 0xFFFFFFFFFFFFFFFF)
    elif rtype in (2, 4):   # PC32 / PLT32
        struct.pack_into(E + 'i', data, off, S + add - P)
    elif rtype == 10:       # R_X86_64_32
        v = S + add
        assert 0 <= v <= 0xFFFFFFFF, 'R_X86_64_32 overflow: ' + nm
        struct.pack_into(E + 'I', data, off, v)
    elif rtype == 11:       # R_X86_64_32S
        v = S + add
        assert -0x80000000 <= v <= 0x7FFFFFFF, 'R_X86_64_32S overflow: ' + nm
        struct.pack_into(E + 'i', data, off, v)
    else:
        print('linker: unsupported reloc type', rtype, 'sym', nm)
        sys.exit(1)

# ---- entry ----
entry_sec = entry_off = None
for (nm, sec, off) in named:
    if nm == '_start':
        entry_sec, entry_off = sec, off
if entry_sec is None or entry_sec['la'] is None:
    print('linker: no _start')
    sys.exit(1)
entry = entry_sec['la'] + entry_off

# ---- write ELF64 ----
load = [s for s in secs if s['size'] > 0]
load.sort(key=lambda s: s['la'])
min_addr = load[0]['la']
base_file_off = 0x1000
total = base_file_off + (max(s['la'] + s['size'] for s in load) - min_addr)
out = bytearray(total)
for s in load:
    fo = base_file_off + (s['la'] - min_addr)
    out[fo:fo + len(s['data'])] = s['data']

ehsz, phsz, phnum = 64, 56, 1
out[0:4] = b'\x7fELF'
out[4] = 2
out[5] = 1
out[6] = 1
out[7] = 0
struct.pack_into(E + 'HHIQQQIHHHHHH', out, 16,
                 2, 62, 1, entry, ehsz, 0, 0, ehsz, phsz, phnum, 64, 0, 0)
p_vaddr = min_addr - base_file_off
struct.pack_into(E + 'IIQQQQQQ', out, ehsz,
                 1, 7, 0, p_vaddr, p_vaddr, len(out), len(out), 0x1000)

open(outp, 'wb').write(out)
print('linked', outp, 'entry=', hex(entry), 'vaddr=', hex(p_vaddr),
      'size=', len(out), 'end=', hex(end_addr))
