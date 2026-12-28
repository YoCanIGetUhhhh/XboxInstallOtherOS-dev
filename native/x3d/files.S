/* The libraries for Linux inside x3d.dll */
.section .rdata,"dr"
.balign 16
.globl x3d_f1, x3d_f1_end, x3d_f2, x3d_f2_end
x3d_f1: .incbin "d3d9_64.dll"
x3d_f1_end: .byte 0
.balign 16
x3d_f2: .incbin "d3d9_32.dll"
x3d_f2_end: .byte 0
