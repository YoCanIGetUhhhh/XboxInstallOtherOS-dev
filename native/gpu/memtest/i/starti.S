/* starti.S : several CPUs; interrupts are taken like in Windows: the lower halves of xmm0-5 and MXCSR are kept on the stack, the kernel then works with SSE
   (not AVX), and the program finds everything as it was, the upper halves, too */
.set BASE, 0xffffffff80000000
.section .boot, "ax"
.code32
.align 4
mb: .long 0x1badb002, 0x00010000, -(0x1badb002 + 0x00010000), mb - BASE, mb - BASE, 0, _end - BASE, _start32 - BASE
_start32:
    cli; cld; movl %ebx, %esi
    movl $(pml4 - BASE), %edi; xorl %eax, %eax; movl $(4096 * 5 / 4), %ecx; rep stosl
    movl $(pdpt - BASE + 7), pml4 - BASE; movl $(pdpt - BASE + 7), pml4 - BASE + 511 * 8
    movl $(pd - BASE + 7), pdpt - BASE; movl $(pd - BASE + 7), pdpt - BASE + 510 * 8
    movl $(pd2 - BASE + 3), pdpt - BASE + 511 * 8; movl $0xfee0009b, pd2 - BASE + 0x1f7 * 8    /* the APIC, at 0xfffffffffee00000 */
    movl $(pd - BASE), %edi; movl $0x187, %eax; movl $512, %ecx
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
/* The other CPUs start here, copied to 0x8000: from 16 to 64 bits at once */
.globl tramp, tramp_end
.code16
tramp:
    cli; cld; xorw %ax, %ax; movw %ax, %ds
    lgdtl 0x8000 + gdtr16 - tramp
    movl %cr4, %eax; orl $0x6a0, %eax; movl %eax, %cr4
    movl $(pml4 - BASE), %eax; movl %eax, %cr3
    movl $0xc0000080, %ecx; rdmsr; orl $0x901, %eax; wrmsr
    movl %cr0, %eax; andl $~0x60000004, %eax; orl $0x80010003, %eax; movl %eax, %cr0
    ljmpl $8, $(0x8000 + 1f - tramp)
.align 4
gdtr16: .word gdt_end - gdt - 1; .long gdt - BASE
.code64
1:  movabsq $ap64, %rax; jmp *%rax
tramp_end:
ap64: movw $16, %ax; movw %ax, %ds; movw %ax, %es; movw %ax, %ss; lgdt gdtr; movl 0xfffffffffee00020, %edi; shrl $24, %edi
    movl %edi, %eax; incl %eax; shll $15, %eax; leaq apstacks(%rax), %rsp; call apmain
2:  hlt; jmp 2b
.align 8
.globl gdt
gdt: .quad 0, 0x00af9b000000ffff, 0x00cf93000000ffff, 0x00cff3000000ffff, 0x00affb000000ffff
.fill 16, 8, 0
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
V 47 0
V 240 0
V 241 0
V 255 0
common:
    pushq %rax; pushq %rcx; pushq %rdx; pushq %rbx; pushq %rbp; pushq %rsi; pushq %rdi; pushq %r8; pushq %r9; pushq %r10; pushq %r11; pushq %r12; pushq %r13; pushq %r14; pushq %r15
    subq $0x80, %rsp; stmxcsr 0x60(%rsp); movaps %xmm0, (%rsp); movaps %xmm1, 0x10(%rsp); movaps %xmm2, 0x20(%rsp); movaps %xmm3, 0x30(%rsp); movaps %xmm4, 0x40(%rsp); movaps %xmm5, 0x50(%rsp)
    ldmxcsr mx(%rip); cld; rdtsc; andl $7, %eax; leaq 9f(%rip), %rcx; movslq (%rcx,%rax,4), %rax; addq %rcx, %rax; jmp *%rax
.align 4
9:  .long 1f - 9b, 2f - 9b, 3f - 9b, 4f - 9b, 5f - 9b, 6f - 9b, 7f - 9b, 8f - 9b
1:  xorps %xmm0, %xmm0; movaps %xmm0, %xmm1; movups 0x10(%rsp), %xmm2; paddd %xmm2, %xmm3; pcmpeqd %xmm4, %xmm4; movdqa %xmm4, %xmm5; jmp 8f
2:  movdqu (%rsp), %xmm0; movdqu 0x20(%rsp), %xmm1; pshufd $0x1b, %xmm1, %xmm3; pxor %xmm2, %xmm2; punpcklbw %xmm2, %xmm0; jmp 8f
3:  movq %rsp, %xmm0; movd %eax, %xmm1; movlhps %xmm0, %xmm0; movss 0x44(%rsp), %xmm2; movsd 0x30(%rsp), %xmm3; movhps 0x10(%rsp), %xmm4; cvtsi2sdq %rsp, %xmm5; addsd %xmm5, %xmm3; jmp 8f
4:  pxor %xmm0, %xmm0; pxor %xmm1, %xmm1; pxor %xmm2, %xmm2; pxor %xmm3, %xmm3; pxor %xmm4, %xmm4; pxor %xmm5, %xmm5; jmp 8f
5:  movaps 0x10(%rsp), %xmm5; shufps $0x4e, %xmm5, %xmm5; sqrtpd %xmm5, %xmm1; pinsrd $1, %eax, %xmm2; pslldq $3, %xmm3; packuswb %xmm3, %xmm4; jmp 8f
6:  pcmpeqb %xmm1, %xmm1; psrlw $8, %xmm1; pand %xmm1, %xmm0; pmaddwd %xmm1, %xmm2; movntdq %xmm2, junk(%rip); lddqu junk(%rip), %xmm3; jmp 8f
7:  movdqa %xmm0, junk(%rip); movdqa junk(%rip), %xmm4; aesenc %xmm4, %xmm5; pclmulqdq $0, %xmm4, %xmm5
8:  movq %rsp, %rdi; call trap; movq %rax, %rsp
    movaps (%rsp), %xmm0; movaps 0x10(%rsp), %xmm1; movaps 0x20(%rsp), %xmm2; movaps 0x30(%rsp), %xmm3; movaps 0x40(%rsp), %xmm4; movaps 0x50(%rsp), %xmm5; ldmxcsr 0x60(%rsp); addq $0x80, %rsp
    popq %r15; popq %r14; popq %r13; popq %r12; popq %r11; popq %r10; popq %r9; popq %r8; popq %rdi; popq %rsi; popq %rbp; popq %rbx; popq %rdx; popq %rcx; popq %rax
    addq $16, %rsp; iretq
.data
.align 16
mx: .long 0x1f80
.align 16
junk: .skip 16
.globl mx
.globl vectors
.align 8
vectors:
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14
.quad v&n
.endr
.quad v15, v16, v17, v18, v19, v20, v128, v47, v240, v241, v255
.text
.bss
.align 4096
.globl pml4, pdpt, pd, apstacks
pml4: .skip 4096
pdpt: .skip 4096
pd: .skip 4096
pd2: .skip 4096
.skip 65536
stack_top: .skip 4096
.skip 32768
apstacks: .skip 32768 * 8
.globl mbinfo
mbinfo: .skip 8
