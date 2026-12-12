import struct, sys

# Flatten a relocatable ELF32 object (GAS/Clang, .code16) into raw bytes,
# resolving all internal relocations. Used for the RanD OS disk bootloader.
# Usage: python3 flat16.py in.o out.bin

inp, outp = sys.argv[1], sys.argv[2]
d = bytearray(open(inp, 'rb').read())
assert d[:4] == b'\x7fELF' and d[4] == 1, 'need ELF32 object'

(hdr) = struct.unpack_from('<HHIIIIIHHHHHH', d, 16)
e_shoff, e_shentsize, e_shnum, e_shstrndx = hdr[5], hdr[10], hdr[11], hdr[12]

shs = []
for i in range(e_shnum):
    off = e_shoff + i * e_shentsize
    shs.append(list(struct.unpack_from('<IIIIIIIIII', d, off)))
    # 0 name,1 type,2 flags,3 addr,4 offset,5 size,6 link,7 info,8 align,9 entsize

strtab = shs[e_shstrndx]
sdata = d[strtab[4]:strtab[4] + strtab[5]]


def name(i):
    n = shs[i][0]
    e = sdata.find(b'\x00', n)
    return sdata[n:e].decode(errors='ignore')


SHT_PROGBITS, SHT_SYMTAB, SHT_NOBITS, SHT_REL = 1, 2, 8, 9
SHF_ALLOC = 2

# layout: alloc PROGBITS sections in order
base = {}
blob = bytearray()
for i, sh in enumerate(shs):
    if sh[1] == SHT_PROGBITS and (sh[2] & SHF_ALLOC):
        base[i] = len(blob)
        blob += d[sh[4]:sh[4] + sh[5]]
    elif sh[1] == SHT_NOBITS:
        base[i] = len(blob)
        blob += bytearray(sh[5])

# symbols
syms = []
for sh in shs:
    if sh[1] != SHT_SYMTAB:
        continue
    st = shs[sh[6]]
    sd = d[st[4]:st[4] + st[5]]
    for j in range(sh[5] // sh[9]):
        o = sh[4] + j * sh[9]
        st_name, st_value, st_size, st_info, st_other, st_shndx = \
            struct.unpack_from('<IIIBBH', d, o)
        e = sd.find(b'\x00', st_name)
        nm = sd[st_name:e].decode(errors='ignore')
        syms.append((nm, st_value, st_shndx))


def symaddr(idx):
    nm, val, shndx = syms[idx]
    if shndx == 0:
        raise SystemExit('flat16: undefined symbol %r' % nm)
    if shndx >= 0xFF00:
        return val
    if shndx not in base:
        raise SystemExit('flat16: symbol %r in section %s' % (nm, name(shndx)))
    return base[shndx] + val


R_386_32, R_386_PC32, R_386_16, R_386_PC16, R_386_8, R_386_PC8 = 1, 2, 20, 21, 22, 23

for sh in shs:
    if sh[1] != SHT_REL:
        continue
    tgt = sh[7]          # sh_info: section being relocated
    if tgt not in base:
        continue
    for j in range(sh[5] // sh[9]):
        o = sh[4] + j * sh[9]
        r_off, r_info = struct.unpack_from('<II', d, o)
        rtype, rsym = r_info & 0xFF, r_info >> 8
        S = symaddr(rsym)
        P = base[tgt] + r_off
        at = base[tgt] + r_off
        if rtype == R_386_32:
            v = struct.unpack_from('<I', blob, at)[0]
            struct.pack_into('<I', blob, at, (S + v) & 0xFFFFFFFF)
        elif rtype == R_386_PC32:
            v = struct.unpack_from('<i', blob, at)[0]
            struct.pack_into('<i', blob, at, S + v - P)
        elif rtype == R_386_16:
            v = struct.unpack_from('<H', blob, at)[0]
            struct.pack_into('<H', blob, at, (S + v) & 0xFFFF)
        elif rtype == R_386_PC16:
            v = struct.unpack_from('<h', blob, at)[0]
            struct.pack_into('<h', blob, at, S + v - P)
        elif rtype == R_386_8:
            v = blob[at]
            blob[at] = (S + v) & 0xFF
        elif rtype == R_386_PC8:
            v = struct.unpack_from('<b', blob, at)[0]
            struct.pack_into('<b', blob, at, S + v - P)
        else:
            raise SystemExit('flat16: unsupported reloc %d (sym %s)' % (rtype, syms[rsym][0]))

open(outp, 'wb').write(blob)
print('flat16:', outp, len(blob), 'bytes')
