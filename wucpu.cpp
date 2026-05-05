/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2001-2018  The Bochs Project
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
/////////////////////////////////////////////////////////////////////////

#define NEED_CPU_REG_SHORTCUTS 1
#include "bochs.h"
#include "wucpu.h"
#define LOG_THIS BX_CPU_THIS_PTR

#include "memory-bochs.h"
#include "pc_system.h"
#include "cpustats.h"

#include "md5.h"

void qwq() {
    printf("此处遗漏函数");
}

Bit8u g_test_buff[1024 * 1024 * 1] = { 0 };
Bit8u g_test_buff1[1024 * 1024 * 1] = { 0 };
int w_icount = 0;

//cpu.cc 33
#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS

#define BX_SYNC_TIME_IF_SINGLE_PROCESSOR(allowed_delta) {                               \
  if (BX_SMP_PROCESSORS == 1) {                                                         \
    Bit32u delta = (Bit32u)(BX_CPU_THIS_PTR icount - BX_CPU_THIS_PTR icount_last_sync); \
    if (delta >= allowed_delta) {                                                       \
      BX_CPU_THIS_PTR sync_icount();                                                    \
      BX_TICKN(delta);                                                                  \
    }                                                                                   \
  }                                                                                     \
}

#else

#define BX_SYNC_TIME_IF_SINGLE_PROCESSOR(allowed_delta) \
  if (BX_SMP_PROCESSORS == 1) BX_TICK1()

#endif

jmp_buf BX_CPU_C::jmp_buf_env; //cpu.cc 52

//cpu.cc 129
void BX_CPU_C::cpu_loop(void)
{
#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS
    volatile Bit8u stack_anchor = 0;

    BX_CPU_THIS_PTR cpuloop_stack_anchor = &stack_anchor;
#endif

#if BX_DEBUGGER
    BX_ASSERT(!bx_dbg.debugger_active);
#endif
#if 0 //注释 时钟第一条指令用不上先注释
    if (setjmp(BX_CPU_THIS_PTR jmp_buf_env)) {
        // can get here only from exception function or VMEXIT
        BX_CPU_THIS_PTR icount++;
        BX_SYNC_TIME_IF_SINGLE_PROCESSOR(0);
#if BX_GDBSTUB
        if (gdbstub_instruction_epilog() || bx_dbg.gdbstub_enabled) return;
#endif

    }
#endif

    // We get here either by a normal function call, or by a longjmp
    // back from an exception() call.  In either case, commit the
    // new EIP/ESP, and set up other environmental fields.  This code
    // mirrors similar code below, after the interrupt() call.
    BX_CPU_THIS_PTR prev_rip = RIP; // commit new EIP
    BX_CPU_THIS_PTR speculative_rsp = false;

#if BX_SUPPORT_CET && BX_SUPPORT_VMX
    if (BX_CPU_THIS_PTR in_vmx_guest) {
        VMCS_CACHE* vm = &BX_CPU_THIS_PTR vmcs;
        if (vm->shadow_stack_prematurely_busy)
            BX_PANIC(("Shadow stack prematurely busy is left set !"));
        vm->shadow_stack_prematurely_busy = false; // for safety
    }
#endif

    while (1) {

#if 0 //注释，这一部分是中断的
        // check on events which occurred for previous instructions (traps)
        // and ones which are asynchronous to the CPU (hardware interrupts)
        if (BX_CPU_THIS_PTR async_event) {
            if (handleAsyncEvent()) {
                // If request to return to caller ASAP.
                return;
            }
        }
#endif

        bxICacheEntry_c* entry = getICacheEntry();
        bxInstruction_c* i = entry->i;

#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS
        for (;;) {
            // want to allow changing of the instruction inside instrumentation callback
            BX_INSTR_BEFORE_EXECUTION(BX_CPU_ID, i);
            RIP += i->ilen();
            // when handlers chaining is enabled this single call will execute entire trace
            BX_CPU_CALL_METHOD(i->execute1, (i)); // might iterate repeat instruction

            BX_SYNC_TIME_IF_SINGLE_PROCESSOR(0);

        //注释    if (BX_CPU_THIS_PTR async_event) break;

            i = getICacheEntry()->i;
        }
#else // BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS == 0

        bxInstruction_c* last = i + (entry->tlen);

        for (;;) {

            int cpudatalen = sizeof(bx_gen_reg_t);

            // want to allow changing of the instruction inside instrumentation callback
            BX_INSTR_BEFORE_EXECUTION(BX_CPU_ID, i);
            RIP += i->ilen();
            if (w_icount == 0)
            {
                printf("stop");
            }
            BX_CPU_CALL_METHOD(i->execute1, (i)); // might iterate repeat instruction

            memcpy(g_test_buff, BX_CPU_THIS_PTR gen_reg, cpudatalen * 20);
            unsigned char* qwq = (unsigned char*)g_test_buff;
            unsigned char decrypt[16];
            MD5_CTX md5;
            MD5Init(&md5);
            //MD5Update(&md5, qwq, (32 + 1) * 8);
            MD5Update(&md5, qwq, cpudatalen * 20);// +gp_ComputerData->mp_cmpt_data->bc_data.FWCfgStateDEV.entries[0]->len + gp_ComputerData->mp_cmpt_data->bc_data.FWCfgStateDEV.entries[1]->len);

            MD5Final(&md5, decrypt);

            printf("\n%05d: ", w_icount++);


            for (int j = 0; j < 4; j++)
            {
                printf("%02x", decrypt[j]);
            }
            printf(" RIP=%ld ", RIP);

            if (w_icount == 17)
            {
                int ht = 0;
            }

            BX_CPU_THIS_PTR prev_rip = RIP; // commit new RIP
            BX_INSTR_AFTER_EXECUTION(BX_CPU_ID, i);
            BX_CPU_THIS_PTR icount++;

            BX_SYNC_TIME_IF_SINGLE_PROCESSOR(0);

            // note instructions generating exceptions never reach this point
#if BX_GDBSTUB
            if (gdbstub_instruction_epilog()) return;
#endif

            if (BX_CPU_THIS_PTR async_event) break;

            if (++i == last) {
                entry = getICacheEntry();
                i = entry->i;
                last = i + (entry->tlen);
            }
        }
#endif

        // clear stop trace magic indication that probably was set by repeat or branch32/64
    //注释    BX_CPU_THIS_PTR async_event &= ~BX_ASYNC_EVENT_STOP_TRACE;

    }  // while (1)
}

#include "ia_opcodes.h"

bxICacheEntry_c* BX_CPU_C::getICacheEntry(void)
{
    bx_address eipBiased = RIP + BX_CPU_THIS_PTR eipPageBias;

    if (eipBiased >= BX_CPU_THIS_PTR eipPageWindowSize) {
        prefetch();
        eipBiased = RIP + BX_CPU_THIS_PTR eipPageBias;
    }

    INC_ICACHE_STAT(iCacheLookups);

    bx_phy_address pAddr = BX_CPU_THIS_PTR pAddrFetchPage + eipBiased;
    bxICacheEntry_c* entry = BX_CPU_THIS_PTR iCache.find_entry(pAddr, BX_CPU_THIS_PTR fetchModeMask);

    if (entry == NULL)
    {
        // iCache miss. No validated instruction with matching fetch parameters
        // is in the iCache.
        INC_ICACHE_STAT(iCacheMisses);
        entry = serveICacheMiss((Bit32u)eipBiased, pAddr);
    }

#if BX_SUPPORT_CET
    if (WaitingForEndbranch(CPL)) {
        bxInstruction_c* i = entry->i;
        if (i->getIaOpcode() != (long64_mode() ? BX_IA_ENDBRANCH64 : BX_IA_ENDBRANCH32) && i->getIaOpcode() != BX_IA_INT3) {
            if (LegacyEndbranchTreatment(CPL)) {
//error                BX_ERROR(("Endbranch is expected for CPL=%d", CPL));
//注释，exception                exception(BX_CP_EXCEPTION, BX_CP_ENDBRANCH);
            }
        }
    }
#endif

    return entry;
}

void BX_CPU_C::prefetch(void)
{
    bx_address laddr;
    unsigned pageOffset;

    INC_ICACHE_STAT(iCachePrefetch);

#if BX_SUPPORT_X86_64
    if (long64_mode()) {
        if (!IsCanonicalAccess(RIP, BX_EXECUTE, USER_PL)) {
//            BX_ERROR(("prefetch: #GP(0): RIP crossed canonical boundary"));
//注释，exception            exception(BX_GP_EXCEPTION, 0);
        }

        // linear address is equal to RIP in 64-bit long mode
        pageOffset = PAGE_OFFSET(EIP);
        laddr = RIP;

        // Calculate RIP at the beginning of the page.
        BX_CPU_THIS_PTR eipPageBias = pageOffset - RIP;
        BX_CPU_THIS_PTR eipPageWindowSize = 4096;
    }
    else
#endif
    {

#if BX_CPU_LEVEL >= 5
        if (USER_PL && BX_CPU_THIS_PTR get_VIP() && BX_CPU_THIS_PTR get_VIF()) {
            if (BX_CPU_THIS_PTR cr4.get_PVI() | (v8086_mode() && BX_CPU_THIS_PTR cr4.get_VME())) {
//                BX_ERROR(("prefetch: inconsistent VME state"));
//注释                exception(BX_GP_EXCEPTION, 0);
            }
        }
#endif

//注释        BX_CLEAR_64BIT_HIGH(BX_64BIT_REG_RIP); /* avoid 32-bit EIP wrap */
        laddr = get_laddr32(BX_SEG_REG_CS, EIP);
        pageOffset = PAGE_OFFSET(laddr);

        // Calculate RIP at the beginning of the page.
        BX_CPU_THIS_PTR eipPageBias = (bx_address)pageOffset - EIP;

        Bit32u limit = BX_CPU_THIS_PTR sregs[BX_SEG_REG_CS].cache.u.segment.limit_scaled;
        if (EIP > limit) {
//            BX_ERROR(("prefetch: EIP [%08x] > CS.limit [%08x]", EIP, limit));
//注释，exception            exception(BX_GP_EXCEPTION, 0);
        }

        BX_CPU_THIS_PTR eipPageWindowSize = 4096;
        if (limit + BX_CPU_THIS_PTR eipPageBias < 4096) {
            BX_CPU_THIS_PTR eipPageWindowSize = (Bit32u)(limit + BX_CPU_THIS_PTR eipPageBias + 1);
        }
    }

#if BX_X86_DEBUGGER
    if (hwbreakpoint_check(laddr, BX_HWDebugInstruction, BX_HWDebugInstruction)) {
        signal_event(BX_EVENT_CODE_BREAKPOINT_ASSIST);
        if (!interrupts_inhibited(BX_INHIBIT_DEBUG)) {
            // The next instruction could already hit a code breakpoint but
            // async_event won't take effect immediatelly.
            // Check if the next executing instruction hits code breakpoint

            // check only if not fetching page cross instruction
            // this check is 32-bit wrap safe as well
            if (EIP == (Bit32u)BX_CPU_THIS_PTR prev_rip) {
                Bit32u dr6_bits = code_breakpoint_match(laddr);
                if (dr6_bits & BX_DEBUG_TRAP_HIT) {
//                    BX_ERROR(("#DB: x86 code breakpoint caught"));
                    BX_CPU_THIS_PTR debug_trap |= dr6_bits;
                    exception(BX_DB_EXCEPTION, 0);
                }
            }
        }
    }
    else {
        clear_event(BX_EVENT_CODE_BREAKPOINT_ASSIST);
    }
#endif

    BX_CPU_THIS_PTR clear_RF();

    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_ITLB_ENTRY_OF(laddr);
    Bit8u* fetchPtr = 0;

    if ((tlbEntry->lpf == lpf) && (tlbEntry->accessBits & (1 << unsigned(USER_PL))) != 0) {
        BX_CPU_THIS_PTR pAddrFetchPage = tlbEntry->ppf;
        fetchPtr = (Bit8u*)tlbEntry->hostPageAddr;
    }
    else {
        bx_phy_address pAddr = translate_linear(tlbEntry, laddr, USER_PL, BX_EXECUTE);
        BX_CPU_THIS_PTR pAddrFetchPage = PPFOf(pAddr);
    }

    if (fetchPtr) {
        BX_CPU_THIS_PTR eipFetchPtr = fetchPtr;
    }
    else {
        BX_CPU_THIS_PTR eipFetchPtr = (const Bit8u*)getHostMemAddr(BX_CPU_THIS_PTR pAddrFetchPage, BX_EXECUTE);

        // Sanity checks
        if (!BX_CPU_THIS_PTR eipFetchPtr) {
            bx_phy_address pAddr = BX_CPU_THIS_PTR pAddrFetchPage + pageOffset;
            if (pAddr >= BX_MEM(0)->get_memory_len()) {
//                BX_PANIC(("prefetch: running in bogus memory, pAddr=0x" FMT_PHY_ADDRX, pAddr));
            }
            else {
//                BX_PANIC(("prefetch: getHostMemAddr vetoed direct read, pAddr=0x" FMT_PHY_ADDRX, pAddr));
            }
        }
    }
}
