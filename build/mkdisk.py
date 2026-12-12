import struct, sys, subprocess, os

# Build a bootable raw disk image for RanD OS.
# Usage: python3 mkdisk.py kernel.elf out.img [size_mb]
#   mbr.bin / stage2.bin must already be produced by flat16.py

KERNEL, OUT = sys.argv[1], sys.argv[2]
SIZE_MB = int(sys.argv[3]) if len(sys.argv) > 3 else 16
HERE = os.path.dirname(os.path.abspath(__file__))
MBR = os.path.join(HERE, 'mbr.bin')
STAGE2 = os.path.join(HERE, 'stage2.bin')

SEC = 512
KERNEL_LBA = 2048

# ---- kernel: entry, file size, memory size, flat contents ----
d = open(KERNEL, 'rb').read()
assert d[:4] == b'\x7fELF'
if d[4] == 2:
    (e_type, e_machine, e_ver, e_entry, e_phoff, e_shoff, e_flags, e_ehsize,
     e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx) = \
        struct.unpack_from('<HHIQQQIHHHHHH', d, 16)
    fmt, pfmt = '<IIQQQQQQ', '<HHIIQQQQ'
else:
    (e_type, e_machine, e_ver, e_entry, e_phoff, e_shoff, e_flags, e_ehsize,
     e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx) = \
        struct.unpack_from('<HHIIIIIHHHHHH', d, 16)
    fmt, pfmt = '<IIIIIIII', '<HHIIIIII'

segs = []
for i in range(e_phnum):
    ph = struct.unpack_from(fmt, d, e_phoff + i * e_phentsize)
    if ph[0] != 1:          # PT_LOAD
        continue
    if d[4] == 2:
        p_off, p_vaddr, p_paddr, p_filesz, p_memsz = ph[2], ph[3], ph[4], ph[5], ph[6]
    else:
        p_off, p_vaddr, p_paddr, p_filesz, p_memsz = ph[1], ph[2], ph[3], ph[4], ph[5]
    segs.append((p_vaddr, p_off, p_filesz, p_memsz))

BASE = 0x100000                 # kernel load address (stage 2 copies here)
END = max(s[0] + s[3] for s in segs)
if e_entry < BASE:
    raise SystemExit('mkdisk: entry below 1 MiB')
flat = bytearray(END - BASE)
for vaddr, off, fsz, memsz in segs:
    start = max(vaddr, BASE)
    skip = start - vaddr
    if skip >= fsz:
        continue
    flat[start - BASE:start - BASE + (fsz - skip)] = d[off + skip:off + fsz]

entry_off = e_entry - BASE
filesz = len(flat)
memsz = END - BASE

# ---- bootloader sectors ----
mbr = bytearray(open(MBR, 'rb').read())
stage2 = bytearray(open(STAGE2, 'rb').read())
assert len(mbr) == 512, 'mbr must be exactly 512 bytes, got %d' % len(mbr)
assert len(stage2) <= 4 * SEC, 'stage2 too big: %d' % len(stage2)
stage2 += bytearray(4 * SEC - len(stage2))

# ---- disk geometry ----
total_sectors = SIZE_MB * 1024 * 1024 // SEC
ksec = (filesz + SEC - 1) // SEC
part_sectors = total_sectors - KERNEL_LBA
if KERNEL_LBA + ksec + 8 > total_sectors:
    raise SystemExit('image too small for kernel')
if filesz > 0x8F000:
    raise SystemExit('kernel too big for the boot buffer: %d bytes' % filesz)

# partition entry (offset 446): active, type 0x0C, first LBA, size
struct.pack_into('<B3sB3sII', mbr, 440,
                 0x80, b'\x00\x02\x00', 0x0C, b'\xfe\xff\xff',
                 KERNEL_LBA, part_sectors)

# ---- patch stage2 constants (after the magic dword) ----
MAGIC = struct.pack('<I', 0x4B534944)
i = stage2.find(MAGIC)
if i < 0:
    raise SystemExit('mkdisk: stage2 magic not found')
struct.pack_into('<IIIII', stage2, i + 4,
                 KERNEL_LBA, ksec, BASE + entry_off, filesz, memsz)

# ---- assemble image ----
img = bytearray(total_sectors * SEC)
img[0:SEC] = mbr
img[SEC:SEC + 4 * SEC] = stage2
start = KERNEL_LBA * SEC
img[start:start + filesz] = flat
open(OUT, 'wb').write(img)
print('mkdisk: %s  %d MiB  entry=%#x filesz=%d memsz=%d ksec=%d'
      % (OUT, SIZE_MB, BASE + entry_off, filesz, memsz, ksec))
