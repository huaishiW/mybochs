/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//   Copyright (c) 2007-2015 Stanislav Shwartsman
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
#define LOG_THIS BX_CPU_THIS_PTR

#include "siminterface.h"
#include "param_names.h"
#include "cpustats.h"
#include "ia_opcodes.h"

bxPageWriteStampTable pageWriteStampTable;

extern int fetchDecode32(const Bit8u* fetchPtr, bool is_32, bxInstruction_c* i, unsigned remainingInPage);

void handleSMC(bx_phy_address pAddr, Bit32u mask)
{
    INC_SMC_STAT(smc);

    for (unsigned i = 0; i < BX_SMP_PROCESSORS; i++) {
        BX_CPU(i)->async_event |= BX_ASYNC_EVENT_STOP_TRACE;
        BX_CPU(i)->iCache.handleSMC(pAddr, mask);
    }
}

void flushSMC(bxICacheEntry_c* e)
{
    if (e->pAddr != BX_ICACHE_INVALID_PHY_ADDRESS) {
        e->pAddr = BX_ICACHE_INVALID_PHY_ADDRESS;
#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS
        if (!bx_dbg.debugger_active) {
            extern void genDummyICacheEntry(bxInstruction_c * i);
            //    for (unsigned instr=0;instr < e->tlen; instr++)
            //      genDummyICacheEntry(e->i + instr);
            genDummyICacheEntry(e->i);
        }
#endif
    }
}


bxICacheEntry_c* BX_CPU_C::serveICacheMiss(Bit32u eipBiased, bx_phy_address pAddr)
{
    bxICacheEntry_c* entry = BX_CPU_THIS_PTR iCache.get_entry(pAddr, BX_CPU_THIS_PTR fetchModeMask);

    BX_CPU_THIS_PTR iCache.alloc_trace(entry);

    // Cache miss. We weren't so lucky, but let's be optimistic - try to build
    // trace from incoming instruction bytes stream !
    entry->pAddr = pAddr;
    entry->traceMask = 0;

    unsigned remainingInPage = BX_CPU_THIS_PTR eipPageWindowSize - eipBiased;
    const Bit8u* fetchPtr = BX_CPU_THIS_PTR eipFetchPtr + eipBiased;
    int ret;

    bxInstruction_c* i = entry->i;

    Bit32u pageOffset = PAGE_OFFSET((Bit32u)pAddr);
    Bit32u traceMask = 0;

#if BX_SUPPORT_SMP == 0
    if (PPFOf(pAddr) == BX_CPU_THIS_PTR pAddrStackPage)
        invalidate_stack_cache();
#endif

    // Don't allow traces longer than cpu_loop can execute
    static unsigned quantum =
#if BX_SUPPORT_SMP
    (BX_SMP_PROCESSORS > 1) ? SIM->get_param_num(BXPN_SMP_QUANTUM)->get() :
#endif
        BX_MAX_TRACE_LENGTH;
   // if (bx_dbg.debugger_active)
      //  quantum = 1;
#if 1 // 注释，先不用
    for (unsigned n = 0; n < quantum; n++)
    {
#if BX_SUPPORT_X86_64
        if (BX_CPU_THIS_PTR cpu_mode == BX_MODE_LONG_64)
            ;
     //注释       ret = fetchDecode64(fetchPtr, i, remainingInPage);
        else
#endif
            ret = fetchDecode32(fetchPtr, BX_CPU_THIS_PTR sregs[BX_SEG_REG_CS].cache.u.segment.d_b, i, remainingInPage);

        if (ret < 0) {
            // Fetching instruction on segment/page boundary
            if (n > 0) {
                // The trace is already valid, it has several instructions inside,
                // in this case just drop the boundary instruction and stop
                // tracing.
                break;
            }
            // First instruction is boundary fetch, leave the trace cache entry
            // invalid for now because boundaryFetch() can fault
            entry->pAddr = ~entry->pAddr;
            entry->tlen = 1;
            boundaryFetch(fetchPtr, remainingInPage, i);

            // Add the instruction to trace cache
            entry->pAddr = ~entry->pAddr;
            entry->traceMask = 0x80000000; /* last line in page */
//注释            pageWriteStampTable.markICacheMask(entry->pAddr, entry->traceMask);
//注释            pageWriteStampTable.markICacheMask(BX_CPU_THIS_PTR pAddrFetchPage, 0x1);

#if 0 //注释，因为其中的bx_dbg
            if (!bx_dbg.debugger_active) {
#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS
                entry->tlen++; /* Add the inserted end of trace opcode */
                genDummyICacheEntry(++i);
#endif
            }
#endif

            BX_CPU_THIS_PTR iCache.commit_page_split_trace(BX_CPU_THIS_PTR pAddrFetchPage, entry);
            return entry;
        }

        ret = assignHandler(i, BX_CPU_THIS_PTR fetchModeMask);

        // add instruction to the trace
        unsigned iLen = i->ilen();
        entry->tlen++;

#ifdef BX_INSTR_STORE_OPCODE_BYTES
        i->set_opcode_bytes(fetchPtr);
#endif
        BX_INSTR_OPCODE(BX_CPU_ID, i, fetchPtr, iLen,
            BX_CPU_THIS_PTR sregs[BX_SEG_REG_CS].cache.u.segment.d_b, long64_mode());

        i++;

        traceMask |= 1 << (pageOffset >> 7);
        traceMask |= 1 << ((pageOffset + iLen - 1) >> 7);

        // continue to the next instruction
        remainingInPage -= iLen;
        if (ret != 0 /* stop trace indication */ || remainingInPage == 0) break;
        pAddr += iLen;
        pageOffset += iLen;
        fetchPtr += iLen;
#if 0 //注释，因为其中的bx_dbg
        // try to find a trace starting from current pAddr and merge
        if (!bx_dbg.debugger_active) {
            if (remainingInPage >= 15) { // avoid merging with page split trace
                if (mergeTraces(entry, i, pAddr)) {
                    entry->traceMask |= traceMask;
                    pageWriteStampTable.markICacheMask(pAddr, entry->traceMask);
                    BX_CPU_THIS_PTR iCache.commit_trace(entry->tlen);
                    return entry;
                }
            }
        }
#endif
    }
#endif
    entry->traceMask |= traceMask;

 //注释   pageWriteStampTable.markICacheMask(pAddr, entry->traceMask);

   // if (!bx_dbg.debugger_active) {
//#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS
//        entry->tlen++; /* Add the inserted end of trace opcode */
//        genDummyICacheEntry(i);
//#endif
//   }

    BX_CPU_THIS_PTR iCache.commit_trace(entry->tlen);

    return entry;
}

void BX_CPU_C::boundaryFetch(const Bit8u* fetchPtr, unsigned remainingInPage, bxInstruction_c* i)
{
    unsigned j, k;
    Bit8u fetchBuffer[32];
    int ret;

    if (remainingInPage >= 15) {
//注释在logio.h中        BX_ERROR(("boundaryFetch #GP(0): too many instruction prefixes"));
//注释        exception(BX_GP_EXCEPTION, 0);
    }

    // Read all leftover bytes in current page up to boundary.
    for (j = 0; j < remainingInPage; j++) {
        fetchBuffer[j] = *fetchPtr++;
    }

    // The 2nd chunk of the instruction is on the next page.
    // Set RIP to the 0th byte of the 2nd page, and force a
    // prefetch so direct access of that physical page is possible, and
    // all the associated info is updated.
    RIP += remainingInPage;
    prefetch();

    unsigned fetchBufferLimit = 15;
    if (BX_CPU_THIS_PTR eipPageWindowSize < 15) {
//注释在logio.h中        BX_DEBUG(("boundaryFetch: small window size after prefetch=%d bytes, remainingInPage=%d bytes", BX_CPU_THIS_PTR eipPageWindowSize, remainingInPage));
        fetchBufferLimit = BX_CPU_THIS_PTR eipPageWindowSize;
    }

    // We can fetch straight from the 0th byte, which is eipFetchPtr;
    fetchPtr = BX_CPU_THIS_PTR eipFetchPtr;

    // read leftover bytes in next page
    for (k = 0; k < fetchBufferLimit; k++, j++) {
        fetchBuffer[j] = *fetchPtr++;
    }

#if BX_SUPPORT_X86_64
    if (BX_CPU_THIS_PTR cpu_mode == BX_MODE_LONG_64);
//注释，现在用不到        ret = fetchDecode64(fetchBuffer, i, remainingInPage + fetchBufferLimit);
    else
#endif
        ret = fetchDecode32(fetchBuffer, BX_CPU_THIS_PTR sregs[BX_SEG_REG_CS].cache.u.segment.d_b, i, remainingInPage + fetchBufferLimit);

    if (ret < 0) {
//注释在logio.h中        BX_INFO(("boundaryFetch #GP(0): failed to complete instruction decoding"));
//注释        exception(BX_GP_EXCEPTION, 0);
    }

    ret = assignHandler(i, BX_CPU_THIS_PTR fetchModeMask);

    // Restore EIP since we fudged it to start at the 2nd page boundary.
    RIP = BX_CPU_THIS_PTR prev_rip;

    // Since we cross an instruction boundary, note that we need a prefetch()
    // again on the next instruction.  Perhaps we can optimize this to
    // eliminate the extra prefetch() since we do it above, but have to
    // think about repeated instructions, etc.
    // invalidate_prefetch_q();

#ifdef BX_INSTR_STORE_OPCODE_BYTES
    i->set_opcode_bytes(fetchBuffer);
#endif

    BX_INSTR_OPCODE(BX_CPU_ID, i, fetchBuffer, i->ilen(),
        BX_CPU_THIS_PTR sregs[BX_SEG_REG_CS].cache.u.segment.d_b, long64_mode());
}

void flushICaches(void)
{
    for (unsigned i = 0; i < BX_SMP_PROCESSORS; i++) {
        BX_CPU(i)->iCache.flushICacheEntries();
        BX_CPU(i)->async_event |= BX_ASYNC_EVENT_STOP_TRACE;
    }

    pageWriteStampTable.resetWriteStamps();
}
