
.section .text
.balign 4

.globl guest_enter
.globl guest_trapvec

// =============================================
// WEEK 6 - GUEST ENTRY AND RESUME
// =============================================

guest_enter:

    // Luu ngu canh Host
    addi sp, sp, -144

    sd ra, 0(sp)
    sd s0, 8(sp)
    sd s1, 16(sp)
    sd s2, 24(sp)
    sd s3, 32(sp)
    sd s4, 40(sp)
    sd s5, 48(sp)
    sd s6, 56(sp)
    sd s7, 64(sp)
    sd s8, 72(sp)
    sd s9, 80(sp)
    sd s10, 88(sp)
    sd s11, 96(sp)

    // Luu con tro vmexit_info
    sd a2, 104(sp)

    // Bao toan gp va tp cua Host
    sd gp, 112(sp)
    sd tp, 120(sp)

    // Luu Host Stack Pointer
    csrw sscratch, sp

    // Thiet lap Guest Program Counter
    csrw sepc, a0

    // Cap nhat Guest Stack Pointer
    sd a1, 72(a2)

    // t0 tro den vmexit_info
    mv t0, a2

    // Khoi phuc cac thanh ghi Guest
    // gpr[0] bat dau tai offset 56

    ld ra, 64(t0)
    ld gp, 80(t0)
    ld tp, 88(t0)

    ld t1, 104(t0)
    ld t2, 112(t0)

    ld s0, 120(t0)
    ld s1, 128(t0)

    ld a0, 136(t0)
    ld a1, 144(t0)
    ld a2, 152(t0)
    ld a3, 160(t0)
    ld a4, 168(t0)
    ld a5, 176(t0)
    ld a6, 184(t0)
    ld a7, 192(t0)

    ld s2, 200(t0)
    ld s3, 208(t0)
    ld s4, 216(t0)
    ld s5, 224(t0)
    ld s6, 232(t0)
    ld s7, 240(t0)
    ld s8, 248(t0)
    ld s9, 256(t0)
    ld s10, 264(t0)
    ld s11, 272(t0)

    ld t3, 280(t0)
    ld t4, 288(t0)
    ld t5, 296(t0)
    ld t6, 304(t0)

    // Khoi phuc sp va t0 cuoi cung
    ld sp, 72(t0)
    ld t0, 96(t0)

    // Chuyen quyen thuc thi sang Guest
    sret


// =============================================
// WEEK 6 - GUEST TRAP HANDLER
// =============================================

.balign 4

guest_trapvec:

    // Chuyen Guest Stack sang Host Stack
    csrrw sp, sscratch, sp

    // Luu t0 cua Guest truoc khi su dung
    sd t0, 128(sp)

    // Lay con tro vmexit_info
    ld t0, 104(sp)

    // Luu t1 truoc khi su dung
    sd t1, 104(t0)

    // Luu x0
    sd zero, 56(t0)

    // Luu Guest ra
    sd ra, 64(t0)

    // Luu Guest Stack Pointer
    csrr t1, sscratch
    sd t1, 72(t0)

    // Luu Guest gp va tp
    sd gp, 80(t0)
    sd tp, 88(t0)

    // Luu gia tri goc cua Guest t0
    ld t1, 128(sp)
    sd t1, 96(t0)

    // Luu cac thanh ghi con lai
    sd t2, 112(t0)

    sd s0, 120(t0)
    sd s1, 128(t0)

    sd a0, 136(t0)
    sd a1, 144(t0)
    sd a2, 152(t0)
    sd a3, 160(t0)
    sd a4, 168(t0)
    sd a5, 176(t0)
    sd a6, 184(t0)
    sd a7, 192(t0)

    sd s2, 200(t0)
    sd s3, 208(t0)
    sd s4, 216(t0)
    sd s5, 224(t0)
    sd s6, 232(t0)
    sd s7, 240(t0)
    sd s8, 248(t0)
    sd s9, 256(t0)
    sd s10, 264(t0)
    sd s11, 272(t0)

    sd t3, 280(t0)
    sd t4, 288(t0)
    sd t5, 296(t0)
    sd t6, 304(t0)

    // Luu thong tin VM Exit
    csrr t1, scause
    sd t1, 0(t0)

    csrr t1, sepc
    sd t1, 8(t0)

    csrr t1, stval
    sd t1, 16(t0)

    csrr t1, hstatus
    sd t1, 24(t0)

    csrr t1, htval
    sd t1, 32(t0)

    // Giu tuong thich voi code tuan 5
    sd a0, 40(t0)

    csrr t1, sscratch
    sd t1, 48(t0)

    // Khoi phuc ngu canh Host
    ld ra, 0(sp)
    ld s0, 8(sp)
    ld s1, 16(sp)
    ld s2, 24(sp)
    ld s3, 32(sp)
    ld s4, 40(sp)
    ld s5, 48(sp)
    ld s6, 56(sp)
    ld s7, 64(sp)
    ld s8, 72(sp)
    ld s9, 80(sp)
    ld s10, 88(sp)
    ld s11, 96(sp)

    ld gp, 112(sp)
    ld tp, 120(sp)

    addi sp, sp, 144

    // Tro ve guest_run() trong HS-mode
    ret
