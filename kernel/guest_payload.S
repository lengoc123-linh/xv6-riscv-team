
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
    // WEEK 8 - SBI CONSOLE WRITE BYTE
    // =====================================

    li a7, 0x4442434E
    li a6, 2

    li a0, 83

    ecall

    bnez a0, guest_fail


    // =====================================
    // WEEK 8 - SBI CONSOLE WRITE
    // =====================================

    li a7, 0x4442434E
    li a6, 0

    li a0, 17
    lla a1, guest_message
    li a2, 0

    ecall

    bnez a0, guest_fail

    li t0, 17
    bne a1, t0, guest_fail


    // =====================================
    // WEEK 8 - UNSUPPORTED SBI FUNCTION
    // =====================================

    li a7, 0x4442434E
    li a6, 99

    ecall

    li t0, -2
    bne a0, t0, guest_fail


    // =====================================
    // WEEK 8 - INVALID SBI MEMORY
    // =====================================

    li a7, 0x4442434E
    li a6, 0

    li a0, 1
    li a1, 0x40004000
    li a2, 0

    ecall

    li t0, -3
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
    // TEST 6: SBI SET_TIMER
    // =====================================

    // Doc thoi gian hien tai
    rdtime a0

    // Tinh deadline tuyet doi
    li t0, 1000000
    add a0, a0, t0

    // Goi SBI TIME
    li a7, 0x54494D45
    li a6, 0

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
    // WEEK 8 - SBI DISABLE TIMER
    // =====================================

    li a7, 0x54494D45
    li a6, 0

    li a0, -1

    ecall

    bnez a0, guest_fail
    // =====================================
    // WEEK 8 - TRAPPED MMIO UART
    // =====================================

    // UART Base Address
    li t0, 0x10000000

    // Read UART Line Status Register
    lbu t1, 5(t0)

    // Check UART ready
    andi t1, t1, 0x20

    beqz t1, guest_fail

    // Write ASCII U to UART
    li t1, 85
    sb t1, 0(t0)
    // =====================================
    // WEEK 8 - MEMORY ISOLATION TEST
    // =====================================

    #if 0
        li t0, 0x40004000

        ld t1, 0(t0)


        j guest_fail
    #endif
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
