
.section .data

data:
    .byte  99

.section .text

main:
    mov al, [data]
    ret
