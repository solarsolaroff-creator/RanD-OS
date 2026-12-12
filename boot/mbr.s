/* RanD OS - boot sector (LBA 0) for the raw disk image.
   Loads stage 2 (4 sectors) from LBA 1 to 0x7E00 and jumps there.
   Real mode, BIOS INT 13h extensions (EDD).
*/
.code16
.section .text
.global _start
_start:
    cli
    xor %ax, %ax
    mov %ax, %es
    mov %ax, %ss
    mov $0x7C00, %sp
    mov $0x07C0, %ax        /* this sector lives at 0x7C00 */
    mov %ax, %ds
    sti

    mov %dl, (drive)

    xor %ah, %ah                 /* reset disk system */
    int $0x13
    jc  fail

    movw $0x0010, (dap)          /* DAP size */
    movw $0x0004, (dap+2)        /* 4 sectors = stage 2 */
    movw $0x7E00, (dap+4)        /* offset  */
    movw $0x0000, (dap+6)        /* segment */
    movl $1, (dap+8)             /* LBA 1   */
    movl $0, (dap+12)

    mov $dap, %si
    mov (drive), %dl
    mov $0x42, %ah
    int $0x13
    jc  fail

    ljmp $0x0000, $0x7E00

fail:
    mov $failmsg, %si
1:  lodsb
    test %al, %al
    jz  2f
    mov $0x0E, %ah
    mov $0x0007, %bx
    int $0x10
    jmp 1b
2:  cli
    hlt
    jmp 2b

failmsg:
    .asciz "RanD OS: disk read error"

.align 4
dap:
    .word 0, 0, 0, 0
    .long 0, 0

drive:
    .byte 0

/* ---- partition table: one active partition starting at LBA 2048 ---- */
.org 440
    .byte 0x80                   /* active */
    .byte 0x00, 0x02, 0x00       /* CHS start (unused by LBA BIOS) */
    .byte 0x0C                   /* type: FAT32 LBA */
    .byte 0xFE, 0xFF, 0xFF       /* CHS end */
    .long 2048                   /* first LBA */
    .long 0xFFFFFFFF             /* size: filled in by mkdisk.py */

.org 510
    .word 0xAA55
