/*
#
# Graphics Synthesizer Mode Selector (a.k.a. GSM) - Force (set and keep) a GS Mode, then load & exec a PS2 ELF
#-------------------------------------------------------------------------------------------------------------
# Copyright 2009, 2010, 2011 doctorxyz & dlanor
# Copyright 2011, 2012 doctorxyz, SP193 & reprep
# Copyright 2013 Bat Rastard
# Copyright 2014, 2015, 2016 doctorxyz
# Licenced under Academic Free License version 2.0
# Review LICENSE file for further details.
#
*/

#include <tamtypes.h>
#include <kernel.h>
#include <syscallnr.h>

#include "gsm_api.h"
#include "dve_reg.h"

#define MAKE_J(func) (u32)((0x02 << 26) | (((u32)func) / 4)) // Jump (MIPS instruction)
#define NOP          0x00000000                              // No Operation (MIPS instruction)

extern void (*Old_SetGsCrt)(short int interlace, short int mode, short int ffmd);

// Taken from gsKit
// NTSC
#define GS_MODE_NTSC 0x02
// PAL
#define GS_MODE_PAL  0x03

struct GSMDestSetGsCrt
{
    s16 interlace;
    s16 mode;
    s16 ffmd;
} __attribute__((packed));

struct GSMDestGSRegs
{
    u64 pmode;
    u64 smode1;
    u64 smode2;
    u64 srfsh;
    u64 synch1;
    u64 synch2;
    u64 syncv;
    u64 dispfb1;
    u64 display1;
    u64 dispfb2;
    u64 display2;
} __attribute__((packed));

struct GSMFlags
{
    u32 dx_offset;
    u32 dy_offset;
    u8 ADAPTATION_fix;
    u8 PMODE_fix;
    u8 SMODE1_fix;
    u8 SMODE2_fix;
    u8 SRFSH_fix;
    u8 SYNCH_fix;
    u8 SYNCV_fix;
    u8 DISPFB_fix;
    u8 DISPLAY_fix;
    u8 FIELD_fix;
    u8 gs576P_param;
} __attribute__((packed));

extern struct GSMDestSetGsCrt GSMDestSetGsCrt;
extern struct GSMDestGSRegs GSMDestGSRegs;
extern struct GSMFlags GSMFlags;

extern void Hook_SetGsCrt();
extern void GSHandler();
extern volatile u32 MaizoGsMonitorOnly;
extern u64 GSMSourceGSRegs[11];

static int gsInstalled;
/* Transient boot capture: only the SetGsCrt hook exists during play.
 * The trap vector/breakpoint live only for the duration of the game's
 * own SetGsCrt call, so ordinary gameplay runs completely untouched. */
static int gsTransientBoot;
static int gsTransientActive;
static int gsWantFullArm;
/* Post-SetGsCrt hold: libgraph/RW program DISPFB/DISPLAY from user
 * mode immediately after SetGsCrt returns, so ending the transient
 * trap at the return loses exactly those writes. Keep the trap for a
 * short bounded window (poll ticks), disarming early once the core
 * scanout set is complete. Gameplay after disarm is trap-free. */
#define MZ_TRAP_HOLD_FRAMES 30u
#define MZ_TRAP_MIN_AGE     4u
static unsigned gsTrapHoldFrames, gsTrapAge;
static unsigned int KSEG_backup[2]; // Copies of the original words at 0x80000100 and 0x80000104.

/* Update GSM params */
/*-------------------*/
/*-------------------*/
// Update parameters to be enforced by Hook_SetGsCrt syscall hook and GSHandler service routine functions
void UpdateGSMParams(s16 interlace, s16 mode, s16 ffmd, u64 display, u64 syncv, u64 smode2, u32 dx_offset, u32 dy_offset, int k576p_fix, int kGsDxDyOffsetSupported, int FIELD_fix)
{
    unsigned int hvParam = GetGsVParam();
    int gs_DH, gs_DW, gs_DY, gs_DX;

    GSMDestSetGsCrt.interlace = interlace;
    GSMDestSetGsCrt.mode = mode;
    GSMDestSetGsCrt.ffmd = ffmd;

    GSMDestGSRegs.smode2 = (u8)smode2;
    GSMDestGSRegs.display1 = (u64)display;
    GSMDestGSRegs.display2 = (u64)display;
    GSMDestGSRegs.syncv = (u64)syncv;

    GSMFlags.dx_offset = (u32)dx_offset; // X-axis offset -> Use it only when automatic adaptations formulas don't suffice
    GSMFlags.dy_offset = (u32)dy_offset; // Y-axis offset -> Use it only when automatic adaptations formulas don't suffice
    // 0 = Off, 1 = On
    GSMFlags.ADAPTATION_fix = 1; // Default = 1 = On
    GSMFlags.PMODE_fix = 0;      // Default = 0 = Off
    GSMFlags.SMODE1_fix = 0;     // Default = 0 = Off
    GSMFlags.SMODE2_fix = 1;     // Default = 1 = On
    GSMFlags.SRFSH_fix = 0;      // Default = 0 = Off
    GSMFlags.SYNCH_fix = 0;      // Default = 0 = Off
    GSMFlags.SYNCV_fix = 0;      // Default = 0 = Off
    GSMFlags.DISPFB_fix = 1;     // Default = 1 = On
    GSMFlags.DISPLAY_fix = 1;    // Default = 1 = On
    GSMFlags.FIELD_fix = (FIELD_fix ? (1 << 2) : 0);
    GSMFlags.gs576P_param = (k576p_fix ? (1 << 1) : 0) | (hvParam & 1);

    if (kGsDxDyOffsetSupported && (!(mode >= GS_MODE_NTSC && mode <= GS_MODE_PAL))) {
        _GetGsDxDyOffset(mode, &gs_DX, &gs_DY, &gs_DW, &gs_DH);
        GSMFlags.dx_offset += gs_DX;
        GSMFlags.dy_offset += gs_DY;
    }
}

/*------------------------------------------------------------------*/
/* Replace SetGsCrt in kernel. (Graphics Synthesizer Mode Selector) */
/*------------------------------------------------------------------*/
static inline void Install_Hook_SetGsCrt(void)
{
    Old_SetGsCrt = GetSyscallHandler(__NR_SetGsCrt);
    SetSyscall(__NR_SetGsCrt, Hook_SetGsCrt);
}

/*-----------------------------------------------------------------*/
/* Restore original SetGsCrt. (Graphics Synthesizer Mode Selector) */
/*-----------------------------------------------------------------*/
static inline void Remove_Hook_SetGsCrt(void)
{
    SetSyscall(__NR_SetGsCrt, Old_SetGsCrt);
}

/*----------------------------------------------------------------------------------------------------*/
/* Install Display Handler in place of the Core Debug Exception Handler (V_DEBUG handler)             */
/* Exception Vector Address for Debug Level 2 Exception when Stadus.DEV bit is 0 (normal): 0x80000100 */
/* 'Level 2' is a generalization of Error Level (from previous MIPS processors)                       */
/* When this exception is recognized, control is transferred to the applicable service routine;       */
/* in our case the service routine is 'GSHandler'!                                                    */
/*----------------------------------------------------------------------------------------------------*/
static void Install_GSHandler(void)
{
    DI();
    ee_kmode_enter();

    KSEG_backup[0] = *(volatile u32 *)0x80000100;
    KSEG_backup[1] = *(volatile u32 *)0x80000104;

    *(volatile u32 *)0x80000100 = MAKE_J((int)GSHandler);
    *(volatile u32 *)0x80000104 = NOP;
    ee_kmode_exit();

    /* Publish the replacement exception vector before any GS access
     * can trap. The old instruction cache must never be executed
     * with our new breakpoint configuration. */
    FlushCache(0);
    FlushCache(2);
    DI();
    Enable_GSBreakpoint();
    gsInstalled = 1;
    EI();
}

static void Remove_GSHandler(void)
{
    DI();

    Disable_GSBreakpoint();

    // Restore only the vector we installed, never replace a newer owner.
    ee_kmode_enter();
    if (*(volatile u32 *)0x80000100 == MAKE_J((int)GSHandler) &&
        *(volatile u32 *)0x80000104 == NOP) {
        *(volatile u32 *)0x80000100 = KSEG_backup[0];
        *(volatile u32 *)0x80000104 = KSEG_backup[1];
    }
    ee_kmode_exit();
    gsInstalled = 0;
    FlushCache(0);
    FlushCache(2);
    EI();
}

/*-------------------------------------------*/
/* Enable Graphics Synthesizer Mode Selector */
/*-------------------------------------------*/
void EnableGSM(void)
{
    MaizoGsMonitorOnly = 0;
    // Install Hook SetGsCrt
    Install_Hook_SetGsCrt();
    // Install Display Handler
    Install_GSHandler();
}

/*
 * Menu-only recorder. Does not select or force a CRT video mode; the
 * GS write breakpoint forwards game writes unchanged in this mode.
 */
#ifdef MAIZO_IGR_MENU
volatile u32 MaizoGsSeen;
extern volatile u32 MaizoNativeMask, MaizoNativeFieldInvert;
extern volatile u32 MaizoGsFilterMode, MaizoGs480iMode, MaizoGs480iArmed;
static u32 mzSavedBpc, mzSavedDab, mzSavedDabm;

/* Boot-time passive capture without a gameplay trap. PMODE, SMODE2
 * and DISPLAY are write-only GS registers that titles program once
 * (usually through the kernel SetGsCrt) long before any menu chord;
 * they cannot be read back afterwards. Installing only the SetGsCrt
 * hook at boot captures the BIOS writes of each SetGsCrt call (the
 * trap exists only inside that call, see mzGsTransientBegin), while
 * gameplay between SetGsCrt calls runs with no vector and no
 * breakpoint at all. DISPFB, which BIOS SetGsCrt does not program,
 * is captured after the chord arms the full recorder. */
int EnableMaizoGsTransientCapture(void)
{
    u32 bpc;
    if (gsTransientBoot)
        return 1;
    if (gsInstalled)
        return MaizoGsMonitorOnly != 0;
    int intr = DI();
    ee_kmode_enter();
    asm volatile("mfbpc %0\n\tsync.p"
                 : "=r"(bpc));
    if (bpc & 0xe0000000u) {
        ee_kmode_exit();
        if (intr)
            EI();
        return 0;
    }
    mzSavedBpc = bpc;
    asm volatile("mfdab %0\n\tmfdabm %1\n\tsync.p"
                 : "=r"(mzSavedDab), "=r"(mzSavedDabm));
    ee_kmode_exit();
    if (intr)
        EI();
    MaizoGsSeen = 0;
    MaizoGsMonitorOnly = 1;
    if (GetSyscallHandler(__NR_SetGsCrt) != Hook_SetGsCrt)
        Install_Hook_SetGsCrt();
    gsTransientBoot = 1;
    return 1;
}

/* Called from Hook_SetGsCrt asm immediately before the original
 * SetGsCrt runs. In transient boot mode this installs the trap for
 * exactly one call; in legacy GSM / full-arm mode it is a no-op. */
void mzGsTransientBegin(void)
{
    if (!gsTransientBoot || gsInstalled || gsTransientActive)
        return;
    Install_GSHandler();
    gsTransientActive = 1;
    gsTrapHoldFrames = MZ_TRAP_HOLD_FRAMES;
    gsTrapAge = 0;
}

/* Called from Hook_SetGsCrt asm after the CRT setup returns. Ends a
 * transient capture, or re-arms the breakpoint as legacy GSM did. */
void mzGsHookAfterCrt(void)
{
    if (gsTransientActive) {
        if (gsWantFullArm) {
            gsWantFullArm = 0;
            gsTransientActive = 0;
            gsTrapHoldFrames = 0;
            gsTransientBoot = 0; /* owned by the full recorder now */
            return;
        }
        /* Still inside the post-SetGsCrt hold window: refresh it so
         * the draw-environment writes that follow are captured too.
         * MaizoGsTransientPoll() removes the trap when done. */
        gsTrapHoldFrames = MZ_TRAP_HOLD_FRAMES;
        return;
    }
    if (!gsTransientBoot)
        Enable_GSBreakpoint();
}

static int mzGsCoreSeenOK(void)
{
    unsigned en = (unsigned)GSMSourceGSRegs[0] & 3u, need = 5u;
    if (!en)
        return 0;
    if (en & 1u)
        need |= (1u << 8); /* DISPLAY1 */
    if (en & 2u)
        need |= (1u << 10); /* DISPLAY2 */
    return (MaizoGsSeen & need) == need;
}

/* Bounded trap lifetime, driven once per IGR poll tick. Disarms as
 * soon as the core scanout registers are captured (and a minimum age
 * has passed, so immediate user-mode writes are not cut off), or when
 * the hold window expires. No-op outside transient boot capture. */
void MaizoGsTransientPoll(void)
{
    if (!gsTransientActive || gsWantFullArm)
        return;
    if (gsTrapAge < 1000000u)
        gsTrapAge++;
    if ((gsTrapAge >= MZ_TRAP_MIN_AGE && mzGsCoreSeenOK()) ||
        !gsTrapHoldFrames || --gsTrapHoldFrames == 0) {
        Remove_GSHandler();
        gsTransientActive = 0;
        gsTrapHoldFrames = 0;
    }
}

/* Full recorder for an explicit menu session. When transient boot
 * capture already observed the title's SetGsCrt writes, preserve that
 * snapshot instead of clearing it: PMODE/SMODE2/DISPLAY may never be
 * rewritten again during gameplay. */
int EnableMaizoGsMonitor(void)
{
    int i;
    u32 bpc;
    volatile u8 *flags = (volatile u8 *)&GSMFlags;
    if (gsTransientActive) {
        /* Trap and vector are already installed for the hold window:
         * that is exactly the full recorder. Convert in place and
         * preserve the snapshot instead of deferring to a later
         * SetGsCrt that may never come. */
        gsTransientActive = 0;
        gsTrapHoldFrames = 0;
        gsWantFullArm = 0;
        gsTransientBoot = 0;
        return 1;
    }
    if (gsInstalled)
        return MaizoGsMonitorOnly != 0;
    int intr = DI();
    ee_kmode_enter();
    asm volatile("mfbpc %0\n\tsync.p"
                 : "=r"(bpc));
    if (bpc & 0xe0000000u) {
        ee_kmode_exit();
        if (intr)
            EI();
        return 0;
    }
    mzSavedBpc = bpc;
    asm volatile("mfdab %0\n\tmfdabm %1\n\tsync.p"
                 : "=r"(mzSavedDab), "=r"(mzSavedDabm));
    ee_kmode_exit();
    if (intr)
        EI();
    if (!gsTransientBoot) {
        /* A fresh recorder must not reuse stale write-only values. */
        MaizoGsSeen = 0;
        for (i = 0; i < 11; i++)
            GSMSourceGSRegs[i] = 0;
        for (i = 0; i < 19; i++)
            flags[i] = 0;
    }
    MaizoGsMonitorOnly = 1;
    Install_GSHandler(); /* vector is visible before syscall can rearm */
    if (GetSyscallHandler(__NR_SetGsCrt) != Hook_SetGsCrt)
        Install_Hook_SetGsCrt();
    gsTransientBoot = 0; /* the full recorder now owns the hook */
    return 1;
}

/* End a LIVE menu session without losing the boot snapshot: remove
 * only the trap/vector. The SetGsCrt hook and MaizoGsSeen stay, so
 * the next chord re-arms instantly and mode changes still refresh
 * the snapshot. Native transforms keep the handler installed. */
void MaizoGsMonitorPause(void)
{
    if (!gsInstalled || !MaizoGsMonitorOnly)
        return;
    if (MaizoNativeMask || MaizoNativeFieldInvert ||
        MaizoGsFilterMode || MaizoGs480iMode || MaizoGs480iArmed)
        return;
    Remove_GSHandler();
    gsTransientBoot = 1;
}

void MaizoGsMonitorEnd(int force)
{
    if (gsTransientBoot && !gsInstalled) {
        if (!force)
            return;
        if (GetSyscallHandler(__NR_SetGsCrt) == Hook_SetGsCrt)
            Remove_Hook_SetGsCrt();
        gsTransientBoot = 0;
        MaizoGsMonitorOnly = 0;
        MaizoGsSeen = 0;
        return;
    }
    if (!gsInstalled || !MaizoGsMonitorOnly)
        return;
    if (!force && (MaizoNativeMask || MaizoNativeFieldInvert ||
                   MaizoGsFilterMode || MaizoGs480iMode || MaizoGs480iArmed))
        return;
    DisableGSM();
    /* Restore the idle debug comparator state borrowed for capture. */
    int intr = DI();
    ee_kmode_enter();
    asm volatile("mtdab %0\n\tmtdabm %1\n\tsync.p\n\tmtbpc %2\n\tsync.p" ::
                     "r"(mzSavedDab),
                 "r"(mzSavedDabm), "r"(mzSavedBpc)
                 : "memory");
    ee_kmode_exit();
    if (intr)
        EI();
    MaizoGsSeen = 0;
    if (force) {
        MaizoNativeMask = MaizoNativeFieldInvert = MaizoGsFilterMode = 0;
        MaizoGs480iMode = MaizoGs480iArmed = 0;
    }
}
#endif

/*--------------------------------------------*/
/* Disable Graphics Synthesizer Mode Selector */
/*--------------------------------------------*/
void DisableGSM(void)
{
    if (!gsInstalled) {
        if (gsTransientBoot) {
            if (GetSyscallHandler(__NR_SetGsCrt) == Hook_SetGsCrt)
                Remove_Hook_SetGsCrt();
            gsTransientBoot = 0;
            MaizoGsMonitorOnly = 0;
        }
        return;
    }
    // Disable trapping before changing the mode or restoring the vector.
    Remove_GSHandler();
    if (GetSyscallHandler(__NR_SetGsCrt) == Hook_SetGsCrt)
        Remove_Hook_SetGsCrt();
    MaizoGsMonitorOnly = 0;
}

/*--------------------------------------------*/
/* Set up the DVE for 576P mode               */
/*--------------------------------------------*/
void setdve_576P(void)
{ // The parameters are exactly the same as the 480P mode's. Regardless of the model, GS revision or region.
    dve_prepare_bus();

    dve_set_reg(0x77, 0x11);
    dve_set_reg(0x93, 0x01);
    dve_set_reg(0x91, 0x02);
}
