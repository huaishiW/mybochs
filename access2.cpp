/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//   Copyright (c) 2008-2019 Stanislav Shwartsman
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

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_byte(unsigned s, bx_address laddr, Bit8u data)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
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

//Í¬ÏÂ    if (access_write_linear(laddr, 1, CPL, BX_WRITE, 0x0, (void*)&data) < 0)
//×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_word(unsigned s, bx_address laddr, Bit16u data)
{
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 1);
#if BX_SUPPORT_ALIGNMENT_CHECK && BX_CPU_LEVEL >= 4
    bx_address lpf = AlignedAccessLPFOf(laddr, (1 & BX_CPU_THIS_PTR alignment_check_mask));
#else
    bx_address lpf = LPFOf(laddr);
#endif
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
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

//Í¬ÏÂ    if (access_write_linear(laddr, 2, CPL, BX_WRITE, 0x1, (void*)&data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_dword(unsigned s, bx_address laddr, Bit32u data)
{
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 3);
#if BX_SUPPORT_ALIGNMENT_CHECK && BX_CPU_LEVEL >= 4
    bx_address lpf = AlignedAccessLPFOf(laddr, (3 & BX_CPU_THIS_PTR alignment_check_mask));
#else
    bx_address lpf = LPFOf(laddr);
#endif
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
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

//Í¬ÏÂ    if (access_write_linear(laddr, 4, CPL, BX_WRITE, 0x3, (void*)&data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_qword(unsigned s, bx_address laddr, Bit64u data)
{
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 7);
#if BX_SUPPORT_ALIGNMENT_CHECK && BX_CPU_LEVEL >= 4
    bx_address lpf = AlignedAccessLPFOf(laddr, (7 & BX_CPU_THIS_PTR alignment_check_mask));
#else
    bx_address lpf = LPFOf(laddr);
#endif
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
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

//Í¬ÏÂ    if (access_write_linear(laddr, 8, CPL, BX_WRITE, 0x7, (void*)&data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

#if BX_CPU_LEVEL >= 6

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_xmmword(unsigned s, bx_address laddr, const BxPackedXmmRegister* data)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 15);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 16, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)data);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 16);
            WriteHostQWordToLittleEndian(hostAddr, data->xmm64u(0));
            WriteHostQWordToLittleEndian(hostAddr + 1, data->xmm64u(1));
            return;
        }
    }

//Í¬ÏÂ    if (access_write_linear(laddr, 16, CPL, BX_WRITE, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_xmmword_aligned(unsigned s, bx_address laddr, const BxPackedXmmRegister* data)
{
    bx_address lpf = AlignedAccessLPFOf(laddr, 15);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 16, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)data);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 16);
            WriteHostQWordToLittleEndian(hostAddr, data->xmm64u(0));
            WriteHostQWordToLittleEndian(hostAddr + 1, data->xmm64u(1));
            return;
        }
    }

    if (laddr & 15) {
//error        BX_ERROR(("write_linear_xmmword_aligned(): #GP misaligned access"));
        //×¢ÊÍ£¬exception    exception(BX_GP_EXCEPTION, 0);
    }

//Í¬ÏÂ    if (access_write_linear(laddr, 16, CPL, BX_WRITE, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_ymmword(unsigned s, bx_address laddr, const BxPackedYmmRegister* data)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 31);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 32, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)data);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 32);
            for (unsigned n = 0; n < 4; n++) {
                WriteHostQWordToLittleEndian(hostAddr + n, data->ymm64u(n));
            }
            return;
        }
    }

//Í¬ÏÂ    if (access_write_linear(laddr, 32, CPL, BX_WRITE, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_ymmword_aligned(unsigned s, bx_address laddr, const BxPackedYmmRegister* data)
{
    bx_address lpf = AlignedAccessLPFOf(laddr, 31);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 32, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)data);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 32);
            for (unsigned n = 0; n < 4; n++) {
                WriteHostQWordToLittleEndian(hostAddr + n, data->ymm64u(n));
            }
            return;
        }
    }

    if (laddr & 31) {
//error        BX_ERROR(("write_linear_ymmword_aligned(): #GP misaligned access"));
        //×¢ÊÍ£¬exception    exception(BX_GP_EXCEPTION, 0);
    }

//Í¬ÏÂ    if (access_write_linear(laddr, 32, CPL, BX_WRITE, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_zmmword(unsigned s, bx_address laddr, const BxPackedZmmRegister* data)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 63);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 64, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)data);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 64);
            for (unsigned n = 0; n < 8; n++) {
                WriteHostQWordToLittleEndian(hostAddr + n, data->zmm64u(n));
            }
            return;
        }
    }

//Í¬ÏÂ    if (access_write_linear(laddr, 64, CPL, BX_WRITE, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::write_linear_zmmword_aligned(unsigned s, bx_address laddr, const BxPackedZmmRegister* data)
{
    bx_address lpf = AlignedAccessLPFOf(laddr, 63);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us write access from this CPL
        if (isWriteOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            bx_phy_address pAddr = tlbEntry->ppf | pageOffset;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, pAddr, 64, tlbEntry->get_memtype(), BX_WRITE, (Bit8u*)data);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            pageWriteStampTable.decWriteStamp(pAddr, 64);
            for (unsigned n = 0; n < 8; n++) {
                WriteHostQWordToLittleEndian(hostAddr + n, data->zmm64u(n));
            }
            return;
        }
    }

    if (laddr & 63) {
//error        BX_ERROR(("write_linear_zmmword_aligned(): #GP misaligned access"));
        //×¢ÊÍ£¬exception    exception(BX_GP_EXCEPTION, 0);
    }

//Í¬ÏÂ    if (access_write_linear(laddr, 64, CPL, BX_WRITE, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

#endif

void BX_CPP_AttrRegparmN(2)
BX_CPU_C::tickle_read_linear(unsigned s, bx_address laddr)
{
    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            BX_CPU_THIS_PTR address_xlation.paddress1 = tlbEntry->ppf | PAGE_OFFSET(laddr);
            BX_CPU_THIS_PTR address_xlation.pages = 1;
#if BX_SUPPORT_MEMTYPE
            BX_CPU_THIS_PTR address_xlation.memtype1 = tlbEntry->get_memtype();
#endif
            return;
        }
    }

#if BX_SUPPORT_X86_64
    if (!IsCanonicalAccess(laddr, BX_READ, USER_PL)) {
//error        BX_ERROR(("tickle_read_linear(): canonical failure"));
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
    }
#endif

    // Access within single page
    BX_CPU_THIS_PTR address_xlation.paddress1 = translate_linear(tlbEntry, laddr, USER_PL, BX_READ);
    BX_CPU_THIS_PTR address_xlation.pages = 1;
#if BX_SUPPORT_MEMTYPE
    BX_CPU_THIS_PTR address_xlation.memtype1 = tlbEntry->get_memtype();
#endif

#if BX_X86_DEBUGGER
    hwbreakpoint_match(laddr, 1, BX_READ);
#endif
}

Bit8u BX_CPP_AttrRegparmN(2)
BX_CPU_C::read_linear_byte(unsigned s, bx_address laddr)
{
    Bit8u data;

    bx_address lpf = LPFOf(laddr);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit8u* hostAddr = (Bit8u*)(hostPageAddr | pageOffset);
            data = *hostAddr;
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 1, tlbEntry->get_memtype(), BX_READ, (Bit8u*)&data);
            return data;
        }
    }

    if (access_read_linear(laddr, 1, CPL, BX_READ, 0x0, (void*)&data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);

    return data;
}

Bit16u BX_CPP_AttrRegparmN(2)
BX_CPU_C::read_linear_word(unsigned s, bx_address laddr)
{
    Bit16u data;

    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 1);
#if BX_SUPPORT_ALIGNMENT_CHECK && BX_CPU_LEVEL >= 4
    bx_address lpf = AlignedAccessLPFOf(laddr, (1 & BX_CPU_THIS_PTR alignment_check_mask));
#else
    bx_address lpf = LPFOf(laddr);
#endif
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit16u* hostAddr = (Bit16u*)(hostPageAddr | pageOffset);
            data = ReadHostWordFromLittleEndian(hostAddr);
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 2, tlbEntry->get_memtype(), BX_READ, (Bit8u*)&data);
            return data;
        }
    }

    if (access_read_linear(laddr, 2, CPL, BX_READ, 0x1, (void*)&data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);

    return data;
}

Bit32u BX_CPP_AttrRegparmN(2)
BX_CPU_C::read_linear_dword(unsigned s, bx_address laddr)
{
    Bit32u data;

    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 3);
#if BX_SUPPORT_ALIGNMENT_CHECK && BX_CPU_LEVEL >= 4
    bx_address lpf = AlignedAccessLPFOf(laddr, (3 & BX_CPU_THIS_PTR alignment_check_mask));
#else
    bx_address lpf = LPFOf(laddr);
#endif
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit32u* hostAddr = (Bit32u*)(hostPageAddr | pageOffset);
            data = ReadHostDWordFromLittleEndian(hostAddr);
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 4, tlbEntry->get_memtype(), BX_READ, (Bit8u*)&data);
            return data;
        }
    }

    if (access_read_linear(laddr, 4, CPL, BX_READ, 0x3, (void*)&data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);

    return data;
}

Bit64u BX_CPP_AttrRegparmN(2)
BX_CPU_C::read_linear_qword(unsigned s, bx_address laddr)
{
    Bit64u data;

    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 7);
#if BX_SUPPORT_ALIGNMENT_CHECK && BX_CPU_LEVEL >= 4
    bx_address lpf = AlignedAccessLPFOf(laddr, (7 & BX_CPU_THIS_PTR alignment_check_mask));
#else
    bx_address lpf = LPFOf(laddr);
#endif
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            data = ReadHostQWordFromLittleEndian(hostAddr);
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 8, tlbEntry->get_memtype(), BX_READ, (Bit8u*)&data);
            return data;
        }
    }

    if (access_read_linear(laddr, 8, CPL, BX_READ, 0x7, (void*)&data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);

    return data;
}

#if BX_CPU_LEVEL >= 6

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::read_linear_xmmword(unsigned s, bx_address laddr, BxPackedXmmRegister* data)
{
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 15);
    bx_address lpf = LPFOf(laddr);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            data->xmm64u(0) = ReadHostQWordFromLittleEndian(hostAddr);
            data->xmm64u(1) = ReadHostQWordFromLittleEndian(hostAddr + 1);
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 16, tlbEntry->get_memtype(), BX_READ, (Bit8u*)data);
            return;
        }
    }

//Í¬ÏÂ    if (access_read_linear(laddr, 16, CPL, BX_READ, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::read_linear_xmmword_aligned(unsigned s, bx_address laddr, BxPackedXmmRegister* data)
{
    bx_address lpf = AlignedAccessLPFOf(laddr, 15);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            data->xmm64u(0) = ReadHostQWordFromLittleEndian(hostAddr);
            data->xmm64u(1) = ReadHostQWordFromLittleEndian(hostAddr + 1);
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 16, tlbEntry->get_memtype(), BX_READ, (Bit8u*)data);
            return;
        }
    }

    if (laddr & 15) {
//error        BX_ERROR(("read_linear_xmmword_aligned(): #GP misaligned access"));
        //×¢ÊÍ£¬exception    exception(BX_GP_EXCEPTION, 0);
    }

//Í¬ÏÂ    if (access_read_linear(laddr, 16, CPL, BX_READ, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::read_linear_ymmword(unsigned s, bx_address laddr, BxPackedYmmRegister* data)
{
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 31);
    bx_address lpf = LPFOf(laddr);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            for (unsigned n = 0; n < 4; n++) {
                data->ymm64u(n) = ReadHostQWordFromLittleEndian(hostAddr + n);
            }
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 32, tlbEntry->get_memtype(), BX_READ, (Bit8u*)data);
            return;
        }
    }

//Í¬ÏÂ    if (access_read_linear(laddr, 32, CPL, BX_READ, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::read_linear_ymmword_aligned(unsigned s, bx_address laddr, BxPackedYmmRegister* data)
{
    bx_address lpf = AlignedAccessLPFOf(laddr, 31);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            for (unsigned n = 0; n < 4; n++) {
                data->ymm64u(n) = ReadHostQWordFromLittleEndian(hostAddr + n);
            }
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 32, tlbEntry->get_memtype(), BX_READ, (Bit8u*)data);
            return;
        }
    }

    if (laddr & 31) {
//error        BX_ERROR(("read_linear_ymmword_aligned(): #GP misaligned access"));
        //×¢ÊÍ£¬exception    exception(BX_GP_EXCEPTION, 0);
    }

//Í¬ÏÂ    if (access_read_linear(laddr, 32, CPL, BX_READ, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::read_linear_zmmword(unsigned s, bx_address laddr, BxPackedZmmRegister* data)
{
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 63);
    bx_address lpf = LPFOf(laddr);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            for (unsigned n = 0; n < 8; n++) {
                data->zmm64u(n) = ReadHostQWordFromLittleEndian(hostAddr + n);
            }
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 64, tlbEntry->get_memtype(), BX_READ, (Bit8u*)data);
            return;
        }
    }

//Í¬ÏÂ    if (access_read_linear(laddr, 64, CPL, BX_READ, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

void BX_CPP_AttrRegparmN(3)
BX_CPU_C::read_linear_zmmword_aligned(unsigned s, bx_address laddr, BxPackedZmmRegister* data)
{
    bx_address lpf = AlignedAccessLPFOf(laddr, 63);
    bx_TLB_entry* tlbEntry = BX_DTLB_ENTRY_OF(laddr, 0);
    if (tlbEntry->lpf == lpf) {
        // See if the TLB entry privilege level allows us read access from this CPL
        if (isReadOK(tlbEntry, USER_PL)) {
            bx_hostpageaddr_t hostPageAddr = tlbEntry->hostPageAddr;
            Bit32u pageOffset = PAGE_OFFSET(laddr);
            Bit64u* hostAddr = (Bit64u*)(hostPageAddr | pageOffset);
            for (unsigned n = 0; n < 8; n++) {
                data->zmm64u(n) = ReadHostQWordFromLittleEndian(hostAddr + n);
            }
            BX_NOTIFY_LIN_MEMORY_ACCESS(laddr, (tlbEntry->ppf | pageOffset), 64, tlbEntry->get_memtype(), BX_READ, (Bit8u*)data);
            return;
        }
    }

    if (laddr & 63) {
//error        BX_ERROR(("read_linear_zmmword_aligned(): #GP misaligned access"));
        //×¢ÊÍ£¬exception    exception(BX_GP_EXCEPTION, 0);
    }

//Í¬ÏÂ    if (access_read_linear(laddr, 64, CPL, BX_READ, 0x0, (void*)data) < 0)
        //×¢ÊÍ£¬exception    exception(int_number(s), 0);
}

#endif
