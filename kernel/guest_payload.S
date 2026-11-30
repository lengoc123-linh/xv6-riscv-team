
.section .rodata
.balign 4

.option push
.option norvc

.globl guest_payload_start
.globl guest_payload_end

guest_payload_start:

    // Khoi tao cac thanh ghi Guest
    li a0, 123
    li t3, 41
    li s2, 99

    // VM Exit lan 1
    ecall

    // Guest Resume bat dau tu day
    addi a0, a0, 1
    addi t3, t3, 1
    addi s2, s2, 1

    // VM Exit lan 2
    ecall

1:
    j 1b

guest_payload_end:

.option pop
