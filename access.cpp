/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2005-2024  The Bochs Project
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

#if BX_SUPPORT_X86_64
bool BX_CPP_AttrRegparmN(3) BX_CPU_C::IsCanonicalAccess(bx_address laddr, unsigned rw, bool user)
{
    if (!IsCanonical(laddr)) {
        return false;
    }

    if (long64_mode() && BX_CPU_THIS_PTR cr4.get_LASS()) {
        // laddr[63] == 0 user, laddr[63] == 1 supervisor
        bool access_user_space = (laddr >> 63) == 0;
        if (user) {
            // When LASS is enabled, linear user accesses to supervisor space are blocked
            if (!access_user_space) {
//error                BX_ERROR(("User access LASS canonical violation for address 0x" FMT_LL "x rw=%d", laddr, rw));
                return false;
            }
            return true;
        }

        // A supervisor-mode instruction fetch causes a LASS violation if it would accesses a linear address[63] == 0
        // A supervisor-mode data access causes a LASS violation only if supervisor-mode access protection is enabled 
        // (CR4.SMAP = 1) and RFLAGS.AC = 0 or the access implicitly accesses a system data structure.
        if (rw == BX_EXECUTE || (BX_CPU_THIS_PTR cr4.get_SMAP() && !BX_CPU_THIS_PTR get_AC())) {
            if (access_user_space) {
//error                BX_ERROR(("Supervisor access LASS canonical violation for address 0x" FMT_LL "x rw=%d", laddr, rw));
                return false;
            }
        }
    }

    return true;
}
#endif

int BX_CPU_C::access_read_linear(bx_address laddr, unsigned len, unsigned curr_pl, unsigned xlate_rw, Bit32u ac_mask, void* data)
{
#if BX_SUPPORT_CET
    BX_ASSERT(xlate_rw == BX_READ || xlate_rw == BX_RW || xlate_rw == BX_SHADOW_STACK_READ || xlate_rw == BX_SHADOW_STACK_RW);
#else
//iogio.h    BX_ASSERT(xlate_rw == BX_READ || xlate_rw == BX_RW);
#endif

    bool user = (curr_pl == 3);

#if BX_SUPPORT_X86_64
    if (!IsCanonicalAccess(laddr, xlate_rw, user)) {
//error        BX_ERROR(("access_read_linear(): canonical failure"));
        return -1;
    }
#endif

    Bit32u pageOffset = PAGE_OFFSET(laddr);

#if BX_CPU_LEVEL >= 4 && BX_SUPPORT_ALIGNMENT_CHECK
    if (BX_CPU_THIS_PTR alignment_check() && user) {
        if (pageOffset & ac_mask) {
//error             BX_ERROR(("access_read_linear(): #AC misaligned access"));
//×¢ÊÍ£¬exception            exception(BX_AC_EXCEPTION, 0);
        }
    }
#endif

    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);

    /* check for reference across multiple pages */
    if ((pageOffset + len) <= 4096) {
        // Access within single page.
        BX_CPU_THIS_PTR address_xlation.paddress1 = translate_linear(tlbEntry, laddr, user, xlate_rw);
        BX_CPU_THIS_PTR address_xlation.pages = 1;
#if BX_SUPPORT_MEMTYPE
        BX_CPU_THIS_PTR address_xlation.memtype1 = tlbEntry->get_memtype();
#endif
        access_read_physical(BX_CPU_THIS_PTR address_xlation.paddress1, len, data);
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, BX_CPU_THIS_PTR address_xlation.paddress1, len, tlbEntry->get_memtype(), xlate_rw, (Bit8u*)data);

#if BX_X86_DEBUGGER
        hwbreakpoint_match(laddr, len, xlate_rw);
#endif
    }
    else {
        // access across 2 pages
        BX_CPU_THIS_PTR address_xlation.len1 = 4096 - pageOffset;
        BX_CPU_THIS_PTR address_xlation.len2 = len - BX_CPU_THIS_PTR address_xlation.len1;
        BX_CPU_THIS_PTR address_xlation.pages = 2;
        bx_address laddr2 = laddr + BX_CPU_THIS_PTR address_xlation.len1;
#if BX_SUPPORT_X86_64
        if (!long64_mode()) laddr2 &= 0xffffffff; /* handle linear address wrap in legacy mode */
        else {
            if (!IsCanonicalAccess(laddr2, xlate_rw, user)) {
//error                BX_ERROR(("access_read_linear(): canonical failure for second half of page split access"));
                return -1;
            }
        }
#endif

        bx_TLB_entry* tlbEntry2 = BX_DTLB_ENTRY_OF(laddr2, 0);

        BX_CPU_THIS_PTR address_xlation.paddress1 = translate_linear(tlbEntry, laddr, user, xlate_rw);
        BX_CPU_THIS_PTR address_xlation.paddress2 = translate_linear(tlbEntry2, laddr2, user, xlate_rw);
#if BX_SUPPORT_MEMTYPE
        BX_CPU_THIS_PTR address_xlation.memtype1 = tlbEntry->get_memtype();
        BX_CPU_THIS_PTR address_xlation.memtype2 = tlbEntry2->get_memtype();
#endif

#ifdef BX_LITTLE_ENDIAN
        access_read_physical(BX_CPU_THIS_PTR address_xlation.paddress1,
            BX_CPU_THIS_PTR address_xlation.len1, data);
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, BX_CPU_THIS_PTR address_xlation.paddress1,
            BX_CPU_THIS_PTR address_xlation.len1, tlbEntry->get_memtype(),
            xlate_rw, (Bit8u*)data);
        access_read_physical(BX_CPU_THIS_PTR address_xlation.paddress2,
            BX_CPU_THIS_PTR address_xlation.len2,
            ((Bit8u*)data) + BX_CPU_THIS_PTR address_xlation.len1);
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr2, BX_CPU_THIS_PTR address_xlation.paddress2,
            BX_CPU_THIS_PTR address_xlation.len2, tlbEntry2->get_memtype(),
            xlate_rw, ((Bit8u*)data) + BX_CPU_THIS_PTR address_xlation.len1);
#else // BX_BIG_ENDIAN
        access_read_physical(BX_CPU_THIS_PTR address_xlation.paddress1,
            BX_CPU_THIS_PTR address_xlation.len1,
            ((Bit8u*)data) + (len - BX_CPU_THIS_PTR address_xlation.len1));
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, BX_CPU_THIS_PTR address_xlation.paddress1,
            BX_CPU_THIS_PTR address_xlation.len1, tlbEntry->get_memtype(),
            xlate_rw, ((Bit8u*)data) + (len - BX_CPU_THIS_PTR address_xlation.len1));
        access_read_physical(BX_CPU_THIS_PTR address_xlation.paddress2,
            BX_CPU_THIS_PTR address_xlation.len2, data);
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr2, BX_CPU_THIS_PTR address_xlation.paddress2,
            BX_CPU_THIS_PTR address_xlation.len2, tlbEntry2->get_memtype(),
            xlate_rw, (Bit8u*)data);
#endif

#if BX_X86_DEBUGGER
        hwbreakpoint_match(laddr, BX_CPU_THIS_PTR address_xlation.len1, xlate_rw);
        hwbreakpoint_match(laddr2, BX_CPU_THIS_PTR address_xlation.len2, xlate_rw);
#endif
    }

    return 0;
}

int BX_CPU_C::access_write_linear(bx_address laddr, unsigned len, unsigned curr_pl, unsigned xlate_rw, Bit32u ac_mask, void* data)
{
#if BX_SUPPORT_CET
    BX_ASSERT(xlate_rw == BX_WRITE || xlate_rw == BX_SHADOW_STACK_WRITE);
#else
//logio.h    BX_ASSERT(xlate_rw == BX_WRITE);
#endif

    bool user = (curr_pl == 3);

#if BX_SUPPORT_X86_64
    if (!IsCanonicalAccess(laddr, xlate_rw, user)) {
//error        BX_ERROR(("access_write_linear(): canonical failure"));
        return -1;
    }
#endif

    Bit32u pageOffset = PAGE_OFFSET(laddr);

#if BX_CPU_LEVEL >= 4 && BX_SUPPORT_ALIGNMENT_CHECK
    if (BX_CPU_THIS_PTR alignment_check() && user) {
        if (pageOffset & ac_mask) {
//error            BX_ERROR(("access_write_linear(): #AC misaligned access"));
//×¢ÊÍ£¬exception            exception(BX_AC_EXCEPTION, 0);
        }
    }
#endif

    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);

    /* check for reference across multiple pages */
    if ((pageOffset + len) <= 4096) {
        // Access within single page.
        BX_CPU_THIS_PTR address_xlation.paddress1 = translate_linear(tlbEntry, laddr, user, xlate_rw);
        BX_CPU_THIS_PTR address_xlation.pages = 1;
#if BX_SUPPORT_MEMTYPE
        BX_CPU_THIS_PTR address_xlation.memtype1 = tlbEntry->get_memtype();
#endif

        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, BX_CPU_THIS_PTR address_xlation.paddress1,
            len, tlbEntry->get_memtype(), xlate_rw, (Bit8u*)data);

        access_write_physical(BX_CPU_THIS_PTR address_xlation.paddress1, len, data);

#if BX_X86_DEBUGGER
        hwbreakpoint_match(laddr, len, xlate_rw);
#endif
    }
    else {
        // access across 2 pages
        BX_CPU_THIS_PTR address_xlation.len1 = 4096 - pageOffset;
        BX_CPU_THIS_PTR address_xlation.len2 = len - BX_CPU_THIS_PTR address_xlation.len1;
        BX_CPU_THIS_PTR address_xlation.pages = 2;
        bx_address laddr2 = laddr + BX_CPU_THIS_PTR address_xlation.len1;
#if BX_SUPPORT_X86_64
        if (!long64_mode()) laddr2 &= 0xffffffff; /* handle linear address wrap in legacy mode */
        else {
            if (!IsCanonicalAccess(laddr2, xlate_rw, user)) {
//error                BX_ERROR(("access_write_linear(): canonical failure for second half of page split access"));
                return -1;
            }
        }
#endif

        bx_TLB_entry* tlbEntry2 = BX_DTLB_ENTRY_OF(laddr2, 0);

        BX_CPU_THIS_PTR address_xlation.paddress1 = translate_linear(tlbEntry, laddr, user, xlate_rw);
        BX_CPU_THIS_PTR address_xlation.paddress2 = translate_linear(tlbEntry2, laddr2, user, xlate_rw);
#if BX_SUPPORT_MEMTYPE
        BX_CPU_THIS_PTR address_xlation.memtype1 = tlbEntry->get_memtype();
        BX_CPU_THIS_PTR address_xlation.memtype2 = tlbEntry2->get_memtype();
#endif

#ifdef BX_LITTLE_ENDIAN
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, BX_CPU_THIS_PTR address_xlation.paddress1,
            BX_CPU_THIS_PTR address_xlation.len1, tlbEntry->get_memtype(),
            xlate_rw, (Bit8u*)data);
        access_write_physical(BX_CPU_THIS_PTR address_xlation.paddress1,
            BX_CPU_THIS_PTR address_xlation.len1, data);
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr2, BX_CPU_THIS_PTR address_xlation.paddress2,
            BX_CPU_THIS_PTR address_xlation.len2, tlbEntry2->get_memtype(),
            xlate_rw, ((Bit8u*)data) + BX_CPU_THIS_PTR address_xlation.len1);
        access_write_physical(BX_CPU_THIS_PTR address_xlation.paddress2,
            BX_CPU_THIS_PTR address_xlation.len2,
            ((Bit8u*)data) + BX_CPU_THIS_PTR address_xlation.len1);
#else // BX_BIG_ENDIAN
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, BX_CPU_THIS_PTR address_xlation.paddress1,
            BX_CPU_THIS_PTR address_xlation.len1, tlbEntry->get_memtype(),
            xlate_rw, ((Bit8u*)data) + (len - BX_CPU_THIS_PTR address_xlation.len1));
        access_write_physical(BX_CPU_THIS_PTR address_xlation.paddress1,
            BX_CPU_THIS_PTR address_xlation.len1,
            ((Bit8u*)data) + (len - BX_CPU_THIS_PTR address_xlation.len1));
        BX_NOTIFY_LIN_MEMORY_ACCESS(laddr2, BX_CPU_THIS_PTR address_xlation.paddress2,
            BX_CPU_THIS_PTR address_xlation.len2, tlbEntry2->get_memtype(),
            xlate_rw, (Bit8u*)data);
        access_write_physical(BX_CPU_THIS_PTR address_xlation.paddress2,
            BX_CPU_THIS_PTR address_xlation.len2, data);
#endif

#if BX_X86_DEBUGGER
        hwbreakpoint_match(laddr, BX_CPU_THIS_PTR address_xlation.len1, xlate_rw);
        hwbreakpoint_match(laddr2, BX_CPU_THIS_PTR address_xlation.len2, xlate_rw);
#endif
    }

    return 0;
}

Bit8u BX_CPP_AttrRegparmN(1)
BX_CPU_C::system_read_byte(bx_address laddr)
{
    Bit8u data;

    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from CPL=0
        if (isReadOK(tlbEntry, 0)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit8u* hostAddr = (Bit8u*)(hostPageAddr | pageOffset);
            data = *hostAddr;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 1, tlbEntry->get_memtype(), BX_READ, (Bit8u*)&data);
            return data;
        }
    }

    if (access_read_linear(laddr, 1, 0, BX_READ, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception        exception(BX_GP_EXCEPTION, 0);

    return data;
}

Bit16u BX_CPP_AttrRegparmN(1)
BX_CPU_C::system_read_word(bx_address laddr)
{
    Bit16u data;

    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 1);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from CPL=0
        if (isReadOK(tlbEntry, 0)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit16u* hostAddr = (Bit16u*)(hostPageAddr | pageOffset);
            data = ReadHostWordFromLittleEndian(hostAddr);
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 2, tlbEntry->get_memtype(), BX_READ, (Bit8u*)&data);
            return data;
        }
    }

    if (access_read_linear(laddr, 2, 0, BX_READ, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception        exception(BX_GP_EXCEPTION, 0);

    return data;
}

Bit32u BX_CPP_AttrRegparmN(1)
BX_CPU_C::system_read_dword(bx_address laddr)
{
    Bit32u data;

    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 3);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from CPL=0
        if (isReadOK(tlbEntry, 0)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit32u* hostAddr = (Bit32u*)(hostPageAddr | pageOffset);
            data = ReadHostDWordFromLittleEndian(hostAddr);
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 4, tlbEntry->get_memtype(), BX_READ, (Bit8u*)&data);
            return data;
        }
    }

    if (access_read_linear(laddr, 4, 0, BX_READ, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception        exception(BX_GP_EXCEPTION, 0);

    return data;
}

Bit64u BX_CPP_AttrRegparmN(1)
BX_CPU_C::system_read_qword(bx_address laddr)
{
    Bit64u data;

    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 7);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from CPL=0
        if (isReadOK(tlbEntry, 0)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            data = ReadHostQWordFromLittleEndian(hostAddr);
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 8, tlbEntry->get_memtype(), BX_READ, (Bit8u*)&data);
            return data;
        }
    }

    if (access_read_linear(laddr, 8, 0, BX_READ, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception        exception(BX_GP_EXCEPTION, 0);

    return data;
}

void BX_CPP_AttrRegparmN(2)
BX_CPU_C::system_write_byte(bx_address laddr, Bit8u data)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from CPL=0
        if (isWriteOK(tlbEntry, 0)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 1, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)&data);
            Bit8u* hostAddr = (Bit8u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 1);
            *hostAddr = data;
            return;
        }
    }

//×¢ÊÍ£¬Í¬ÏÂ    if (access_write_linear(laddr, 1, 0, BX_WRITE, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception        exception(BX_GP_EXCEPTION, 0);
}

void BX_CPP_AttrRegparmN(2)
BX_CPU_C::system_write_word(bx_address laddr, Bit16u data)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 1);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from CPL=0
        if (isWriteOK(tlbEntry, 0)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 2, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)&data);
            Bit16u* hostAddr = (Bit16u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 2);
            WriteHostWordToLittleEndian(hostAddr, data);
            return;
        }
    }

//×¢ÊÍ£¬Í¬ÏÂ    if (access_write_linear(laddr, 2, 0, BX_WRITE, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception        exception(BX_GP_EXCEPTION, 0);
}

void BX_CPP_AttrRegparmN(2)
BX_CPU_C::system_write_dword(bx_address laddr, Bit32u data)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 3);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from CPL=0
        if (isWriteOK(tlbEntry, 0)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 4, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)&data);
            Bit32u* hostAddr = (Bit32u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 4);
            WriteHostDWordToLittleEndian(hostAddr, data);
            return;
        }
    }

//×¢ÊÍ£¬Í¬ÏÂ    if (access_write_linear(laddr, 4, 0, BX_WRITE, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception        exception(BX_GP_EXCEPTION, 0);
}

void BX_CPP_AttrRegparmN(2)
BX_CPU_C::system_write_qword(bx_address laddr, Bit64u data)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 7);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from CPL=0
        if (isWriteOK(tlbEntry, 0)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 8, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)&data);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 8);
            WriteHostQWordToLittleEndian(hostAddr, data);
            return;
        }
    }

//×¢ÊÍ£¬Í¬ÏÂ    if (access_write_linear(laddr, 8, 0, BX_WRITE, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception        exception(BX_GP_EXCEPTION, 0);
}