/* start.S : from the loader (32 bits) to 64 bits in the upper half; interrupts and the way to a program and back */
.set BASE, 0xffffffff80000000
.section .boot, "ax"
.code32
.align 4
mb: .long 0x1badb002, 0x00010000, -(0x1badb002 + 0x00010000), mb - BASE, mb - BASE, 0, _end - BASE, _start32 - BASE
_start32:
    cli; cld; movl %ebx, %esi
    movl $(pml4 - BASE), %edi; xorl %eax, %eax; movl $(4096 * 4 / 4), %ecx; rep stosl
    movl $(pdpt - BASE + 3), pml4 - BASE; movl $(pdpt - BASE + 3), pml4 - BASE + 511 * 8
    movl $(pd - BASE + 3), pdpt - BASE; movl $(pd - BASE + 3), pdpt - BASE + 510 * 8
    movl $(pd - BASE), %edi; movl $0x183, %eax; movl $512, %ecx
1:  movl %eax, (%edi); movl $0, 4(%edi); addl $0x200000, %eax; addl $8, %edi; loop 1b
    movl %cr4, %eax; orl $0x6a0, %eax; movl %eax, %cr4                      /* PAE, PGE, OSFXSR, OSXMMEXCPT */
    movl $(pml4 - BASE), %eax; movl %eax, %cr3
    movl $0xc0000080, %ecx; rdmsr; orl $0x901, %eax; wrmsr                  /* SCE, LME, NXE */
    movl %cr0, %eax; andl $~4, %eax; orl $0x80010002, %eax; movl %eax, %cr0
    movl %esi, mbinfo - BASE; lgdt gdtr32 - BASE; ljmp $8, $(1f - BASE)
.code64
1:  movabsq $1f, %rax; jmp *%rax
1:  movw $16, %ax; movw %ax, %ds; movw %ax, %es; movw %ax, %ss; lgdt gdtr; leaq stack_top(%rip), %rsp
    call main
2:  hlt; jmp 2b
.align 8
.globl gdt
gdt: .quad 0, 0x00af9b000000ffff, 0x00cf93000000ffff, 0x00cff3000000ffff, 0x00affb000000ffff, 0, 0
gdt_end:
gdtr32: .word gdt_end - gdt - 1; .long gdt - BASE; .long 0
gdtr: .word gdt_end - gdt - 1; .quad gdt
.text
/* vectors: push the number, all registers, call trap(regs) */
.macro V n e
.align 16
v\n: .if \e == 0; pushq $0; .endif; pushq $\n; jmp common
.endm
.altmacro
.irp n, 0,1,2,3,4,5,6,7,9,15,16,18,19,20
V %n 0
.endr
.irp n, 8,10,11,12,13,14,17
V %n 1
.endr
V 128 0
common:
    pushq %rax; pushq %rcx; pushq %rdx; pushq %rbx; pushq %rbp; pushq %rsi; pushq %rdi; pushq %r8; pushq %r9; pushq %r10; pushq %r11; pushq %r12; pushq %r13; pushq %r14; pushq %r15
    movq %rsp, %rdi; cld; call trap
    popq %r15; popq %r14; popq %r13; popq %r12; popq %r11; popq %r10; popq %r9; popq %r8; popq %rdi; popq %rsi; popq %rbp; popq %rbx; popq %rdx; popq %rcx; popq %rax
    addq $16, %rsp; iretq
.globl vectors
.data
vectors:
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14
.quad v&n
.endr
.quad v15, v16, v17, v18, v19, v20, v128
.text
/* int try_read(const void *va, unsigned *val), try_write(va, val), try_exec(va, unsigned *val): 0, or 1 after a page fault */
.globl try_read, try_write, try_exec, fix_read, fix_write, fix_exec, bad_read, bad_write, bad_exec
try_read: xorl %eax, %eax
fix_read: movl (%rdi), %ecx; movl %ecx, (%rsi); ret
bad_read: movl $1, %eax; ret
try_write: xorl %eax, %eax
fix_write: movl %esi, (%rdi); ret
bad_write: movl $1, %eax; ret
try_exec: pushq %rbx; movq %rsi, %rbx
fix_exec: call *%rdi; movl %eax, (%rbx); xorl %eax, %eax; popq %rbx; ret
bad_exec: popq %rbx; movl $1, %eax; ret
/* int user(op, va, unsigned *val): the same in a program (ring 3), whose code is at USER */
.globl user, user_back
user: pushq %rbx; pushq %rbp; pushq %r12; pushq %r13; pushq %r14; pushq %r15; movq %rdx, %r12; pushq %r12; movq %rsp, tss + 4
    movq %rsp, saved(%rip); movl (%rdx), %ebp; movq %rsi, %rax; movq %rdi, %rbx
    pushq $0x1b; pushq $0x7ffff000; pushq $0x202; pushq $0x23; pushq $0x7fffe000
    andq $~0x200, 16(%rsp); iretq
user_leave: .globl user_leave
    movl %edi, %eax; movl %esi, %ecx
user_back: movq saved(%rip), %rsp; popq %r12; movl %ecx, (%r12); popq %r15; popq %r14; popq %r13; popq %r12; popq %rbp; popq %rbx; ret
.globl user_code, user_code_end
user_code:      /* rbx: 0 read, 1 write (ecx), 2 run; rax: the address */
    cmpq $1, %rbx; je 1f; ja 2f
    movl (%rax), %ecx; xorl %eax, %eax; int $0x80
1:  movl %ebp, (%rax); xorl %eax, %eax; int $0x80
2:  call *%rax; movl %eax, %ecx; xorl %eax, %eax; int $0x80
user_code_end:
.bss
.align 4096
.globl pml4, pdpt, pd, tss
pml4: .skip 4096
pdpt: .skip 4096
pd: .skip 8192
.skip 65536
stack_top: .skip 4096
.skip 32768
int_top: .globl int_top
tss: .skip 128
saved: .skip 8
.globl mbinfo
mbinfo: .skip 8
