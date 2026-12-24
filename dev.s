
.section .data

data:
    .byte  0x41

.section .text

main:
    mov al, [data]
    ret
