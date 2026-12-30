/* Part of the loader (included by loader.c, not compiled alone): the reset, the way back from the kernel, the jump into it. */
/* ------------------------------------------------------------------------ */

static int64_t psci_call(uint64_t function, uint64_t a1, uint64_t a2, uint64_t a3);     /* othercore_start.c */

static void
reboot(void)
{
	hc_take_back("before the reset");
	flush_log();
	/* (12-30) PSCI SYSTEM_RESET through the firmware first: EL3 resets the SoC whatever XNU is doing; the UEFI runtime reset is the fallback */
	(void)psci_call(0x84000009u, 0, 0, 0);
	ST->rt->reset_system(0 /* EfiResetCold */, 0, 0, NULL);
	for (;;) {
	}
}

/*
 * (2026-12-29) Into the bootloader's fastboot, as Android's "reboot bootloader" does it: the restart reason it leaves
 * for XBL in the PMK8850's SDAM -- SPMI slave 0, peripheral 0x71 (the phone's sdam@7100), register 0x48 (restart@48),
 * bits 7:1 -- the value 0x02 << 1. Written through the PMIC arbiter's write channels (version 8; the phone's own
 * device tree: core 0x0c400000, channel-map 0x0c403000, the first bus's owner table 0x0c42a000, channels 0x0c900000,
 * 0x200 a channel; the same registers drivers/board/spmi.h names), then read back through the observer (0x0c4c0000).
 * The owner table must say EE 0 (the system the kernel's spmi { } says it is) or the arbiter refuses the write.
 */
#define FASTBOOT_ARB_CORE       0x0c400000ULL
#define FASTBOOT_ARB_MAP        0x0c403000ULL
#define FASTBOOT_ARB_CNFG       0x0c42a000ULL
#define FASTBOOT_ARB_OBSERVER   0x0c4c0000ULL
#define FASTBOOT_ARB_CHANNELS   0x0c900000ULL
#define FASTBOOT_ARB_STRIDE     0x200ULL        /* version 8: one write channel's registers */
#define FASTBOOT_SDAM_PPID      0x071u          /* slave 0, peripheral 0x71: the SDAM */
#define FASTBOOT_SDAM_RESTART   0x48u           /* its register: the restart reason, bits 7:1 */
#define FASTBOOT_REASON_BOOTLOADER 0x02u        /* the reason: the bootloader (fastboot) */

static int
fastboot_mark_once(uint8_t reason)
{
	volatile uint32_t *core = (volatile uint32_t *)(uintptr_t)FASTBOOT_ARB_CORE;
	uint32_t version = core[0], bus0 = core[1] & 0x1fff, n;
	volatile uint32_t *ch, *obs;
	uint64_t t0, limit = READ_SYSREG(CNTFRQ_EL0) / 20;      /* (12-30) 50 ms (was 2 ms) */
	uint32_t status;

	if (version < 0x80000000u || bus0 == 0 || bus0 > 0x2000) {
		print("ios-hyper: fastboot: the arbiter says version %x, %d channels: not written\n",
		    (uint64_t)version, (uint64_t)bus0);
		return 0;
	}
	for (n = 0; n < bus0; n++) {
		if ((*(volatile uint32_t *)(uintptr_t)(FASTBOOT_ARB_MAP + 4ULL * n) & 0x1fff) == FASTBOOT_SDAM_PPID) {
			break;
		}
	}
	if (n == bus0) {
		print("ios-hyper: fastboot: no channel for the SDAM among %d\n", (uint64_t)bus0);
		return 0;
	}
	print("ios-hyper: fastboot: the SDAM is channel %d, its owner %d\n", (uint64_t)n,
	    (uint64_t)(*(volatile uint32_t *)(uintptr_t)(FASTBOOT_ARB_CNFG + 4ULL * n) & 7));

	ch = (volatile uint32_t *)(uintptr_t)(FASTBOOT_ARB_CHANNELS + FASTBOOT_ARB_STRIDE * n);
	ch[4] = (uint32_t)reason << 1;                          /* WDATA0 (+0x10): the bytes to write */
	ch[0] = (uint32_t)FASTBOOT_SDAM_RESTART << 4;           /* +0x00: extended register write long, one byte */
	t0 = READ_SYSREG(CNTVCT_EL0);
	do {
		status = ch[2];                                 /* +0x08 */
	} while (!(status & 1) && READ_SYSREG(CNTVCT_EL0) - t0 < limit);
	if (status != 1) {
		print("ios-hyper: fastboot: the write says status %x\n", (uint64_t)status);
		return 0;
	}
	obs = (volatile uint32_t *)(uintptr_t)(FASTBOOT_ARB_OBSERVER + 0x20ULL * n);
	obs[0] = (1u << 27) | (uint32_t)FASTBOOT_SDAM_RESTART << 4;    /* extended register read long, one byte */
	t0 = READ_SYSREG(CNTVCT_EL0);
	do {
		status = obs[2];
	} while (!(status & 1) && READ_SYSREG(CNTVCT_EL0) - t0 < limit);
	if (status != 1 || (obs[6] & 0xff) != (uint32_t)reason << 1) {
		print("ios-hyper: fastboot: the read back says status %x, value %x\n", (uint64_t)status,
		    (uint64_t)(obs[6] & 0xff));
		return 0;
	}
	return 1;
}

/*
 * (12-30) The SDAM write races the kernel's own SPMI traffic (buttons, battery, torch: "with two at once the arbiter drops
 * one"): tried twelve times, 50 ms apart, before the reason is called not written.
 */
static int
fastboot_mark(uint8_t reason)
{
	for (unsigned attempt = 0; attempt < 12; attempt++) {
		if (fastboot_mark_once(reason)) {
			return 1;
		}
		if (attempt < 11) {
			uint64_t t0 = READ_SYSREG(CNTVCT_EL0);

			print("ios-hyper: fastboot: the SDAM write %d of 12 did not land, again\n", (uint64_t)(attempt + 1));
			while (READ_SYSREG(CNTVCT_EL0) - t0 < READ_SYSREG(CNTFRQ_EL0) / 20) {       /* 50 ms */
			}
		}
	}
	return 0;
}

/*
 * (12-29) The restart reason back to none: XBL reads the SDAM's restart@48 at every start and keeps going into the
 * bootloader's fastboot while it says 0x02 (it did not clear it after the owner's fastboot session). The menu clears it
 * on its way in, so a start after a fastboot is an ordinary one.
 */
static void
fastboot_clear_reason(void)
{
	print("ios-hyper: the restart reason cleared: %s\n", fastboot_mark(0) ? "yes" : "NOT cleared");
}

/*
 * (12-30) One-shot "the next start goes to this loader's fastboot": one block at the END of the log
 * partition (logdump; the log itself is written from its first block, so the last block is free).
 * Set by the fastboot ways out -- it lands only while UEFI's transfer list is in the controller,
 * i.e. after the kernel is gone (oem stop fastboot, the returns) or while no kernel runs; from
 * iOS alone the kernel owns the storage and the SDAM reason is the way (buttons.c hw.loader.fastboot).
 */
#define FASTBOOT_FLAG_MAGIC     0x31f37f6247544f4eULL   /* just a made-up word */
struct fastboot_flag {
	uint64_t magic;
	uint32_t on;
	uint32_t on_flipped;
};
static uint8_t fastboot_flag_block[0x1000];

static void
fastboot_flag_set(void)
{
	efi_block_io *bio = find_log_partition();
	struct fastboot_flag flag = { FASTBOOT_FLAG_MAGIC, 1, ~1u };
	uint32_t bs;

	if (bio == NULL || bio->media->last_block == 0 || bio->media->block_size == 0 ||
	    bio->media->block_size > sizeof(fastboot_flag_block)) {
		print("ios-hyper: fastboot: the flag not written (no logdump, or its block is an odd size)\n");
		return;
	}
	if (!hc_list_is_uefis()) {
		print("ios-hyper: fastboot: the flag not written (the kernel owns the storage; the SDAM reason carries it)\n");
		return;
	}
	bs = bio->media->block_size;
	memset(fastboot_flag_block, 0, sizeof(fastboot_flag_block));
	memcpy(fastboot_flag_block, &flag, sizeof(flag));
	if (EFI_ERROR(bio->write_blocks(bio, bio->media->media_id, bio->media->last_block, bs, fastboot_flag_block))) {
		print("ios-hyper: fastboot: the flag not written (the write failed)\n");
	}
}

static int
fastboot_flag_take(void)
{
	efi_block_io *bio = find_log_partition();
	struct fastboot_flag flag;
	uint32_t bs;

	if (bio == NULL || bio->media->last_block == 0 ||
	    bio->media->block_size == 0 || bio->media->block_size > sizeof(fastboot_flag_block) ||
	    bio->media->block_size < sizeof(flag)) {
		return 0;
	}
	bs = bio->media->block_size;
	if (EFI_ERROR(bio->read_blocks(bio, bio->media->media_id, bio->media->last_block, bs, fastboot_flag_block))) {
		return 0;
	}
	memcpy(&flag, fastboot_flag_block, sizeof(flag));
	if (flag.magic != FASTBOOT_FLAG_MAGIC || flag.on != 1 || flag.on_flipped != ~1u) {
		return 0;
	}
	memset(fastboot_flag_block, 0, bs);     /* read and cleared in one visit */
	(void)bio->write_blocks(bio, bio->media->media_id, bio->media->last_block, bs, fastboot_flag_block);
	return 1;
}

static void
fastboot_reboot(void)
{
	fastboot_flag_set();    /* (12-30) first: it lands only while UEFI's transfer list is in the controller */
	print("ios-hyper: fastboot: %s\n", fastboot_mark(FASTBOOT_REASON_BOOTLOADER) ? "the restart reason is written" : "NOT written");
	reboot();
}

/*
 * (2026-12-14) The kernel came back from a halt -- iOS's Shut Down: reason 3 of its return (XNU's loader_return_why) -- and
 * the phone is switched off instead of restarted. If the firmware does not, the reset as before.
 */
static int kernel_power_off;
static int kernel_fastboot;    /* (12-30) the kernel came back asking for the bootloader's fastboot (reason 5) */
static int stop_to_fastboot;   /* (12-30) "oem stop fastboot": the orderly end of the run, then fastboot */

static void
power_off(void)
{
	hc_take_back("before the power-off");
	print("the kernel halted: the phone is switched off\n");
	flush_log();
	ST->rt->reset_system(2 /* EfiResetShutdown */, 0, 0, NULL);
	print("the firmware did not switch the phone off: restart instead\n");
	reboot();
}

/*
 * Return-from-kernel support.
 *
 * Boot services are never exited: UEFI stays resident outside XNU's memory
 * window. loader_save_ctx() records the UEFI execution environment and
 * returns 0. When the kernel is done it jumps to loader_return_stub (mapped
 * 1:1 or with the MMU off) with x0 = PA of its log, x1 = length, x2 = reason
 * (0 = orderly, 1 = early exception, then x3..x7 = ESR, ELR, FAR, LR, SP).
 * The stub switches the MMU off, reinstates the saved environment and makes
 * loader_save_ctx() return a second time, with 1.
 *
 * The EL1 physical timer (CNTP_*) is deliberately left alone: the Qualcomm
 * hypervisor traps it. The CTX_CNTP_* slots are unused.
 */
enum {
	CTX_TTBR0, CTX_TCR, CTX_MAIR, CTX_SCTLR, CTX_VBAR, CTX_CPACR, CTX_SP, CTX_SPSEL, CTX_DAIF,
	CTX_CNTV_CTL, CTX_CNTV_CVAL, CTX_CNTP_CTL, CTX_CNTP_CVAL, CTX_CNTKCTL,
	CTX_X18, CTX_X19, /* ... x30 */
	CTX_LOG_PA = CTX_X19 + 12, CTX_LOG_LEN, CTX_REASON, CTX_ESR, CTX_ELR, CTX_FAR, CTX_LR, CTX_KSP,
	CTX_TPIDR_EL1, CTX_TPIDR_EL0, CTX_TPIDRRO_EL0, CTX_SP_EL0, CTX_CONTEXTIDR, CTX_MDSCR, CTX_FPCR, CTX_FPSR,
	CTX_ICC_PMR, CTX_ICC_IGRPEN1, CTX_ICC_BPR1, CTX_COUNT
};
uint64_t loader_ctx[CTX_COUNT];
int loader_save_ctx(void);
void loader_return_stub(void);

__asm__ (
        ".text\n"
        ".balign 64\n"
        ".globl loader_save_ctx\n"
        "loader_save_ctx:\n"
        "  adrp x10, loader_ctx\n"
        "  add  x10, x10, :lo12:loader_ctx\n"
        "  mrs x9, ttbr0_el1\n   str x9, [x10, #0]\n"
        "  mrs x9, tcr_el1\n     str x9, [x10, #8]\n"
        "  mrs x9, mair_el1\n    str x9, [x10, #16]\n"
        "  mrs x9, sctlr_el1\n   str x9, [x10, #24]\n"
        "  mrs x9, vbar_el1\n    str x9, [x10, #32]\n"
        "  mrs x9, cpacr_el1\n   str x9, [x10, #40]\n"
        "  mov x9, sp\n          str x9, [x10, #48]\n"
        "  mrs x9, spsel\n       str x9, [x10, #56]\n"
        "  mrs x9, daif\n        str x9, [x10, #64]\n"
        "  mrs x9, cntv_ctl_el0\n  str x9, [x10, #72]\n"
        "  mrs x9, cntv_cval_el0\n str x9, [x10, #80]\n"
        "  mrs x9, cntkctl_el1\n   str x9, [x10, #104]\n"
        /* Qualcomm's UEFI has its own thread scheduler and keeps its current-thread
         * pointer in TPIDR_EL1; the kernel overwrites it, so it must come back intact. */
        "  mrs x9, tpidr_el1\n     str x9, [x10, #280]\n"
        "  mrs x9, tpidr_el0\n     str x9, [x10, #288]\n"
        "  mrs x9, tpidrro_el0\n   str x9, [x10, #296]\n"
        "  mrs x9, contextidr_el1\n str x9, [x10, #312]\n"
        "  mrs x9, mdscr_el1\n     str x9, [x10, #320]\n"
        "  mrs x9, s3_3_c4_c4_0\n          str x9, [x10, #328]\n"
        "  mrs x9, s3_3_c4_c4_1\n          str x9, [x10, #336]\n"
        /* GICv3 CPU interface: the kernel reprograms it for its own interrupts */
        "  mrs x9, icc_pmr_el1\n     str x9, [x10, #344]\n"
        "  mrs x9, icc_igrpen1_el1\n str x9, [x10, #352]\n"
        "  mrs x9, icc_bpr1_el1\n    str x9, [x10, #360]\n"
        "  mrs x9, spsel\n"
        "  cbz x9, 1f\n"                  /* SP_EL0 is only accessible while running on SP_EL1 */
        "  mrs x9, sp_el0\n        str x9, [x10, #304]\n"
        "1:\n"
        "  str x18, [x10, #112]\n"
        "  stp x19, x20, [x10, #120]\n"
        "  stp x21, x22, [x10, #136]\n"
        "  stp x23, x24, [x10, #152]\n"
        "  stp x25, x26, [x10, #168]\n"
        "  stp x27, x28, [x10, #184]\n"
        "  stp x29, x30, [x10, #200]\n"
        "  mov x0, #0\n"
        "  ret\n"
        ".balign 64\n"
        ".globl loader_return_stub\n"
        "loader_return_stub:\n"
        "  msr daifset, #0xf\n"
        /* PSTATE bits the kernel may have left set. PAN in particular is fatal:
         * UEFI maps its memory as EL0-accessible, so with PAN every data access
         * (including the exception handler's own stack push) faults. */
        "  .inst 0xd500409f\n"          /* msr PAN, #0 */
        "  .inst 0xd500407f\n"          /* msr UAO, #0 */
        "  mrs x9, sctlr_el1\n"
        "  bic x9, x9, #0x1\n"
        "  bic x9, x9, #0x4\n"
        "  bic x9, x9, #0x1000\n"
        "  msr sctlr_el1, x9\n"
        "  isb\n"
        "  adrp x10, loader_ctx\n"
        "  add  x10, x10, :lo12:loader_ctx\n"
        "  ldr x9, [x10, #0]\n   msr ttbr0_el1, x9\n"
        "  ldr x9, [x10, #8]\n   msr tcr_el1, x9\n"
        "  ldr x9, [x10, #16]\n  msr mair_el1, x9\n"
        "  ldr x9, [x10, #32]\n  msr vbar_el1, x9\n"
        "  ldr x9, [x10, #40]\n  msr cpacr_el1, x9\n"
        "  isb\n"
        "  tlbi vmalle1\n"
        "  dsb sy\n"
        "  ic iallu\n"
        "  isb\n"
        "  ldr x9, [x10, #24]\n  msr sctlr_el1, x9\n"
        "  isb\n"
        "  ldr x9, [x10, #56]\n"
        "  cbz x9, 1f\n"
        "  msr spsel, #1\n"
        "  ldr x9, [x10, #304]\n msr sp_el0, x9\n"
        "  b 2f\n"
        "1:\n"
        "  msr spsel, #0\n"
        "2:\n"
        "  ldr x9, [x10, #48]\n  mov sp, x9\n"
        "  ldr x9, [x10, #280]\n msr tpidr_el1, x9\n"
        "  ldr x9, [x10, #288]\n msr tpidr_el0, x9\n"
        "  ldr x9, [x10, #296]\n msr tpidrro_el0, x9\n"
        "  ldr x9, [x10, #312]\n msr contextidr_el1, x9\n"
        "  ldr x9, [x10, #320]\n msr mdscr_el1, x9\n"
        "  ldr x9, [x10, #344]\n msr icc_pmr_el1, x9\n"
        "  ldr x9, [x10, #360]\n msr icc_bpr1_el1, x9\n"
        "  ldr x9, [x10, #352]\n msr icc_igrpen1_el1, x9\n"
        "  ldr x9, [x10, #328]\n msr s3_3_c4_c4_0, x9\n"
        "  ldr x9, [x10, #336]\n msr s3_3_c4_c4_1, x9\n"
        "  ldr x9, [x10, #104]\n msr cntkctl_el1, x9\n"
        "  ldr x9, [x10, #80]\n  msr cntv_cval_el0, x9\n"
        "  ldr x9, [x10, #72]\n  msr cntv_ctl_el0, x9\n"
        "  ldr x18, [x10, #112]\n"
        "  ldp x19, x20, [x10, #120]\n"
        "  ldp x21, x22, [x10, #136]\n"
        "  ldp x23, x24, [x10, #152]\n"
        "  ldp x25, x26, [x10, #168]\n"
        "  ldp x27, x28, [x10, #184]\n"
        "  ldp x29, x30, [x10, #200]\n"
        "  stp x0, x1, [x10, #216]\n"   /* kernel log PA and length, stored with caches on */
        "  stp x2, x3, [x10, #232]\n"   /* reason, ESR */
        "  stp x4, x5, [x10, #248]\n"   /* ELR, FAR */
        "  stp x6, x7, [x10, #264]\n"   /* LR, SP */
        "  ldr x9, [x10, #64]\n  msr daif, x9\n"
        "  mov x0, #1\n"
        "  ret\n"
        );

__attribute__((noreturn)) static void
jump_to_kernel(uint64_t entry, uint64_t boot_args_pa)
{
	__asm__ volatile (
                "msr daifset, #0xf\n"
                /* Last thing before the MMU goes off: write this stack back to RAM
                 * (dirty cache lines do not survive, and we come back to this frame). */
                "mov x2, sp\n"
                "sub x2, x2, #0x400\n"
                "bic x2, x2, #63\n"
                "add x3, x2, #0x4000\n"
                "1: dc cvac, x2\n"
                "add x2, x2, #64\n"
                "cmp x2, x3\n"
                "b.lo 1b\n"
                "dsb sy\n"
                "mrs x2, sctlr_el1\n"
                "bic x2, x2, #0x1\n"    /* M: MMU off */
                "bic x2, x2, #0x4\n"    /* C: data cache off */
                "bic x2, x2, #0x1000\n" /* I: instruction cache off */
                "msr sctlr_el1, x2\n"
                "isb\n"
                "ic iallu\n"
                "dsb sy\n"
                "isb\n"
                "mov x0, %1\n"
                "br %0\n"
                : : "r" (entry), "r" (boot_args_pa) : "x0", "x2", "x3");
	__builtin_unreachable();
}
