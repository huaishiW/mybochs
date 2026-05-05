/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//   Copyright (c) 2010-2020 Stanislav Shwartsman
//          Written by Stanislav Shwartsman [sshwarts at sourceforge net]
//
//  This library is free software; you can redistribute it and/or
//  modify it under the terms of the GNU Lesser General Public
//  License as published by the Free Software Foundation; either
//  version 2 of the License, or (at your option) any later version.
//
//  This library is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
//  Lesser General Public License for more details.
//
//  You should have received a copy of the GNU Lesser General Public
//  License along with this library; if not, write to the Free Software
//  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA B 02110-1301 USA
//
/////////////////////////////////////////////////////////////////////////

#define NEED_CPU_REG_SHORTCUTS 1
#include "bochs.h"
#include "wucpu.h"
#include "cpuid.h"
#define LOG_THIS BX_CPU_THIS_PTR

#if BX_SUPPORT_SVM
#include "svm.h"
#endif

#if BX_SUPPORT_APIC
#include "apic.h"
#endif

#if BX_CPU_LEVEL >= 6

XSaveRestoreStateHelper xsave_restore[xcr0_t::BX_XCR0_LAST] = { {0, 0, NULL, NULL, NULL, NULL} };

void BX_CPU_C::xsave_xrestor_init(void)
{
    // XCR0[0]: x87 state
    xsave_restore[xcr0_t::BX_XCR0_FPU_BIT].len = XSAVE_FPU_STATE_LEN;
    xsave_restore[xcr0_t::BX_XCR0_FPU_BIT].offset = XSAVE_FPU_STATE_OFFSET;
    xsave_restore[xcr0_t::BX_XCR0_FPU_BIT].xstate_in_use_method = &BX_CPU_C::xsave_x87_state_xinuse;
    xsave_restore[xcr0_t::BX_XCR0_FPU_BIT].xsave_method = &BX_CPU_C::xsave_x87_state;
    xsave_restore[xcr0_t::BX_XCR0_FPU_BIT].xrstor_method = &BX_CPU_C::xrstor_x87_state;
    xsave_restore[xcr0_t::BX_XCR0_FPU_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_x87_state;

    // XCR0[1]: SSE state
    xsave_restore[xcr0_t::BX_XCR0_SSE_BIT].len = XSAVE_SSE_STATE_LEN;
    xsave_restore[xcr0_t::BX_XCR0_SSE_BIT].offset = XSAVE_SSE_STATE_OFFSET;
    xsave_restore[xcr0_t::BX_XCR0_SSE_BIT].xstate_in_use_method = &BX_CPU_C::xsave_sse_state_xinuse;
    xsave_restore[xcr0_t::BX_XCR0_SSE_BIT].xsave_method = &BX_CPU_C::xsave_sse_state;
    xsave_restore[xcr0_t::BX_XCR0_SSE_BIT].xrstor_method = &BX_CPU_C::xrstor_sse_state;
    xsave_restore[xcr0_t::BX_XCR0_SSE_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_sse_state;

#if BX_SUPPORT_AVX
    // XCR0[2]: YMM state
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_AVX)) {
        xsave_restore[xcr0_t::BX_XCR0_YMM_BIT].len = XSAVE_YMM_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_YMM_BIT].offset = XSAVE_YMM_STATE_OFFSET;
        xsave_restore[xcr0_t::BX_XCR0_YMM_BIT].xstate_in_use_method = &BX_CPU_C::xsave_ymm_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_YMM_BIT].xsave_method = &BX_CPU_C::xsave_ymm_state;
        xsave_restore[xcr0_t::BX_XCR0_YMM_BIT].xrstor_method = &BX_CPU_C::xrstor_ymm_state;
        xsave_restore[xcr0_t::BX_XCR0_YMM_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_ymm_state;
    }
#endif

    // XCR0[3]: BNDREGS state (not implemented, deprecated)
    // XCR0[4]: BNDCFG state (not implemented, deprecated)

#if BX_SUPPORT_EVEX
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_AVX512)) {
        // XCR0[5]: OPMASK state
        xsave_restore[xcr0_t::BX_XCR0_OPMASK_BIT].len = XSAVE_OPMASK_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_OPMASK_BIT].offset = XSAVE_OPMASK_STATE_OFFSET;
        xsave_restore[xcr0_t::BX_XCR0_OPMASK_BIT].xstate_in_use_method = &BX_CPU_C::xsave_opmask_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_OPMASK_BIT].xsave_method = &BX_CPU_C::xsave_opmask_state;
        xsave_restore[xcr0_t::BX_XCR0_OPMASK_BIT].xrstor_method = &BX_CPU_C::xrstor_opmask_state;
        xsave_restore[xcr0_t::BX_XCR0_OPMASK_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_opmask_state;

        // XCR0[6]: ZMM_HI256 state
        xsave_restore[xcr0_t::BX_XCR0_ZMM_HI256_BIT].len = XSAVE_ZMM_HI256_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_ZMM_HI256_BIT].offset = XSAVE_ZMM_HI256_STATE_OFFSET;
        xsave_restore[xcr0_t::BX_XCR0_ZMM_HI256_BIT].xstate_in_use_method = &BX_CPU_C::xsave_zmm_hi256_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_ZMM_HI256_BIT].xsave_method = &BX_CPU_C::xsave_zmm_hi256_state;
        xsave_restore[xcr0_t::BX_XCR0_ZMM_HI256_BIT].xrstor_method = &BX_CPU_C::xrstor_zmm_hi256_state;
        xsave_restore[xcr0_t::BX_XCR0_ZMM_HI256_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_zmm_hi256_state;

        // XCR0[7]: ZMM_HI state
        xsave_restore[xcr0_t::BX_XCR0_HI_ZMM_BIT].len = XSAVE_HI_ZMM_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_HI_ZMM_BIT].offset = XSAVE_HI_ZMM_STATE_OFFSET;
        xsave_restore[xcr0_t::BX_XCR0_HI_ZMM_BIT].xstate_in_use_method = &BX_CPU_C::xsave_hi_zmm_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_HI_ZMM_BIT].xsave_method = &BX_CPU_C::xsave_hi_zmm_state;
        xsave_restore[xcr0_t::BX_XCR0_HI_ZMM_BIT].xrstor_method = &BX_CPU_C::xrstor_hi_zmm_state;
        xsave_restore[xcr0_t::BX_XCR0_HI_ZMM_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_hi_zmm_state;
    }
#endif

    // XCR0[8]: Processor Trace state (not implemented)

#if BX_SUPPORT_PKEYS
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_PKU)) {
        // XCR0[9]: PKRU state
        xsave_restore[xcr0_t::BX_XCR0_PKRU_BIT].len = XSAVE_PKRU_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_PKRU_BIT].offset = XSAVE_PKRU_STATE_OFFSET;
        xsave_restore[xcr0_t::BX_XCR0_PKRU_BIT].xstate_in_use_method = &BX_CPU_C::xsave_pkru_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_PKRU_BIT].xsave_method = &BX_CPU_C::xsave_pkru_state;
        xsave_restore[xcr0_t::BX_XCR0_PKRU_BIT].xrstor_method = &BX_CPU_C::xrstor_pkru_state;
        xsave_restore[xcr0_t::BX_XCR0_PKRU_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_pkru_state;
    }
#endif

    // XCR0[10]: PASID state (not implemented, IA32_XSS only)

#if BX_SUPPORT_CET
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_CET)) {
        // XCR0[11]: CET User State
        xsave_restore[xcr0_t::BX_XCR0_CET_U_BIT].len = XSAVE_CET_U_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_CET_U_BIT].offset = 0;    // IA32_XSS only
        xsave_restore[xcr0_t::BX_XCR0_CET_U_BIT].xstate_in_use_method = &BX_CPU_C::xsave_cet_u_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_CET_U_BIT].xsave_method = &BX_CPU_C::xsave_cet_u_state;
        xsave_restore[xcr0_t::BX_XCR0_CET_U_BIT].xrstor_method = &BX_CPU_C::xrstor_cet_u_state;
        xsave_restore[xcr0_t::BX_XCR0_CET_U_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_cet_u_state;

        // XCR0[12]: CET Supervisor State
        xsave_restore[xcr0_t::BX_XCR0_CET_S_BIT].len = XSAVE_CET_S_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_CET_S_BIT].offset = 0;    // IA32_XSS only
        xsave_restore[xcr0_t::BX_XCR0_CET_S_BIT].xstate_in_use_method = &BX_CPU_C::xsave_cet_s_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_CET_S_BIT].xsave_method = &BX_CPU_C::xsave_cet_s_state;
        xsave_restore[xcr0_t::BX_XCR0_CET_S_BIT].xrstor_method = &BX_CPU_C::xrstor_cet_s_state;
        xsave_restore[xcr0_t::BX_XCR0_CET_S_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_cet_s_state;
    }
#endif

    // XCR0[13]: HDC state (not implemented, IA32_XSS only)

#if BX_SUPPORT_UINTR
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_UINTR)) {
        // XCR0[14]: UINTR State
        xsave_restore[xcr0_t::BX_XCR0_UINTR_BIT].len = XSAVE_UINTR_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_UINTR_BIT].offset = 0;    // IA32_XSS only
        xsave_restore[xcr0_t::BX_XCR0_UINTR_BIT].xstate_in_use_method = &BX_CPU_C::xsave_uintr_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_UINTR_BIT].xsave_method = &BX_CPU_C::xsave_uintr_state;
        xsave_restore[xcr0_t::BX_XCR0_UINTR_BIT].xrstor_method = &BX_CPU_C::xrstor_uintr_state;
        xsave_restore[xcr0_t::BX_XCR0_UINTR_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_uintr_state;
    }
#endif

    // XCR0[15]: LBR state (not implemented)
    // XCR0[16]: HWP state (not implemented)

    // XCR0[17]: AMX XTILECFG state
    // XCR0[18]: AMX XTILEDATA state
#if BX_SUPPORT_AMX
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_AMX)) {
        // XCR0[17]: AMX XTILECFG state
        xsave_restore[xcr0_t::BX_XCR0_XTILECFG_BIT].len = XSAVE_XTILECFG_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_XTILECFG_BIT].offset = XSAVE_XTILECFG_STATE_OFFSET;
        xsave_restore[xcr0_t::BX_XCR0_XTILECFG_BIT].xstate_in_use_method = &BX_CPU_C::xsave_tilecfg_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_XTILECFG_BIT].xsave_method = &BX_CPU_C::xsave_tilecfg_state;
        xsave_restore[xcr0_t::BX_XCR0_XTILECFG_BIT].xrstor_method = &BX_CPU_C::xrstor_tilecfg_state;
        xsave_restore[xcr0_t::BX_XCR0_XTILECFG_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_tilecfg_state;

        // XCR0[18]: AMX XTILEDATA state
        xsave_restore[xcr0_t::BX_XCR0_XTILEDATA_BIT].len = XSAVE_XTILEDATA_STATE_LEN;
        xsave_restore[xcr0_t::BX_XCR0_XTILEDATA_BIT].offset = XSAVE_XTILEDATA_STATE_OFFSET;
        xsave_restore[xcr0_t::BX_XCR0_XTILEDATA_BIT].xstate_in_use_method = &BX_CPU_C::xsave_tiledata_state_xinuse;
        xsave_restore[xcr0_t::BX_XCR0_XTILEDATA_BIT].xsave_method = &BX_CPU_C::xsave_tiledata_state;
        xsave_restore[xcr0_t::BX_XCR0_XTILEDATA_BIT].xrstor_method = &BX_CPU_C::xrstor_tiledata_state;
        xsave_restore[xcr0_t::BX_XCR0_XTILEDATA_BIT].xrstor_init_method = &BX_CPU_C::xrstor_init_tiledata_state;
    }
#endif

    // XCR0[19]: APX state (not implemented)
}

#if BX_CPU_LEVEL >= 5

Bit32u BX_CPU_C::get_efer_allow_mask(void)
{
    Bit32u efer_allowed_mask = 0;

    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_NX))
        efer_allowed_mask |= BX_EFER_NXE_MASK;
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_SYSCALL_SYSRET_LEGACY))
        efer_allowed_mask |= BX_EFER_SCE_MASK;
#if BX_SUPPORT_X86_64
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_LONG_MODE)) {
        efer_allowed_mask |= (BX_EFER_SCE_MASK | BX_EFER_LME_MASK | BX_EFER_LMA_MASK);
        if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_FFXSR))
            efer_allowed_mask |= BX_EFER_FFXSR_MASK;
#if BX_SUPPORT_SVM
        if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_SVM))
            efer_allowed_mask |= BX_EFER_SVME_MASK;
#endif
        if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_TCE))
            efer_allowed_mask |= BX_EFER_TCE_MASK;
    }
#endif

    return efer_allowed_mask;
}

#endif

Bit32u BX_CPU_C::get_xcr0_allow_mask(void)
{
    Bit32u allowMask = BX_XCR0_FPU_MASK | BX_XCR0_SSE_MASK;
#if BX_SUPPORT_AVX
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_AVX))
        allowMask |= BX_XCR0_YMM_MASK;
#if BX_SUPPORT_EVEX
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_AVX512))
        allowMask |= BX_XCR0_OPMASK_MASK | BX_XCR0_ZMM_HI256_MASK | BX_XCR0_HI_ZMM_MASK;
#endif
#endif // BX_SUPPORT_AVX
#if BX_SUPPORT_PKEYS
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_PKU))
        allowMask |= BX_XCR0_PKRU_MASK;
#endif
#if BX_SUPPORT_AMX
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_AMX))
        allowMask |= BX_XCR0_XTILE_BITS_MASK;
#endif
    return allowMask;
}

Bit32u BX_CPU_C::get_ia32_xss_allow_mask(void)
{
    Bit32u ia32_xss_support_mask = 0;
#if BX_SUPPORT_CET
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_CET))
        ia32_xss_support_mask |= BX_XCR0_CET_U_MASK | BX_XCR0_CET_S_MASK;
#endif
#if BX_SUPPORT_UINTR
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_UINTR))
        ia32_xss_support_mask |= BX_XCR0_UINTR_MASK;
#endif
    return ia32_xss_support_mask;
}

#endif

#if BX_CPU_LEVEL >= 5
Bit32u BX_CPU_C::get_cr4_allow_mask(void)
{
    Bit32u allowMask = 0;

    // CR4 bits definitions:
    //   [31-28] Reserved, Must be Zero
    //   [27]    LASS: Linear Address Separation Enable R/W
    //   [26]    Reserved, Must be Zero
    //   [25]    UINTR: User Level Interrupt Enable R/W
    //   [24]    PKS: Protection Keys Supervisor Enable R/W
    //   [23]    CET: Control Flow Enforcement R/W
    //   [22]    PKE: Protection Keys Enable R/W
    //   [21]    SMAP: Supervisor Mode Access Prevention R/W
    //   [20]    SMEP: Supervisor Mode Execution Protection R/W
    //   [19]    Reserved, Must be Zero
    //   [18]    OSXSAVE: Operating System XSAVE Support R/W
    //   [17]    PCIDE: PCID Support R/W
    //   [16]    FSGSBASE: FS/GS BASE access R/W
    //   [15]    Reserved, Must be Zero
    //   [14]    SMXE: SMX Extensions R/W
    //   [13]    VMXE: VMX Extensions R/W
    //   [12]    LA57, 57-bit Linear Address and 5-level paging
    //   [11]    UMIP: User Mode Instruction Prevention R/W
    //   [10]    OSXMMEXCPT: Operating System Unmasked Exception Support R/W
    //   [9]     OSFXSR: Operating System FXSAVE/FXRSTOR Support R/W
    //   [8]     PCE: Performance-Monitoring Counter Enable R/W
    //   [7]     PGE: Page-Global Enable R/W
    //   [6]     MCE: Machine Check Enable R/W
    //   [5]     PAE: Physical-Address Extension R/W
    //   [4]     PSE: Page Size Extensions R/W
    //   [3]     DE: Debugging Extensions R/W
    //   [2]     TSD: Time Stamp Disable R/W
    //   [1]     PVI: Protected-Mode Virtual Interrupts R/W
    //   [0]     VME: Virtual-8086 Mode Extensions R/W

    /* VME */
    if (is_cpu_extension_supported(BX_ISA_VME))
        allowMask |= BX_CR4_VME_MASK | BX_CR4_PVI_MASK;

    if (is_cpu_extension_supported(BX_ISA_PENTIUM))
        allowMask |= BX_CR4_TSD_MASK;

    if (is_cpu_extension_supported(BX_ISA_DEBUG_EXTENSIONS))
        allowMask |= BX_CR4_DE_MASK;

    if (is_cpu_extension_supported(BX_ISA_PSE))
        allowMask |= BX_CR4_PSE_MASK;

#if BX_CPU_LEVEL >= 6
    if (is_cpu_extension_supported(BX_ISA_PAE))
        allowMask |= BX_CR4_PAE_MASK;
#endif

    // NOTE: exception 18 (#MC) never appears in Bochs
    allowMask |= BX_CR4_MCE_MASK;

#if BX_CPU_LEVEL >= 6
    if (is_cpu_extension_supported(BX_ISA_PGE))
        allowMask |= BX_CR4_PGE_MASK;

    allowMask |= BX_CR4_PCE_MASK;

    /* OSFXSR */
    if (is_cpu_extension_supported(BX_ISA_SSE))
        allowMask |= BX_CR4_OSFXSR_MASK;

    /* OSXMMEXCPT */
    if (is_cpu_extension_supported(BX_ISA_SSE))
        allowMask |= BX_CR4_OSXMMEXCPT_MASK;

#if BX_SUPPORT_VMX
    if (is_cpu_extension_supported(BX_ISA_VMX))
        allowMask |= BX_CR4_VMXE_MASK;
#endif

    if (is_cpu_extension_supported(BX_ISA_SMX))
        allowMask |= BX_CR4_SMXE_MASK;

#if BX_SUPPORT_X86_64
    if (is_cpu_extension_supported(BX_ISA_PCID))
        allowMask |= BX_CR4_PCIDE_MASK;

    if (is_cpu_extension_supported(BX_ISA_FSGSBASE))
        allowMask |= BX_CR4_FSGSBASE_MASK;
#endif

    /* OSXSAVE */
    if (is_cpu_extension_supported(BX_ISA_XSAVE))
        allowMask |= BX_CR4_OSXSAVE_MASK;

    if (is_cpu_extension_supported(BX_ISA_SMEP))
        allowMask |= BX_CR4_SMEP_MASK;

    if (is_cpu_extension_supported(BX_ISA_SMAP))
        allowMask |= BX_CR4_SMAP_MASK;

#if BX_SUPPORT_PKEYS
    if (is_cpu_extension_supported(BX_ISA_PKU))
        allowMask |= BX_CR4_PKE_MASK;
#endif

    if (is_cpu_extension_supported(BX_ISA_UMIP))
        allowMask |= BX_CR4_UMIP_MASK;

#if BX_SUPPORT_X86_64
    if (is_cpu_extension_supported(BX_ISA_LA57))
        allowMask |= BX_CR4_LA57_MASK;
#endif

#if BX_SUPPORT_CET
    if (is_cpu_extension_supported(BX_ISA_CET))
        allowMask |= BX_CR4_CET_MASK;
#endif

#if BX_SUPPORT_PKEYS
    if (is_cpu_extension_supported(BX_ISA_PKS))
        allowMask |= BX_CR4_PKS_MASK;
#endif

#if BX_SUPPORT_UINTR
    if (is_cpu_extension_supported(BX_ISA_UINTR))
        allowMask |= BX_CR4_UINTR_MASK;
#endif

    if (is_cpu_extension_supported(BX_ISA_LASS))
        allowMask |= BX_CR4_LASS_MASK;
#endif

    return allowMask;
}

bool BX_CPP_AttrRegparmN(1) BX_CPU_C::check_CR4(bx_address cr4_val)
{
    // check if trying to set undefined bits
    if (cr4_val & ~((bx_address)BX_CPU_THIS_PTR cr4_suppmask)) {
//error        BX_ERROR(("check_CR4(): write of 0x%08x not supported (allowMask=0x%x)", (Bit32u)cr4_val, BX_CPU_THIS_PTR cr4_suppmask));
        return false;
    }

    bx_cr4_t temp_cr4;
    temp_cr4.set32((Bit32u)cr4_val);

#if BX_SUPPORT_X86_64
    if (long_mode()) {
        if (!temp_cr4.get_PAE()) {
//error            BX_ERROR(("check_CR4(): attempt to clear CR4.PAE when EFER.LMA=1"));
            return false;
        }

        if (temp_cr4.get_LA57() != BX_CPU_THIS_PTR cr4.get_LA57()) {
//error            BX_ERROR(("check_CR4(): attempt to change CR4.LA57 when EFER.LMA=1"));
            return false;
        }
    }
    else {
        if (temp_cr4.get_PCIDE()) {
//error            BX_ERROR(("check_CR4(): attempt to set CR4.PCIDE when EFER.LMA=0"));
            return false;
        }
    }
#endif

#if BX_SUPPORT_VMX
    if (!temp_cr4.get_VMXE()) {
        if (BX_CPU_THIS_PTR in_vmx) {
            BX_ERROR(("check_CR4(): attempt to clear CR4.VMXE in vmx mode"));
            return false;
        }
    }
    else {
        if (BX_CPU_THIS_PTR in_smm) {
            BX_ERROR(("check_CR4(): attempt to set CR4.VMXE in smm mode"));
            return false;
        }
    }
#endif

    return true;
}

bool BX_CPU_C::SetCR4(bxInstruction_c* i, bx_address val)
{
    if (!check_CR4(val)) return false;

#if BX_SUPPORT_CET
    if ((val & BX_CR4_CET_MASK) && !BX_CPU_THIS_PTR cr0.get_WP()) {
//error        BX_ERROR(("check_CR4(): attempt to set CR4.CET when CR0.WP=0"));
        return false;
    }
#endif

#if BX_CPU_LEVEL >= 6
    // Modification of PGE,PAE,PSE,PCIDE,SMEP flushes TLB cache according to docs.
    if ((val & BX_CR4_FLUSH_TLB_MASK) != (BX_CPU_THIS_PTR cr4.val32 & BX_CR4_FLUSH_TLB_MASK)) {
        // reload PDPTR if needed
        if (BX_CPU_THIS_PTR cr0.get_PG() && (val & BX_CR4_PAE_MASK) != 0 && !long_mode()) {
            if (!CheckPDPTR(BX_CPU_THIS_PTR cr3)) {
//error                BX_ERROR(("SetCR4(): PDPTR check failed !"));
                return false;
            }
        }
#if BX_SUPPORT_X86_64
        else {
            // if trying to enable CR4.PCIDE
            if (!BX_CPU_THIS_PTR cr4.get_PCIDE() && (val & BX_CR4_PCIDE_MASK)) {
                if (BX_CPU_THIS_PTR cr3 & 0xfff) {
//error                    BX_ERROR(("SetCR4(): Attempt to enable CR4.PCIDE with non-zero PCID !"));
                    return false;
                }
            }
        }
#endif
        TLB_flush(); // Flush Global entries also.
    }
#endif

#if BX_SUPPORT_SVM
    if (BX_CPU_THIS_PTR in_svm_guest) {
        if (SVM_CR_WRITE_INTERCEPTED(4)) {
            if (BX_SUPPORT_SVM_EXTENSION(BX_CPUID_SVM_DECODE_ASSIST))
                Svm_Vmexit(SVM_VMEXIT_CR4_WRITE, BX_SVM_CR_WRITE_MASK | i->src());
            else
                Svm_Vmexit(SVM_VMEXIT_CR4_WRITE);
        }
    }
#endif

    BX_CPU_THIS_PTR cr4.set32((Bit32u)val);

    handleFpuMmxModeChange();
#if BX_CPU_LEVEL >= 6
    handleSseModeChange();
#if BX_SUPPORT_AVX
    handleAvxModeChange();
#endif
#endif

    // re-calculate protection keys if CR4.PKE/CR4.PKS was set
#if BX_SUPPORT_PKEYS
    set_PKeys(BX_CPU_THIS_PTR pkru, BX_CPU_THIS_PTR pkrs);
#endif

#if BX_SUPPORT_X86_64
    BX_CPU_THIS_PTR linaddr_width = BX_CPU_THIS_PTR cr4.get_LA57() ? 57 : 48;
#endif

    return true;
}
#endif // BX_CPU_LEVEL >= 5


bool BX_CPP_AttrRegparmN(1) BX_CPU_C::check_CR0(bx_address cr0_val)
{
    bx_cr0_t temp_cr0;

#if BX_SUPPORT_X86_64
    if (GET32H(cr0_val)) {
//error        BX_ERROR(("check_CR0(): trying to set CR0 > 32 bits"));
        return false;
    }
#endif

    temp_cr0.set32((Bit32u)cr0_val);

#if BX_SUPPORT_SVM
    if (!BX_CPU_THIS_PTR in_svm_guest) // it should be fine to enter paged real mode in SVM guest
#endif
    {
        if (temp_cr0.get_PG() && !temp_cr0.get_PE()) {
//error            BX_ERROR(("check_CR0(0x%08x): attempt to set CR0.PG with CR0.PE cleared !", temp_cr0.get32()));
            return false;
        }
    }

#if BX_CPU_LEVEL >= 4
    if (temp_cr0.get_NW() && !temp_cr0.get_CD()) {
//error        BX_ERROR(("check_CR0(0x%08x): attempt to set CR0.NW with CR0.CD cleared !", temp_cr0.get32()));
        return false;
    }
#endif

#if BX_SUPPORT_VMX
    if (BX_CPU_THIS_PTR in_vmx) {
        if (!temp_cr0.get_NE()) {
            BX_ERROR(("check_CR0(0x%08x): attempt to clear CR0.NE in vmx mode !", temp_cr0.get32()));
            return false;
        }
        if (!BX_CPU_THIS_PTR in_vmx_guest && !BX_CPU_THIS_PTR vmcs.vmexec_ctrls2.UNRESTRICTED_GUEST()) {
            if (!temp_cr0.get_PE() || !temp_cr0.get_PG()) {
                BX_ERROR(("check_CR0(0x%08x): attempt to clear CR0.PE/CR0.PG in vmx mode !", temp_cr0.get32()));
                return false;
            }
        }
    }
#endif

    return true;
}

#if BX_CPU_LEVEL >= 5
bool BX_CPP_AttrRegparmN(1) BX_CPU_C::SetEFER(bx_address val_64)
{
    Bit32u val32 = (Bit32u)val_64;

    if (val_64 & ~((Bit64u)BX_CPU_THIS_PTR efer_suppmask)) {
//error        BX_ERROR(("SetEFER(0x%08x): attempt to set reserved bits of EFER MSR !", val32));
        return false;
    }

#if BX_SUPPORT_X86_64
    /* #GP(0) if changing EFER.LME when cr0.pg = 1 */
    if ((BX_CPU_THIS_PTR efer.get_LME() != ((val32 >> 8) & 1)) &&
        BX_CPU_THIS_PTR  cr0.get_PG())
    {
//error        BX_ERROR(("SetEFER: attempt to change LME when CR0.PG=1"));
        return false;
    }
#endif

#if BX_SUPPORT_SVM
    if (val32 & BX_EFER_SVME_MASK) {
        if (BX_CPU_THIS_PTR msr.svm_vm_cr & BX_VM_CR_MSR_SVMDIS_MASK)
            return false;
    }
#endif

    BX_CPU_THIS_PTR efer.set32((val32 & BX_CPU_THIS_PTR efer_suppmask & ~BX_EFER_LMA_MASK)
        | (BX_CPU_THIS_PTR efer.get32() & BX_EFER_LMA_MASK)); // keep LMA untouched

    return true;
}
#endif

