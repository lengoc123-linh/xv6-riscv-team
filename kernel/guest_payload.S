
.section .rodata
.balign 4

.option push
.option norvc
.option norelax

.globl guest_payload_start
.globl guest_payload_end

guest_payload_start:

    // =====================================
    // TEST 1: HCALL_PUTCHAR
    // =====================================

    li a7, 1
    li a0, 72          // ASCII: H
    ecall

    // Kiem tra gia tri tra ve
    bnez a0, guest_fail


    // =====================================
    // TEST 2: HCALL_WRITE
    // =====================================

    li a7, 2
    lla a0, guest_message
    li a1, 17
    ecall

    // Kiem tra so byte da doc
    li t0, 17
    bne a0, t0, guest_fail


    // =====================================
    // TEST 3: Invalid Guest memory
    // =====================================

    li a7, 2
    li a0, 0x40004000
    li a1, 1
    ecall

    // Mong doi ket qua = -1
    li t0, -1
    bne a0, t0, guest_fail


    // =====================================
    // TEST 4: Unknown Hypercall
    // =====================================

    li a7, 99
    ecall

    // Mong doi ket qua = -1
    li t0, -1
    bne a0, t0, guest_fail


    // =====================================
    // TEST 5: HCALL_EXIT
    // =====================================
        // =====================================
    // WEEK 7 - TEST VIRTUAL TIMER HYPERCALL
    // =====================================

    // Test 1: Invalid timer delay
    li a7, 4
    li a0, 0
    ecall

    // Expected result = -1
    li t0, -1
    bne a0, t0, guest_fail

    // Test 2: Valid timer delay
    li a7, 4
    li a0, 1000000
    ecall

    // Expected result = 0
    bnez a0, guest_fail
        // =====================================
    // WEEK 7 - WAIT FOR TIMER INTERRUPT
    // =====================================

    rdtime t0
    li t2, 2000000

guest_timer_wait:

    rdtime t1
    sub t1, t1, t0

    bltu t1, t2, guest_timer_wait

    // Check virtual timer state
    li a7, 5
    ecall

    bnez a0, guest_fail
    li a7, 3
    li a0, 0
    ecall

1:
    j 1b


guest_fail:

    // Ket thuc Guest voi trang thai loi
    li a7, 3
    li a0, 1
    ecall

2:
    j 2b


// Du lieu chuoi nam trong Guest RAM
guest_message:

    .ascii "Hello from Guest!"

.balign 4

guest_payload_end:

.option pop
