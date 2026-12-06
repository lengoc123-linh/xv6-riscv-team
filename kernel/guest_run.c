
#include "vcpu.h"
#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "guest.h"
#include "gstage.h"

// CSR bits
#define TEST_SIE   (1UL << 1)
#define TEST_SPIE  (1UL << 5)
#define TEST_SPP   (1UL << 8)
#define TEST_SPV   (1UL << 7)

// =============================================
// WEEK 6 - GUEST HYPERCALL SERVICES
// =============================================

#define HCALL_PUTCHAR      1
#define HCALL_WRITE        2
#define HCALL_EXIT         3

// =============================================
// WEEK 7 - VIRTUAL TIMER HYPERCALL
// =============================================

#define HCALL_SET_TIMER    4
#define HCALL_TIMER_STATUS 5
#define HCALL_TIMER_ACK    6

#define VS_TIMER_CAUSE (SCAUSE_INTERRUPT | 5UL)
#define TIMER_MAX_DELAY 1000000000UL
#define HCALL_MAX_LEN   64
#define HCALL_MAX_EXITS 64

struct vmexit_info {
    uint64 scause;
    uint64 sepc;
    uint64 stval;
    uint64 hstatus;
    uint64 htval;
    uint64 guest_a0;
    uint64 guest_sp;

    uint64 gpr[32];
};

_Static_assert(
    __builtin_offsetof(struct vmexit_info, gpr) == 56,
    "vmexit_info layout mismatch"
);

extern char guest_payload_start[];
extern char guest_payload_end[];

extern void guest_trapvec(void);

extern void guest_enter(
    uint64 guest_pc,
    uint64 guest_sp,
    struct vmexit_info *info
);

// =============================================
// CSR HELPER FUNCTIONS
// =============================================

static inline uint64
read_stvec(void)
{
    uint64 x;
    asm volatile("csrr %0, stvec" : "=r"(x));
    return x;
}

static inline uint64
read_sscratch(void)
{
    uint64 x;
    asm volatile("csrr %0, sscratch" : "=r"(x));
    return x;
}

static inline void
write_sscratch(uint64 x)
{
    asm volatile("csrw sscratch, %0"
                 : : "r"(x) : "memory");
}

static inline uint64
read_vsatp(void)
{
    uint64 x;
    asm volatile("csrr %0, 0x280" : "=r"(x));
    return x;
}

static inline void
write_vsatp(uint64 x)
{
    asm volatile("csrw 0x280, %0"
                 : : "r"(x) : "memory");
}

static inline uint64
read_hedeleg(void)
{
    uint64 x;
    asm volatile("csrr %0, 0x602" : "=r"(x));
    return x;
}

static inline void
write_hedeleg(uint64 x)
{
    asm volatile("csrw 0x602, %0"
                 : : "r"(x) : "memory");
}

// hfence.gvma x0, x0
static inline void
fence_guest(void)
{
    asm volatile(".word 0x62000073"
                 : : : "memory");
}

// =============================================
// WEEK 6 - GUEST MEMORY ACCESS TEST
// =============================================

static int
guest_memory_test(struct guest *g)
{
    char buf[4];
    int pass = 0;
    int ret;

    if(g == 0 ||
       g->ram_pages[1] == 0 ||
       g->ram_pages[2] == 0)
        return -1;

    char *page1 = (char *)g->ram_pages[1];
    char *page2 = (char *)g->ram_pages[2];

    // Save original data
    char old_a = page1[PGSIZE - 2];
    char old_b = page1[PGSIZE - 1];
    char old_c = page2[0];
    char old_d = page2[1];

    printk("\n[W6-MEM] START MEMORY TEST\n");

    page1[PGSIZE - 2] = 'A';
    page1[PGSIZE - 1] = 'B';
    page2[0] = 'C';
    page2[1] = 'D';

    uint64 addr =
        g->gpa_base + 2 * PGSIZE - 2;

    // TEST 1: Single-page read

    memset(buf, 0, sizeof(buf));

    ret = gstage_guest_read(g, addr, buf, 2);

    if(ret == 0 &&
       buf[0] == 'A' &&
       buf[1] == 'B')
    {
        printk("[W6-MEM] Test 1: Single-page read PASS\n");
        pass++;
    }
    else
    {
        printk("[W6-MEM] Test 1: FAIL\n");
    }

    // TEST 2: Cross-page read

    memset(buf, 0, sizeof(buf));

    ret = gstage_guest_read(g, addr, buf, 4);

    if(ret == 0 &&
       buf[0] == 'A' &&
       buf[1] == 'B' &&
       buf[2] == 'C' &&
       buf[3] == 'D')
    {
        printk("[W6-MEM] Test 2: Cross-page read PASS\n");

        printk("[W6-MEM] Data = %c%c%c%c\n",
               buf[0], buf[1],
               buf[2], buf[3]);

        pass++;
    }
    else
    {
        printk("[W6-MEM] Test 2: FAIL\n");
    }

    // TEST 3: Invalid GPA

    ret = gstage_guest_read(
        g,
        g->gpa_base + g->ram_size,
        buf,
        1
    );

    if(ret == -1)
    {
        printk("[W6-MEM] Test 3: Invalid GPA rejected PASS\n");
        pass++;
    }
    else
    {
        printk("[W6-MEM] Test 3: FAIL\n");
    }

    // TEST 4: Out-of-bound read

    ret = gstage_guest_read(
        g,
        g->gpa_base + g->ram_size - 2,
        buf,
        4
    );

    if(ret == -1)
    {
        printk("[W6-MEM] Test 4: Out-of-bound read rejected PASS\n");
        pass++;
    }
    else
    {
        printk("[W6-MEM] Test 4: FAIL\n");
    }

    // TEST 5: GPA below base

    ret = gstage_guest_read(
        g,
        g->gpa_base - 1,
        buf,
        1
    );

    if(ret == -1)
    {
        printk("[W6-MEM] Test 5: GPA below base rejected PASS\n");
        pass++;
    }
    else
    {
        printk("[W6-MEM] Test 5: FAIL\n");
    }

    // Restore original data

    page1[PGSIZE - 2] = old_a;
    page1[PGSIZE - 1] = old_b;
    page2[0] = old_c;
    page2[1] = old_d;

    printk("[W6-MEM] Result: %d/5 tests passed\n",
           pass);

    if(pass == 5)
    {
        printk("[W6-MEM] ALL MEMORY ACCESS TESTS PASSED\n");
        return 0;
    }

    return -1;
}

// =============================================
// WEEK 7 - VIRTUAL TIMER CSR TEST
// =============================================

static int
virtual_timer_csr_test(void)
{
    int pass = 0;

    uint64 old_sstatus = r_sstatus();

    w_sstatus(old_sstatus & ~TEST_SIE);

    // Save original CSR context

    uint64 old_hvip = r_hvip();
    uint64 old_hie = r_hie();
    uint64 old_hideleg = r_hideleg();
    uint64 old_vstimecmp = r_vstimecmp();
    uint64 old_htimedelta = r_htimedelta();
    uint64 old_hcounteren = r_hcounteren();

    // Disable independent virtual timer

    w_vstimecmp(~0UL);

    printk("\n[W7-CSR] START VIRTUAL TIMER CSR TEST\n");

    // TEST 1: HVIP

    w_hvip(old_hvip | HVIP_VSTIP);

    uint64 hvip_set = r_hvip();

    w_hvip(old_hvip & ~HVIP_VSTIP);

    uint64 hvip_clear = r_hvip();

    printk("[W7-CSR] HVIP set   = 0x%lx\n",
           hvip_set);

    printk("[W7-CSR] HVIP clear = 0x%lx\n",
           hvip_clear);

    if((hvip_set & HVIP_VSTIP) &&
       !(hvip_clear & HVIP_VSTIP))
    {
        printk("[W7-CSR] Test 1: HVIP PASS\n");
        pass++;
    }
    else
    {
        printk("[W7-CSR] Test 1: HVIP FAIL\n");
    }

    // TEST 2: HIP

    w_hvip(old_hvip | HVIP_VSTIP);

    uint64 hip_value = r_hip();

    printk("[W7-CSR] HIP = 0x%lx\n",
           hip_value);

    if(hip_value & HVIP_VSTIP)
    {
        printk("[W7-CSR] Test 2: HIP PASS\n");
        pass++;
    }
    else
    {
        printk("[W7-CSR] Test 2: HIP FAIL\n");
    }

    w_hvip(old_hvip & ~HVIP_VSTIP);

    // TEST 3: HIE

    w_hie(old_hie | HIE_VSTIE);

    uint64 hie_set = r_hie();

    w_hie(old_hie & ~HIE_VSTIE);

    uint64 hie_clear = r_hie();

    printk("[W7-CSR] HIE set   = 0x%lx\n",
           hie_set);

    printk("[W7-CSR] HIE clear = 0x%lx\n",
           hie_clear);

    if((hie_set & HIE_VSTIE) &&
       !(hie_clear & HIE_VSTIE))
    {
        printk("[W7-CSR] Test 3: HIE PASS\n");
        pass++;
    }
    else
    {
        printk("[W7-CSR] Test 3: HIE FAIL\n");
    }

    // TEST 4: HIDELEG + VSIP

    w_hideleg(old_hideleg | HIDELEG_VSTI);

    uint64 hideleg_set = r_hideleg();

    w_hvip(old_hvip | HVIP_VSTIP);

    uint64 vsip_value = r_vsip();

    w_hvip(old_hvip & ~HVIP_VSTIP);

    w_hideleg(old_hideleg & ~HIDELEG_VSTI);

    uint64 hideleg_clear = r_hideleg();

    printk("[W7-CSR] HIDELEG set   = 0x%lx\n",
           hideleg_set);

    printk("[W7-CSR] HIDELEG clear = 0x%lx\n",
           hideleg_clear);

    printk("[W7-CSR] VSIP = 0x%lx\n",
           vsip_value);

    if((hideleg_set & HIDELEG_VSTI) &&
       !(hideleg_clear & HIDELEG_VSTI) &&
       (vsip_value & VSIP_STIP))
    {
        printk("[W7-CSR] Test 4: HIDELEG + VSIP PASS\n");
        pass++;
    }
    else
    {
        printk("[W7-CSR] Test 4: HIDELEG + VSIP FAIL\n");
    }

    // TEST 5: HTIMEDELTA

    uint64 expected_delta = 0x1000UL;

    w_htimedelta(expected_delta);

    uint64 delta_value = r_htimedelta();

    printk("[W7-CSR] HTIMEDELTA = 0x%lx\n",
           delta_value);

    if(delta_value == expected_delta)
    {
        printk("[W7-CSR] Test 5: HTIMEDELTA PASS\n");
        pass++;
    }
    else
    {
        printk("[W7-CSR] Test 5: HTIMEDELTA FAIL\n");
    }

    w_htimedelta(old_htimedelta);

    // TEST 6: HCOUNTEREN

    w_hcounteren(old_hcounteren | HCOUNTEREN_TM);

    uint64 counteren_set = r_hcounteren();

    w_hcounteren(old_hcounteren & ~HCOUNTEREN_TM);

    uint64 counteren_clear = r_hcounteren();

    printk("[W7-CSR] HCOUNTEREN set   = 0x%lx\n",
           counteren_set);

    printk("[W7-CSR] HCOUNTEREN clear = 0x%lx\n",
           counteren_clear);

    if((counteren_set & HCOUNTEREN_TM) &&
       !(counteren_clear & HCOUNTEREN_TM))
    {
        printk("[W7-CSR] Test 6: HCOUNTEREN PASS\n");
        pass++;
    }
    else
    {
        printk("[W7-CSR] Test 6: HCOUNTEREN FAIL\n");
    }

    // TEST 7: Restore original CSR state

    w_hvip(old_hvip);
    w_hideleg(old_hideleg);
    w_hie(old_hie);
    w_htimedelta(old_htimedelta);
    w_hcounteren(old_hcounteren);
    w_vstimecmp(old_vstimecmp);

    if(r_hvip() == old_hvip &&
       r_hie() == old_hie &&
       r_hideleg() == old_hideleg &&
       r_htimedelta() == old_htimedelta &&
       r_hcounteren() == old_hcounteren &&
       r_vstimecmp() == old_vstimecmp)
    {
        printk("[W7-CSR] Test 7: CSR RESTORE PASS\n");
        pass++;
    }
    else
    {
        printk("[W7-CSR] Test 7: CSR RESTORE FAIL\n");
    }

    w_sstatus(old_sstatus);

    printk("[W7-CSR] Result: %d/7 tests passed\n",
           pass);

    if(pass == 7)
    {
        printk("[W7-CSR] ALL VIRTUAL TIMER CSR TESTS PASSED\n");
        return 0;
    }

    printk("[W7-CSR] VIRTUAL TIMER CSR TEST FAILED\n");

    return -1;
}

// =============================================
// WEEK 7 - VIRTUAL TIMER MANAGEMENT
// =============================================

static int
guest_timer_set(
    struct vcpu_state *vcpu,
    uint64 delay
)
{
    if(delay == 0 ||
       delay > TIMER_MAX_DELAY)
    {
        printk("[W7-TIMER] Invalid timer delay\n");
        return -1;
    }

    uint64 now = r_time();

    if(delay > (~0UL - now))
    {
        printk("[W7-TIMER] Deadline overflow\n");
        return -1;
    }

    vcpu->timer_deadline = now + delay;
    vcpu->timer_armed = 1;
    vcpu->timer_pending = 0;

    printk("\n[W7-TIMER] SET_TIMER request\n");

    printk("[W7-TIMER] Current time = %ld\n",
           now);

    printk("[W7-TIMER] Timer delay = %ld\n",
           delay);

    printk("[W7-TIMER] Deadline = %ld\n",
           vcpu->timer_deadline);

    printk("[W7-TIMER] Timer armed = %ld\n",
           vcpu->timer_armed);

    printk("[W7-TIMER] Timer configured successfully\n");

    return 0;
}

// =============================================
// WEEK 7 - VIRTUAL INTERRUPT INJECTION
// =============================================

static int
guest_timer_expire(struct vcpu_state *vcpu)
{
    uint64 now = r_time();

    if(!vcpu->timer_armed ||
       now < vcpu->timer_deadline)
        return -1;

    vcpu->timer_armed = 0;

    uint64 old_sstatus = r_sstatus();

    w_sstatus(old_sstatus & ~TEST_SIE);

    uint64 old_hvip = r_hvip();
    uint64 old_hideleg = r_hideleg();
    uint64 old_vstimecmp = r_vstimecmp();

    // Disable independent virtual timer source

    w_vstimecmp(~0UL);

    w_hvip(old_hvip & ~HVIP_VSTIP);

    int pending_before =
        (r_hip() & HVIP_VSTIP) != 0;

    // Delegate timer interrupt to VS-mode

    w_hideleg(old_hideleg | HIDELEG_VSTI);

    // Inject virtual timer interrupt

    w_hvip(old_hvip | HVIP_VSTIP);

    uint64 hvip_value = r_hvip();
    uint64 hip_value = r_hip();
    uint64 vsip_value = r_vsip();

    int ok =
        !pending_before &&
        (r_hideleg() & HIDELEG_VSTI) &&
        (hvip_value & HVIP_VSTIP) &&
        (hip_value & HVIP_VSTIP) &&
        (vsip_value & VSIP_STIP);

    // Restore Host CSR context

    w_vstimecmp(old_vstimecmp);
    w_hvip(old_hvip);
    w_hideleg(old_hideleg);
    w_sstatus(old_sstatus);

    printk("\n[W7-TIMER] TIMER EXPIRED\n");

    printk("[W7-TIMER] Current time = %ld\n",
           now);

    printk("[W7-TIMER] Deadline = %ld\n",
           vcpu->timer_deadline);

    printk("[W7-INJECT] HVIP = 0x%lx\n",
           hvip_value);

    printk("[W7-INJECT] HIP = 0x%lx\n",
           hip_value);

    printk("[W7-INJECT] VSIP = 0x%lx\n",
           vsip_value);

    if(!ok)
    {
        printk("[W7-INJECT] TEST FAIL\n");
        return -1;
    }

    vcpu->timer_pending = 1;
    vcpu->timer_count++;

    printk("[W7-INJECT] VSTIP asserted\n");

    printk("[W7-INJECT] Timer pending = %ld\n",
           vcpu->timer_pending);

    printk("[W7-INJECT] Timer count = %ld\n",
           vcpu->timer_count);

    printk("[W7-INJECT] TEST PASS\n");

    return 0;
}

// =============================================
// MAIN GUEST EXECUTION
// =============================================

int
guest_run(struct guest *g)
{
    if(g == 0 ||
       g->ram_pages[0] == 0)
        return -1;

    // WEEK 7 - CSR test

    if(virtual_timer_csr_test() < 0)
    {
        printk("[W7-CSR] CSR TEST FAILED\n");
        return -1;
    }

    // Guest payload size

    uint64 code_size =
        (uint64)guest_payload_end -
        (uint64)guest_payload_start;

    if(code_size == 0 ||
       code_size > PGSIZE)
        return -1;

    // G-stage root page table

    uint64 root_pa = gstage_root_pa();

    if(root_pa & 0x3fff)
        return -1;

    // WEEK 6 - Memory access test

    if(guest_memory_test(g) < 0)
    {
        printk("[W6-MEM] MEMORY TEST FAILED\n");
        return -1;
    }

    // Copy Guest payload into Guest RAM

    memmove(
        g->ram_pages[0],
        guest_payload_start,
        code_size
    );

    asm volatile("fence.i" ::: "memory");

    struct vmexit_info info;
    memset(&info, 0, sizeof(info));

    struct vcpu_state vcpu;
    memset(&vcpu, 0, sizeof(vcpu));

    uint64 next_pc = g->gpa_base;

    info.gpr[VCPU_REG_SP] =
        g->gpa_base + g->ram_size;

    // =============================================
    // WEEK 7 - GUEST INTERRUPT CONTEXT
    // =============================================

    uint64 guest_vsstatus =
        r_vsstatus() &
        ~(TEST_SIE | TEST_SPIE | TEST_SPP);

    uint64 guest_vsie = 0;
    uint64 guest_vstvec = 0;
    uint64 guest_vsepc = 0;
    uint64 guest_vscause = 0;

guest_enter_again:
    ;

    // Save Host context

    uint64 old_sstatus = r_sstatus();
    uint64 old_sie = r_sie();
    uint64 old_sepc = r_sepc();
    uint64 old_stvec = read_stvec();
    uint64 old_sscratch = read_sscratch();
    uint64 old_hstatus = r_hstatus();
    uint64 old_hgatp = r_hgatp();
    uint64 old_vsatp = read_vsatp();
    uint64 old_hedeleg = read_hedeleg();

    // WEEK 7 - Save Host interrupt context

    uint64 old_hvip = r_hvip();
    uint64 old_hie = r_hie();
    uint64 old_hideleg = r_hideleg();
    uint64 old_vstimecmp = r_vstimecmp();

    uint64 old_vsstatus = r_vsstatus();
    uint64 old_vsie = r_vsie();
    uint64 old_vstvec = r_vstvec();
    uint64 old_vsepc = r_vsepc();
    uint64 old_vscause = r_vscause();

    uint64 new_hgatp =
        (8ULL << 60) | (root_pa >> 12);

    printk("[W4-VS] Guest code size = %ld\n",
           code_size);

    printk("[W4-VS] Guest entry GPA = 0x%lx\n",
           g->gpa_base);

    printk("[W4-VS] hgatp = 0x%lx\n",
           new_hgatp);

    // Disable Host interrupts

    w_sie(0);
    w_sstatus(old_sstatus & ~TEST_SIE);

    // =============================================
    // WEEK 7 - HOST TIMER CONTEXT
    // =============================================

    uint64 old_stimecmp = r_stimecmp();
    uint64 old_hcounteren = r_hcounteren();

    int use_guest_timer =
        vcpu.timer_armed != 0;

    // Allow Guest to read time

    w_hcounteren(
        old_hcounteren | HCOUNTEREN_TM
    );

    // Do not delegate VS-ECALL

    write_hedeleg(
        old_hedeleg & ~(1ULL << 10)
    );

    // VS-stage = Bare

    write_vsatp(0);

    // Enable G-stage translation

    w_hgatp(new_hgatp);
    fence_guest();

    // Install Hypervisor Trap Handler

    w_stvec((uint64)guest_trapvec);

    // Return to VS-mode using SRET

    w_hstatus(old_hstatus | TEST_SPV);

    w_sstatus(
        (old_sstatus | TEST_SPP) &
        ~(TEST_SIE | TEST_SPIE)
    );

    printk("[W6-RESUME] Enter Guest at PC = 0x%lx\n",
           next_pc);

    // =============================================
    // WEEK 7 - PROGRAM HOST TIMER
    // =============================================

    if(use_guest_timer)
    {
        printk("[W7-TIMER] Programming stimecmp = %ld\n",
               vcpu.timer_deadline);

        w_stimecmp(vcpu.timer_deadline);

        w_sie(SIE_STIE);
    }

    // =============================================
    // WEEK 7 - RESTORE GUEST INTERRUPT CONTEXT
    // =============================================

    // Disable independent virtual timer source

    w_vstimecmp(~0UL);

    // Clear stale virtual timer pending

    w_hvip(old_hvip & ~HVIP_VSTIP);

    // Delegate virtual timer interrupt

    w_hideleg(old_hideleg | HIDELEG_VSTI);

    // Restore Guest virtual CSR state

    w_vsstatus(guest_vsstatus);
    w_vsie(guest_vsie);
    w_vstvec(guest_vstvec);
    w_vsepc(guest_vsepc);
    w_vscause(guest_vscause);

    // Inject only when software timer is pending

    if(vcpu.timer_pending)
    {
        printk("[W7-VIRQ] Injecting timer into VS-mode\n");

        w_hvip(old_hvip | HVIP_VSTIP);
    }
    else
    {
        w_hvip(old_hvip & ~HVIP_VSTIP);
    }

    printk("[W7-VIRQ] Software pending = %ld\n",
           vcpu.timer_pending);

    printk("[W7-VIRQ] HIP = 0x%lx VSIP = 0x%lx\n",
           r_hip(), r_vsip());

    // Verify actual hardware pending state

    int virq_ok =
        ((r_hip() & HVIP_VSTIP) != 0) ==
        (vcpu.timer_pending != 0);

    // =============================================
    // GUEST ENTRY
    // =============================================

    if(virq_ok)
    {
        guest_enter(
            next_pc,
            info.gpr[VCPU_REG_SP],
            &info
        );
    }

    w_sie(0);

    // =============================================
    // WEEK 7 - SAVE GUEST INTERRUPT CONTEXT
    // =============================================

    guest_vsstatus = r_vsstatus();
    guest_vsie = r_vsie();
    guest_vstvec = r_vstvec();
    guest_vsepc = r_vsepc();
    guest_vscause = r_vscause();

    // =============================================
    // WEEK 7 - RESTORE HOST TIMER
    // =============================================

    if(use_guest_timer)
    {
        w_stimecmp(old_stimecmp);
    }

    w_hcounteren(old_hcounteren);

    // =============================================
    // WEEK 7 - RESTORE HOST INTERRUPT CONTEXT
    // =============================================

    w_vstimecmp(old_vstimecmp);

    w_hvip(old_hvip);
    w_hideleg(old_hideleg);

    w_vsstatus(old_vsstatus);
    w_vsie(old_vsie);
    w_vstvec(old_vstvec);
    w_vsepc(old_vsepc);
    w_vscause(old_vscause);

    w_hie(old_hie);

    // Restore remaining Host CSR state

    w_stvec(old_stvec);
    w_hgatp(old_hgatp);

    fence_guest();

    write_vsatp(old_vsatp);
    write_hedeleg(old_hedeleg);
    write_sscratch(old_sscratch);

    w_sepc(old_sepc);
    w_hstatus(old_hstatus);
    w_sie(old_sie);
    w_sstatus(old_sstatus);

    if(!virq_ok)
    {
        printk("[W7-VIRQ] Unexpected hardware pending state; Guest Entry aborted\n");

        return -1;
    }

    // =============================================
    // VM EXIT INFORMATION
    // =============================================

    printk("[W4-VS] VM Exit scause = %ld\n",
           info.scause);

    printk("[W4-VS] VM Exit sepc = 0x%lx\n",
           info.sepc);

    printk("[W4-VS] hstatus at exit = 0x%lx\n",
           info.hstatus);

    printk("[W4-VS] Guest a0 = %ld\n",
           info.guest_a0);

    printk("[W4-VS] stval=0x%lx htval=0x%lx\n",
           info.stval,
           info.htval);

    // =============================================
    // WEEK 5 - VCPU STATE SNAPSHOT
    // =============================================

    vcpu.pc = info.sepc;
    vcpu.scause = info.scause;
    vcpu.stval = info.stval;
    vcpu.htval = info.htval;
    vcpu.hstatus = info.hstatus;

    for(int i = 0; i < 32; i++)
    {
        vcpu.gpr[i] = info.gpr[i];
    }

    vcpu.valid_gpr_mask = 0xffffffffUL;

    // WEEK 6 - Guest resume state

    vcpu.exit_count++;

    vcpu.resume_pc = vcpu.pc;
    vcpu.resume_valid = 0;

    // =============================================
    // WEEK 7 - EXCEPTION AND INTERRUPT
    // =============================================

    uint64 is_interrupt =
        vcpu.scause & SCAUSE_INTERRUPT;

    uint64 cause_code =
        vcpu.scause & SCAUSE_CODE_MASK;

    int valid_guest_pc =
        (vcpu.hstatus & TEST_SPV) &&
        vcpu.pc >= g->gpa_base &&
        vcpu.pc - g->gpa_base < code_size;

    if(is_interrupt)
    {
        printk("\n[W7-TRAP] Type: INTERRUPT\n");

        printk("[W7-TRAP] Cause code = %ld\n",
               cause_code);

        if(cause_code == 5 &&
           valid_guest_pc)
        {
            vcpu.resume_pc = vcpu.pc;
            vcpu.resume_valid = 1;

            printk("[W7-TRAP] Supervisor Timer Interrupt\n");

            printk("[W7-TRAP] Resume PC unchanged\n");
        }
        else
        {
            printk("[W7-TRAP] Unsupported interrupt\n");
        }
    }
    else
    {
        printk("\n[W7-TRAP] Type: EXCEPTION\n");

        printk("[W7-TRAP] Cause code = %ld\n",
               cause_code);

        if(cause_code == 10 &&
           valid_guest_pc &&
           code_size -
           (vcpu.pc - g->gpa_base) > 4)
        {
            vcpu.resume_pc = vcpu.pc + 4;
            vcpu.resume_valid = 1;

            printk("[W7-TRAP] VS-ECALL detected\n");

            printk("[W7-TRAP] Resume PC = PC + 4\n");
        }
        else if(cause_code == 20)
        {
            printk("[W7-TRAP] Instruction guest-page fault\n");
        }
        else if(cause_code == 21)
        {
            printk("[W7-TRAP] Load guest-page fault\n");
        }
        else if(cause_code == 23)
        {
            printk("[W7-TRAP] Store guest-page fault\n");
        }
    }

    printk("[W7-TRAP] Current PC = 0x%lx\n",
           vcpu.pc);

    printk("[W7-TRAP] Resume PC = 0x%lx\n",
           vcpu.resume_pc);

    printk("[W7-TRAP] Resume valid = %ld\n",
           vcpu.resume_valid);

    // =============================================
    // WEEK 7 - HANDLE HOST TIMER INTERRUPT
    // =============================================

    if(is_interrupt && cause_code == 5)
    {
        printk("\n[W7-TIMER] HOST TIMER INTERRUPT\n");

        printk("[W7-TIMER] scause = 0x%lx\n",
               vcpu.scause);

        if(!vcpu.resume_valid ||
           !use_guest_timer ||
           vcpu.exit_count >= HCALL_MAX_EXITS)
        {
            printk("[W7-TIMER] Unexpected timer trap\n");

            return -1;
        }

        if(r_time() >= vcpu.timer_deadline)
        {
            if(guest_timer_expire(&vcpu) < 0)
                return -1;
        }

        // Resume interrupted instruction

        next_pc = vcpu.resume_pc;

        printk("[W7-TIMER] Resume PC = 0x%lx\n",
               next_pc);

        printk("[W7-TIMER] Returning to Guest\n");

        goto guest_enter_again;
    }

    // =============================================
    // VCPU DEBUG INFORMATION
    // =============================================

    printk("\n[W6-VCPU] STATE CAPTURED\n");

    printk("[W6-VCPU] Exit count = %ld\n",
           vcpu.exit_count);

    printk("[W6-VCPU] Current PC = 0x%lx\n",
           vcpu.pc);

    printk("[W6-VCPU] Resume PC = 0x%lx\n",
           vcpu.resume_pc);

    printk("[W6-VCPU] Guest SP = 0x%lx\n",
           vcpu.gpr[VCPU_REG_SP]);

    printk("[W6-VCPU] Guest a0 = %ld\n",
           vcpu.gpr[VCPU_REG_A0]);

    printk("[W6-VCPU] Valid GPR mask = 0x%lx\n",
           vcpu.valid_gpr_mask);

    printk("[W6-VCPU] Resume valid = %ld\n",
           vcpu.resume_valid);

    if(vcpu.resume_valid)
    {
        printk("[W6-VCPU] Resume PC prepared successfully\n");
    }

    printk("[W5-VCPU] Snapshot captured\n");

    printk("[W5-VCPU] Guest PC = 0x%lx\n",
           vcpu.pc);

    printk("[W5-VCPU] Guest a0 = %ld\n",
           vcpu.gpr[VCPU_REG_A0]);

    printk("[W5-VCPU] Guest SP = 0x%lx\n",
           vcpu.gpr[VCPU_REG_SP]);

    printk("[W5-VCPU] scause = %ld\n",
           vcpu.scause);

    printk("[W5-VCPU] hstatus = 0x%lx\n",
           vcpu.hstatus);

    // =============================================
    // WEEK 5 - GUEST MEMORY ISOLATION
    // =============================================

    if(info.scause == 21)
    {
        uint64 expected_gpa = 0x40004000UL;

        printk("[W5-FAULT] Load guest-page fault detected\n");

        printk("[W5-FAULT] scause = %ld\n",
               info.scause);

        printk("[W5-FAULT] sepc = 0x%lx\n",
               info.sepc);

        printk("[W5-FAULT] stval = 0x%lx\n",
               info.stval);

        printk("[W5-FAULT] htval = 0x%lx\n",
               info.htval);

        printk("[W5-FAULT] hstatus = 0x%lx\n",
               info.hstatus);

        if((info.hstatus & TEST_SPV) &&
           (info.stval == expected_gpa ||
            info.htval == (expected_gpa >> 2)))
        {
            printk("[W5-FAULT] TEST PASS: Guest memory isolation\n");

            printk("[W5-FAULT] Returned to Host safely\n");

            return 0;
        }

        printk("[W5-FAULT] TEST FAIL: Unexpected trap state\n");

        return -1;
    }

    // =============================================
    // WEEK 6 - GUEST HYPERCALL DISPATCHER
    // =============================================

    if(info.scause == 10 &&
       (info.hstatus & TEST_SPV) &&
       info.gpr[17] != 0)
    {
        uint64 service = info.gpr[17];

        uint64 arg0 = info.gpr[10];
        uint64 arg1 = info.gpr[11];

        int result = -1;

        printk("\n[W6-HCALL] VM Exit #%ld\n",
               vcpu.exit_count);

        printk("[W6-HCALL] Service = %ld\n",
               service);

        switch(service)
        {
            // SERVICE 1: PUTCHAR

            case HCALL_PUTCHAR:

                printk("[W6-HCALL] PUTCHAR\n");

                if(arg0 <= 255)
                {
                    printk("[GUEST] %c\n",
                           (int)arg0);

                    result = 0;
                }

                break;

            // SERVICE 2: WRITE

            case HCALL_WRITE:
            {
                char buffer[HCALL_MAX_LEN];

                printk("[W6-HCALL] WRITE\n");

                printk("[W6-HCALL] GPA = 0x%lx\n",
                       arg0);

                printk("[W6-HCALL] Length = %ld\n",
                       arg1);

                if(arg1 == 0 ||
                   arg1 > sizeof(buffer))
                {
                    printk("[W6-HCALL] Invalid length\n");

                    break;
                }

                if(gstage_guest_read(
                    g,
                    arg0,
                    buffer,
                    arg1
                ) < 0)
                {
                    printk("[W6-HCALL] Invalid Guest memory\n");

                    break;
                }

                printk("[GUEST] ");

                for(uint64 i = 0; i < arg1; i++)
                {
                    printk("%c",
                           (int)(uchar)buffer[i]);
                }

                printk("\n");

                result = (int)arg1;

                break;
            }

            // =============================================
            // WEEK 7 - TIMER INTERRUPT ACK
            // =============================================

            case HCALL_TIMER_ACK:
            {
                printk("\n[W7-VIRQ] TIMER_ACK received\n");

                printk("[W7-VIRQ] Guest scause = 0x%lx\n",
                       arg0);

                printk("[W7-VIRQ] Guest vscause = 0x%lx\n",
                       guest_vscause);

                printk("[W7-VIRQ] Guest vsepc = 0x%lx\n",
                       guest_vsepc);

                printk("[W7-VIRQ] Timer pending = %ld\n",
                       vcpu.timer_pending);

                printk("[W7-VIRQ] Timer armed = %ld\n",
                       vcpu.timer_armed);

                printk("[W7-VIRQ] Timer count = %ld\n",
                       vcpu.timer_count);

                if(vcpu.timer_pending &&
                   arg0 == VS_TIMER_CAUSE &&
                   guest_vscause == VS_TIMER_CAUSE)
                {
                    vcpu.timer_pending = 0;

                    result = 0;

                    printk("[W7-VIRQ] Guest Timer Interrupt received\n");

                    printk("[W7-VIRQ] Virtual timer pending cleared\n");

                    printk("[W7-VIRQ] Guest interrupt handler PASS\n");
                }
                else
                {
                    result = -1;

                    printk("[W7-VIRQ] Guest interrupt handler FAIL\n");
                }

                break;
            }

            // =============================================
            // WEEK 7 - FINAL VIRTUAL TIMER TEST
            // =============================================

            case HCALL_TIMER_STATUS:
            {
                printk("\n[W7-FINAL] VIRTUAL TIMER TEST\n");

                printk("[W7-FINAL] Host timer count = %ld\n",
                       vcpu.timer_count);

                printk("[W7-FINAL] Guest interrupt count = %ld\n",
                       arg0);

                printk("[W7-FINAL] Timer pending = %ld\n",
                       vcpu.timer_pending);

                if(vcpu.timer_count == 1 &&
                   arg0 == 1 &&
                   !vcpu.timer_pending &&
                   !vcpu.timer_armed)
                {
                    result = 0;

                    printk("[W7-FINAL] Guest Timer Interrupt PASS\n");

                    printk("[W7-FINAL] Guest Resume after interrupt PASS\n");

                    printk("[W7-FINAL] ALL VIRTUAL TIMER TESTS PASSED\n");
                }
                else
                {
                    result = -1;

                    printk("[W7-FINAL] VIRTUAL TIMER TEST FAILED\n");
                }

                break;
            }

            // =============================================
            // WEEK 7 - SET VIRTUAL TIMER
            // =============================================

            case HCALL_SET_TIMER:
            {
                printk("[W7-HCALL] SET_TIMER\n");

                result =
                    guest_timer_set(&vcpu, arg0);

                if(result == 0)
                {
                    printk("[W7-HCALL] SET_TIMER PASS\n");
                }
                else
                {
                    printk("[W7-HCALL] SET_TIMER rejected\n");
                }

                break;
            }

            // SERVICE 3: EXIT

            case HCALL_EXIT:

                printk("[W6-HCALL] EXIT\n");

                printk("[W6-HCALL] Guest exit status = %ld\n",
                       arg0);

                printk("[W6-HCALL] Total VM Exits = %ld\n",
                       vcpu.exit_count);

                if(arg0 == 0)
                {
                    printk("[W6-HCALL] Guest completed successfully\n");

                    printk("[W6-HCALL] Returned to Host\n");

                    return 0;
                }

                printk("[W6-HCALL] Guest execution FAILED\n");

                return -1;

            // Unsupported service

            default:

                printk("[W6-HCALL] Unknown service\n");

                result = -1;

                break;
        }

        // Return Hypercall result to Guest a0

        info.gpr[10] = (uint64)result;

        printk("[W6-HCALL] Return value = %d\n",
               result);

        if(!vcpu.resume_valid ||
           vcpu.exit_count >= HCALL_MAX_EXITS)
        {
            printk("[W6-HCALL] Cannot resume Guest\n");

            return -1;
        }

        next_pc = vcpu.resume_pc;

        printk("[W6-HCALL] Resume PC = 0x%lx\n",
               next_pc);

        goto guest_enter_again;
    }

    // =============================================
    // WEEK 6 - LEGACY GUEST RESUME TEST
    // =============================================

    if(info.scause == 10 &&
       (info.hstatus & TEST_SPV))
    {
        printk("[W6-RESUME] VM Exit #%ld\n",
               vcpu.exit_count);

        printk("[W6-RESUME] Guest a0 = %ld\n",
               vcpu.gpr[10]);

        printk("[W6-RESUME] Guest t3 = %ld\n",
               vcpu.gpr[28]);

        printk("[W6-RESUME] Guest s2 = %ld\n",
               vcpu.gpr[18]);

        // First VM Exit

        if(vcpu.exit_count == 1)
        {
            if(vcpu.resume_valid &&
               vcpu.gpr[10] == 123 &&
               vcpu.gpr[28] == 41 &&
               vcpu.gpr[18] == 99)
            {
                printk("[W6-RESUME] First ECALL handled\n");

                next_pc = vcpu.resume_pc;

                printk("[W6-RESUME] Next PC = 0x%lx\n",
                       next_pc);

                printk("[W6-RESUME] Restoring guest context\n");

                goto guest_enter_again;
            }
        }

        // Second VM Exit

        if(vcpu.exit_count == 2)
        {
            if(vcpu.gpr[10] == 124 &&
               vcpu.gpr[28] == 42 &&
               vcpu.gpr[18] == 100 &&
               vcpu.gpr[VCPU_REG_SP] ==
               g->gpa_base + g->ram_size)
            {
                printk("[W6-RESUME] Second ECALL received\n");

                printk("[W6-RESUME] Register preservation PASS\n");

                printk("[W6-RESUME] TEST PASS: Guest resumed successfully\n");

                return 0;
            }
        }
    }

    printk("[W6-RESUME] TEST FAIL\n");

    return -1;
}
