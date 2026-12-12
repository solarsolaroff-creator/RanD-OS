/* RanD OS x86-64 - multiboot entry, long mode setup, GDT/IDT, IRQ stubs
   GRUB starts us in 32-bit protected mode; we build page tables, enable
   PAE + long mode, then jump into 64-bit code and call kernel_main().
*/
.set ALIGN,    1<<0
.set MEMINFO,  1<<1
.set FLAGS,    ALIGN | MEMINFO
.set MAGIC,    0x1BADB002
.set CHECKSUM, -(MAGIC + FLAGS)

.section .multiboot, "a"
.align 4
.long MAGIC
.long FLAGS
.long CHECKSUM

.section .bss
.align 4096
pml4:
    .skip 4096
pdpt:
    .skip 4096
pd0:
    .skip 4096
pd1:
    .skip 4096
pd2:
    .skip 4096
pd3:
    .skip 4096

.align 16
stack_bottom:
    .skip 65536
stack_top:

.section .data
.align 8
gdt64:
    .quad 0x0000000000000000          /* null */
    .quad 0x00AF9A000000FFFF          /* 0x08: 64-bit code */
    .quad 0x00CF92000000FFFF          /* 0x10: data */
gdt64_end:

gdt64_ptr:
    .word gdt64_end - gdt64 - 1
    .quad gdt64

.section .text
.code32
.balign 16
.global _start
.type _start, @function
_start:
    cli

    /* ---- refuse to boot if the CPU has no long mode ---- */
    pushfl
    pop %eax
    mov %eax, %ecx
    xor $0x200000, %eax
    push %eax
    popfl
    pushfl
    pop %eax
    xor %ecx, %eax
    and $0x200000, %eax
    jz no_long_mode
    mov $0x80000000, %eax
    cpuid
    cmp $0x80000001, %eax
    jb no_long_mode
    mov $0x80000001, %eax
    cpuid
    test $0x20000000, %edx
    jz no_long_mode

    mov $stack_top, %esp

    /* ---- clear page tables (pml4 + pdpt + 4 pd) = 6 pages ---- */
    xor %eax, %eax
    mov $pml4, %edi
    mov $(6*1024), %ecx
    rep stosl

    /* pml4[0] -> pdpt */
    mov $pdpt, %eax
    or  $0x3, %eax
    mov %eax, pml4

    /* pdpt[0..3] -> pd0..pd3  (identity map first 4 GiB) */
    mov $pd0, %eax
    or  $0x3, %eax
    mov %eax, pdpt + 0
    mov $pd1, %eax
    or  $0x3, %eax
    mov %eax, pdpt + 8
    mov $pd2, %eax
    or  $0x3, %eax
    mov %eax, pdpt + 16
    mov $pd3, %eax
    or  $0x3, %eax
    mov %eax, pdpt + 24

    /* fill page directories with 2 MiB pages (first 4 GiB)
       NOTE: in PAE mode every page-table entry is 8 bytes, 512 per table */
    mov $pd0, %edi
    xor %ebx, %ebx              /* page index 0..2047 */
1:
    mov %ebx, %eax
    shl $21, %eax               /* phys = idx * 2 MiB */
    or  $0x83, %eax             /* present | rw | page size */
    mov %eax, (%edi)            /* low dword */
    movl $0, 4(%edi)            /* high dword */
    add $8, %edi
    inc %ebx
    cmp $2048, %ebx
    jne 1b

    /* ---- enable PAE ---- */
    mov %cr4, %eax
    or  $0x20, %eax
    mov %eax, %cr4

    /* ---- cr3 = pml4 ---- */
    mov $pml4, %eax
    mov %eax, %cr3

    /* ---- EFER.LME = 1 ---- */
    mov $0xC0000080, %ecx
    rdmsr
    or  $0x100, %eax
    or  $0x800, %eax            /* NXE - allow no-exec pages */
    wrmsr

    /* ---- paging on (PE already set) ---- */
    mov %cr0, %eax
    or  $0x80000001, %eax
    mov %eax, %cr0

    lgdt gdt64_ptr
    ljmp $0x08, $long_entry
.size _start, . - _start

.code64
long_entry:
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    movabs $stack_top, %rsp

    /* enable SSE (x86-64 baseline) */
    mov %cr0, %rax
    and $-5, %rax                      /* clear EM */
    mov %rax, %cr0
    mov %cr4, %rax
    or  $0x600, %rax                   /* OSFXSR | OSXMMEXCPT */
    mov %rax, %cr4

    movabs $kernel_main, %rax
    call *%rax

1:  cli
    hlt
    jmp 1b

.global idt_load
.type idt_load, @function
idt_load:
    lidt (%rdi)
    ret

/* IRQ stubs (64-bit). Save all GPRs, align stack, call C handler. */
.macro SAVE_REGS
    push %rax
    push %rbx
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    push %rbp
    push %r8
    push %r9
    push %r10
    push %r11
    push %r12
    push %r13
    push %r14
    push %r15
.endm

.macro RESTORE_REGS
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %r11
    pop %r10
    pop %r9
    pop %r8
    pop %rbp
    pop %rdi
    pop %rsi
    pop %rdx
    pop %rcx
    pop %rbx
    pop %rax
.endm

.global irq0_stub
irq0_stub:
    SAVE_REGS
    mov %rsp, %rbp
    and $-16, %rsp
    call irq0_handler
    mov %rbp, %rsp
    RESTORE_REGS
    iretq

.global irq1_stub
irq1_stub:
    SAVE_REGS
    mov %rsp, %rbp
    and $-16, %rsp
    call irq1_handler
    mov %rbp, %rsp
    RESTORE_REGS
    iretq

.global irq12_stub
irq12_stub:
    SAVE_REGS
    mov %rsp, %rbp
    and $-16, %rsp
    call irq12_handler
    mov %rbp, %rsp
    RESTORE_REGS
    iretq

.global isr_default_stub
isr_default_stub:
    iretq

/* ---- no long mode: print a message in VGA text mode and stop ---- */
.code32
no_long_mode:
    lgdt gdt64_ptr
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    mov $0xB8000, %edi
    mov $no_long_msg, %esi
1:
    lodsb
    test %al, %al
    jz 2f
    mov $0x0F, %ah
    stosw
    jmp 1b
2:
    cli
    hlt
    jmp 2b

no_long_msg:
    .asciz "RanD OS needs x86-64 (long mode). This CPU does not have it. Use 32-bit randos.iso."
