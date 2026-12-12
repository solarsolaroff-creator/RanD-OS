import struct, sys
# Turn a linked ELF64 kernel into an ELF32 *container* with identical segment
# bytes, so QEMU's multiboot -kernel loader accepts it for local testing.
src, dst = sys.argv[1], sys.argv[2]
d = bytearray(open(src, 'rb').read())
(e_type, e_machine, e_ver, e_entry, e_phoff, e_shoff, e_flags,
 e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx) = \
    struct.unpack_from('<HHIQQQIHHHHHH', d, 16)
assert d[4] == 2, 'need ELF64 input'
assert e_phnum == 1
p_type, p_flags, p_off, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = \
    struct.unpack_from('<IIQQQQQQ', d, e_phoff)
out = bytearray(84)
out[0:4] = b'\x7fELF'
out[4] = 1  # 32-bit class
out[5] = 1
out[6] = 1
struct.pack_into('<HHIIIIIHHHHHH', out, 16,
                 2, 3, 1, e_entry, 52, 0, 0, 52, 32, 1, 40, 0, 0)
struct.pack_into('<IIIIIIII', out, 52,
                 p_type, p_off, p_vaddr & 0xFFFFFFFF, p_paddr & 0xFFFFFFFF,
                 p_filesz & 0xFFFFFFFF, p_memsz & 0xFFFFFFFF, p_flags, p_align)
# keep everything from 84 onwards, but drop the old 64-bit headers area
head = out + bytearray(max(0, 0x1000 - len(out)))
open(dst, 'wb').write(head + d[0x1000:])
print('wrote', dst, 'entry', hex(e_entry), 'memsz', hex(p_memsz))
