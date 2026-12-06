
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
    li a0, 72
    ecall

    bnez a0, guest_fail

    // =====================================
    // TEST 2: HCALL_WRITE
    // =====================================

    li a7, 2
    lla a0, guest_message
    li a1, 17
    ecall

    li t0, 17
    bne a0, t0, guest_fail

    // =====================================
    // TEST 3: INVALID GUEST MEMORY
    // =====================================

    li a7, 2
    li a0, 0x40004000
    li a1, 1
    ecall

    li t0, -1
    bne a0, t0, guest_fail

    // =====================================
    // TEST 4: UNKNOWN HYPERCALL
    // =====================================

    li a7, 99
    ecall

    li t0, -1
    bne a0, t0, guest_fail

    // =====================================
    // WEEK 7 - INITIALIZE GUEST TRAP HANDLER
    // =====================================

    lla t0, guest_timer_trap
    csrw stvec, t0

    // Enable Supervisor Timer Interrupt
    li t0, 0x20
    csrs sie, t0

    // Enable global interrupts
    li t0, 0x2
    csrs sstatus, t0

    // Guest interrupt counter
    li s3, 0

    // Registers for context verification
    li s4, 12345
    li t3, 67890
    mv s5, sp

    // =====================================
    // TEST 5: INVALID TIMER DELAY
    // =====================================

    li a7, 4
    li a0, 0
    ecall

    li t0, -1
    bne a0, t0, guest_fail

    // =====================================
    // TEST 6: SET VIRTUAL TIMER
    // =====================================

    li a7, 4
    li a0, 1000000
    ecall

    bnez a0, guest_fail

    // =====================================
    // WAIT FOR VIRTUAL TIMER INTERRUPT
    // =====================================

    rdtime t0
    li t2, 2000000

guest_timer_wait:

    rdtime t1
    sub t1, t1, t0

    bltu t1, t2, guest_timer_wait

    // =====================================
    // VERIFY GUEST INTERRUPT COUNT
    // =====================================

    li t0, 1
    bne s3, t0, guest_fail

    // =====================================
    // VERIFY REGISTER PRESERVATION
    // =====================================

    li t0, 12345
    bne s4, t0, guest_fail

    li t0, 67890
    bne t3, t0, guest_fail

    bne sp, s5, guest_fail

    // =====================================
    // TEST 7: TIMER STATUS
    // =====================================

    mv a0, s3
    li a7, 5
    ecall

    bnez a0, guest_fail

    // =====================================
    // TEST 8: GUEST EXIT SUCCESS
    // =====================================

    li a7, 3
    li a0, 0
    ecall

1:
    j 1b

guest_fail:

    li a7, 3
    li a0, 1
    ecall

2:
    j 2b

    // =====================================
    // WEEK 7 - GUEST TIMER TRAP HANDLER
    // =====================================

    .balign 4

guest_timer_trap:

    // Save interrupted Guest registers
    addi sp, sp, -32

    sd t0, 0(sp)
    sd t1, 8(sp)
    sd a0, 16(sp)
    sd a7, 24(sp)

    // Read virtual Supervisor Trap Cause
    csrr t0, scause

    li t1, 0x8000000000000005

    bne t0, t1, guest_fail

    // Increment Guest interrupt counter
    addi s3, s3, 1

    // Acknowledge virtual timer interrupt
    mv a0, t0
    li a7, 6
    ecall

    bnez a0, guest_fail

    // Restore interrupted Guest registers
    ld t0, 0(sp)
    ld t1, 8(sp)
    ld a0, 16(sp)
    ld a7, 24(sp)

    addi sp, sp, 32

    // Resume interrupted Guest execution
    sret

    // =====================================
    // GUEST MESSAGE
    // =====================================

guest_message:

    .ascii "Hello from Guest!"

.balign 4

guest_payload_end:

.option pop
