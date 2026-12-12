/* RanD OS - stage 2 loader for the raw disk image.
   Runs at 0x7E00 in real mode: prints a message, enables A20, reads the
   flat kernel image from disk into 0x10000.., switches to protected mode,
   copies it to 1 MiB, zeroes .bss and jumps to the kernel entry point.

   mkdisk.py patches: klba (dword), ksec (word), kentry/kfilesz/kmemsz
   (dwords) and the magic number below.
*/
.set MAGIC, 0x4B534944
.code16
.section .text
.global _start
_start:
    cli
    xor %ax, %ax
    mov %ax, %es
    mov %ax, %ss
    mov $0x7C00, %sp
    mov $0x07E0, %ax        /* stage 2 lives at 0x7E00 */
    mov %ax, %ds
    sti

    mov $loading, %si
    call puts

    /* ---- enable A20 (fast gate) ---- */
    in  $0x92, %al
    or  $0x02, %al
    and $0xFE, %al
    out %al, $0x92

    /* ---- read kernel into 0x10000 ---- */
    movl klba, %eax
    mov %eax, curlba
    mov ksec, %ecx
    movw $0x1000, %bx          /* destination segment (0x10000) */

read_loop:
    test %cx, %cx
    jz  read_done
    movw %cx, %ax
    cmp  $32, %ax
    jbe  1f
    mov  $32, %ax              /* max 32 sectors (16 KiB) per call */
1:  mov %ax, chunk

    movw $0x0010, (dap)
    movw %ax, (dap+2)
    movw $0x0000, (dap+4)
    movw %bx, (dap+6)
    movl curlba, %eax
    movl %eax, (dap+8)
    movl $0, (dap+12)

    mov $dap, %si
    mov $0x80, %dl
    mov $0x42, %ah
    int $0x13
    jc  fail

    movzwl chunk, %eax
    add %eax, curlba
    sub %ax, %cx
    mov %ax, %dx
    shl $5, %dx                /* sectors * 32 paragraphs */
    add %dx, %bx
    jmp read_loop

read_done:
    mov $starting, %si
    call puts

    /* ---- protected mode ---- */
    cli
    lgdt gdt_desc
    mov %cr0, %eax
    or  $0x01, %eax
    mov %eax, %cr0
    ljmp $0x08, $(pm_entry + 0x7E00)

.code32
pm_entry:
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    mov $0x18, %ax              /* FS: data segment based at 0x7E00 */
    mov %ax, %fs
    cld

    /* copy kernel from 0x10000 to 1 MiB */
    mov $0x10000, %esi
    mov $0x100000, %edi
    mov %fs:kfilesz, %ecx
    rep movsb

    /* zero .bss */
    mov $0x100000, %edi
    add %fs:kfilesz, %edi
    mov %fs:kmemsz, %ecx
    sub %fs:kfilesz, %ecx
    jbe  no_bss
    xor %eax, %eax
    rep stosb
no_bss:
    mov %fs:kentry, %eax
    jmp *%eax

.code16
puts:
    mov $0x0E, %ah
    mov $0x0007, %bx
2:  lodsb
    test %al, %al
    jz  3f
    int $0x10
    jmp 2b
3:  ret

fail:
    mov $errmsg, %si
    call puts
4:  cli
    hlt
    jmp 4b

/* ---- data ---- */
.align 4
curlba:  .long 0
chunk:   .word 0
dap:     .word 0,0,0,0
         .long 0,0

/* patched by mkdisk.py */
.align 4
kmagic:  .long MAGIC
klba:    .long 2048
ksec:    .long 128
kentry:  .long 0x100010
kfilesz: .long 0
kmemsz:  .long 0

loading:  .asciz "RanD OS: loading kernel from disk...\r\n"
starting: .asciz "RanD OS: starting...\r\n"
errmsg:   .asciz "RanD OS: kernel read error\r\n"

.align 8
gdt:
    .quad 0
    .quad 0x00CF9A000000FFFF     /* 0x08: code, base 0, 4 GiB */
    .quad 0x00CF92000000FFFF     /* 0x10: data, base 0, 4 GiB */
    .quad 0x00CF92007E00FFFF     /* 0x18: data, base 0x7E00 */
gdt_end:
gdt_desc:
    .word gdt_end - gdt - 1
    .long gdt + 0x7E00           /* linear address (stage 2 is at 0x7E00) */
