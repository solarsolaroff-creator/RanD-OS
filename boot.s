/* RanD OS - boot, GDT, IDT load, ISR stubs */
.set ALIGN,    1<<0
.set MEMINFO,  1<<1
.set FLAGS,    ALIGN | MEMINFO
.set MAGIC,    0x1BADB002
.set CHECKSUM, -(MAGIC + FLAGS)

.section .multiboot
.align 4
.long MAGIC
.long FLAGS
.long CHECKSUM

.section .bss
.align 16
stack_bottom:
.skip 16384
stack_top:

.section .data
.align 8
gdt_start:
    .quad 0x0000000000000000          /* null */
    .quad 0x00CF9A000000FFFF          /* code 0x08 */
    .quad 0x00CF92000000FFFF          /* data 0x10 */
gdt_end:

gdt_descriptor:
    .word gdt_end - gdt_start - 1
    .long gdt_start

.section .text
.global _start
.type _start, @function
_start:
    mov $stack_top, %esp

    lgdt gdt_descriptor
    ljmp $0x08, $gdt_flush_label
gdt_flush_label:
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss

    call kernel_main

1:  cli
    hlt
    jmp 1b
.size _start, . - _start

.global idt_load
.type idt_load, @function
idt_load:
    mov 4(%esp), %eax
    lidt (%eax)
    ret

/* IRQ stubs */
.global irq0_stub
.global irq1_stub
.global isr_default_stub

irq0_stub:
    pusha
    call irq0_handler
    popa
    iretl

irq1_stub:
    pusha
    call irq1_handler
    popa
    iretl

isr_default_stub:
    pusha
    popa
    iretl

.global irq12_stub
irq12_stub:
    pusha
    call irq12_handler
    popa
    iretl
