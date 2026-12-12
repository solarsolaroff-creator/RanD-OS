.section ".text.boot"
.global _start

_start:
    /* Read CPU id, stop secondary cores */
    mrs x1, mpidr_el1
    and x1, x1, #3
    cbz x1, 2f
1:  wfe
    b 1b
2:
    /* Set stack pointer */
    ldr x1, =_start
    mov sp, x1

    /* Clear BSS */
    ldr x1, =__bss_start
    ldr x2, =__bss_end
3:  cmp x1, x2
    bhs 4f
    str xzr, [x1], #8
    b 3b
4:
    bl kernel_main
5:  wfe
    b 5b
