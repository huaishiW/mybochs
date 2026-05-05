/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2001-2024  The Bochs Project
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
#include "cpuid.h"
#define LOG_THIS BX_CPU_THIS_PTR

#if BX_SUPPORT_APIC
#include "apic.h"
#endif

#include "memory-bochs.h"
#include "pc_system.h"

// X86 Registers Which Affect Paging:
// ==================================
//
// CR0:
//   bit 31: PG, Paging (386+)
//   bit 16: WP, Write Protect (486+)
//     0: allow   supervisor level writes into user level RO pages
//     1: inhibit supervisor level writes into user level RO pages
//
// CR3:
//   bit 31..12: PDBR, Page Directory Base Register (386+)
//   bit      4: PCD, Page level Cache Disable (486+)
//     Controls caching of current page directory.  Affects only the processor's
//     internal caches (L1 and L2).
//     This flag ignored if paging disabled (PG=0) or cache disabled (CD=1).
//     Values:
//       0: Page Directory can be cached
//       1: Page Directory not cached
//   bit      3: PWT, Page level Writes Transparent (486+)
//     Controls write-through or write-back caching policy of current page
//     directory.  Affects only the processor's internal caches (L1 and L2).
//     This flag ignored if paging disabled (PG=0) or cache disabled (CD=1).
//     Values:
//       0: write-back caching enabled
//       1: write-through caching enabled
//
// CR4:
//   bit 4: PSE, Page Size Extension (Pentium+)
//     0: 4KByte pages (typical)
//     1: 4MByte or 2MByte pages
//   bit 5: PAE, Physical Address Extension (Pentium Pro+)
//     0: 32bit physical addresses
//     1: 36bit physical addresses
//   bit 7: PGE, Page Global Enable (Pentium Pro+)
//     The global page feature allows frequently used or shared pages
//     to be marked as global (PDE or PTE bit 8).  Global pages are
//     not flushed from TLB on a task switch or write to CR3.
//     Values:
//       0: disables global page feature
//       1: enables global page feature
//
//    page size extention and physical address size extention matrix (legacy mode)
//   ==============================================================================
//   CR0.PG  CR4.PAE  CR4.PSE  PDPE.PS  PDE.PS | page size   physical address size
//   ==============================================================================
//      0       X        X       R         X   |   --          paging disabled
//      1       0        0       R         X   |   4K              32bits
//      1       0        1       R         0   |   4K              32bits
//      1       0        1       R         1   |   4M              32bits
//      1       1        X       R         0   |   4K              36bits
//      1       1        X       R         1   |   2M              36bits

//     page size extention and physical address size extention matrix (long mode)
//   ==============================================================================
//   CR0.PG  CR4.PAE  CR4.PSE  PDPE.PS  PDE.PS | page size   physical address size
//   ==============================================================================
//      1       1        X       0         0   |   4K              52bits
//      1       1        X       0         1   |   2M              52bits
//      1       1        X       1         -   |   1G              52bits

// Page Directory/Table Entry Fields Defined:
// ==========================================
// NX: No Execute
//   This bit controls the ability to execute code from all physical
//   pages mapped by the table entry.
//     0: Code can be executed from the mapped physical pages
//     1: Code cannot be executed
//   The NX bit can only be set when the no-execute page-protection
//   feature is enabled by setting EFER.NXE=1, If EFER.NXE=0, the
//   NX bit is treated as reserved. In this case, #PF occurs if the
//   NX bit is not cleared to zero.
//
// G: Global flag
//   Indiciates a global page when set.  When a page is marked
//   global and the PGE flag in CR4 is set, the page table or
//   directory entry for the page is not invalidated in the TLB
//   when CR3 is loaded or a task switch occurs.  Only software
//   clears and sets this flag.  For page directory entries that
//   point to page tables, this flag is ignored and the global
//   characteristics of a page are set in the page table entries.
//
// PS: Page Size flag
//   Only used in page directory entries.  When PS=0, the page
//   size is 4KBytes and the page directory entry points to a
//   page table.  When PS=1, the page size is 4MBytes for
//   normal 32-bit addressing and 2MBytes if extended physical
//   addressing.
//
// PAT: Page-Attribute Table
//   This bit is only present in the lowest level of the page
//   translation hierarchy. The PAT bit is the high-order bit
//   of a 3-bit index into the PAT register. The other two
//   bits involved in forming the index are the PCD and PWT
//   bits.
//
// D: Dirty bit:
//   Processor sets the Dirty bit in the 2nd-level page table before a
//   write operation to an address mapped by that page table entry.
//   Dirty bit in directory entries is undefined.
//
// A: Accessed bit:
//   Processor sets the Accessed bits in both levels of page tables before
//   a read/write operation to a page.
//
// PCD: Page level Cache Disable
//   Controls caching of individual pages or page tables.
//   This allows a per-page based mechanism to disable caching, for
//   those pages which contained memory mapped IO, or otherwise
//   should not be cached.  Processor ignores this flag if paging
//   is not used (CR0.PG=0) or the cache disable bit is set (CR0.CD=1).
//   Values:
//     0: page or page table can be cached
//     1: page or page table is not cached (prevented)
//
// PWT: Page level Write Through
//   Controls the write-through or write-back caching policy of individual
//   pages or page tables.  Processor ignores this flag if paging
//   is not used (CR0.PG=0) or the cache disable bit is set (CR0.CD=1).
//   Values:
//     0: write-back caching
//     1: write-through caching
//
// U/S: User/Supervisor level
//   0: Supervisor level - for the OS, drivers, etc.
//   1: User level - application code and data
//
// R/W: Read/Write access
//   0: read-only access
//   1: read/write access
//
// P: Present
//   0: Not present
//   1: Present
// ==========================================

// Combined page directory/page table protection:
// ==============================================
// There is one column for the combined effect on a 386
// and one column for the combined effect on a 486+ CPU.
// The 386 CPU behavior is not supported by Bochs.
//
// +----------------+-----------------+----------------+----------------+
// |  Page Directory|     Page Table  |   Combined 386 |  Combined 486+ |
// |Privilege  Type | Privilege  Type | Privilege  Type| Privilege  Type|
// |----------------+-----------------+----------------+----------------|
// |User       R    | User       R    | User       R   | User       R   |
// |User       R    | User       RW   | User       R   | User       R   |
// |User       RW   | User       R    | User       R   | User       R   |
// |User       RW   | User       RW   | User       RW  | User       RW  |
// |User       R    | Supervisor R    | User       R   | Supervisor RW  |
// |User       R    | Supervisor RW   | User       R   | Supervisor RW  |
// |User       RW   | Supervisor R    | User       R   | Supervisor RW  |
// |User       RW   | Supervisor RW   | User       RW  | Supervisor RW  |
// |Supervisor R    | User       R    | User       R   | Supervisor RW  |
// |Supervisor R    | User       RW   | User       R   | Supervisor RW  |
// |Supervisor RW   | User       R    | User       R   | Supervisor RW  |
// |Supervisor RW   | User       RW   | User       RW  | Supervisor RW  |
// |Supervisor R    | Supervisor R    | Supervisor RW  | Supervisor RW  |
// |Supervisor R    | Supervisor RW   | Supervisor RW  | Supervisor RW  |
// |Supervisor RW   | Supervisor R    | Supervisor RW  | Supervisor RW  |
// |Supervisor RW   | Supervisor RW   | Supervisor RW  | Supervisor RW  |
// +----------------+-----------------+----------------+----------------+

// Page Fault Error Code Format:
// =============================
//
// bits 31..4: Reserved
// bit  3: RSVD (Pentium Pro+)
//   0: fault caused by reserved bits set to 1 in a page directory
//      when the PSE or PAE flags in CR4 are set to 1
//   1: fault was not caused by reserved bit violation
// bit  2: U/S (386+)
//   0: fault originated when in supervior mode
//   1: fault originated when in user mode
// bit  1: R/W (386+)
//   0: access causing the fault was a read
//   1: access causing the fault was a write
// bit  0: P (386+)
//   0: fault caused by a nonpresent page
//   1: fault caused by a page level protection violation

// Some paging related notes:
// ==========================
//
// - When the processor is running in supervisor level, all pages are both
//   readable and writable (write-protect ignored).  When running at user
//   level, only pages which belong to the user level are accessible;
//   read/write & read-only are readable, read/write are writable.
//
// - If the Present bit is 0 in either level of page table, an
//   access which uses these entries will generate a page fault.
//
// - (A)ccess bit is used to report read or write access to a page
//   or 2nd level page table.
//
// - (D)irty bit is used to report write access to a page.
//
// - Processor running at CPL=0,1,2 maps to U/S=0
//   Processor running at CPL=3     maps to U/S=1

// bit [11] of the TLB lpf used for TLB_NoHostPtr valid indication
#define TLB_LPFOf(laddr) AlignedAccessLPFOf(laddr, 0x7ff)

#if BX_CPU_LEVEL >= 4
#  define BX_PRIV_CHECK_SIZE 32
#else
#  define BX_PRIV_CHECK_SIZE 16
#endif

// The 'priv_check' array is used to decide if the current access
// has the proper paging permissions.  An index is formed, based
// on parameters such as the access type and level, the write protect
// flag and values cached in the TLB.  The format of the index into this
// array is:
//
//   |4 |3 |2 |1 |0 |
//   |wp|us|us|rw|rw|
//    |  |  |  |  |
//    |  |  |  |  +---> r/w of current access
//    |  |  +--+------> u/s,r/w combined of page dir & table (cached)
//    |  +------------> u/s of current access
//    +---------------> Current CR0.WP value
//
//                                                                  CR0.WP = 0     CR0.WP = 1
//    -----------------------------------------------------------------------------------------
//       0  0  0  0 | sys read from supervisor page             | Allowed       | Allowed
//       0  0  0  1 | sys write to read only supervisor page    | Allowed       | Not Allowed
//       0  0  1  0 | sys read from supervisor page             | Allowed       | Allowed
//       0  0  1  1 | sys write to supervisor page              | Allowed       | Allowed
//       0  1  0  0 | sys read from read only user page         | Allowed       | Allowed
//       0  1  0  1 | sys write to read only user page          | Allowed       | Not Allowed
//       0  1  1  0 | sys read from user page                   | Allowed       | Allowed
//       0  1  1  1 | sys write to user page                    | Allowed       | Allowed
//       1  0  0  0 | user read from read only supervisor page  | Not Allowed   | Not Allowed
//       1  0  0  1 | user write to read only supervisor page   | Not Allowed   | Not Allowed
//       1  0  1  0 | user read from supervisor page            | Not Allowed   | Not Allowed
//       1  0  1  1 | user write to supervisor page             | Not Allowed   | Not Allowed
//       1  1  0  0 | user read from read only user page        | Allowed       | Allowed
//       1  1  0  1 | user write to read only user page         | Not Allowed   | Not Allowed
//       1  1  1  0 | user read from user page                  | Allowed       | Allowed
//       1  1  1  1 | user write to user page                   | Allowed       | Allowed
//

/* 0xff0bbb0b */
static const Bit8u priv_check[BX_PRIV_CHECK_SIZE] =
{
  1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1,
#if BX_CPU_LEVEL >= 4
  1, 0, 1, 1, 1, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1
#endif
};

// The 'priv_check' array for shadow stack accesses
//
//      |3 |2 |1 |0 |
//      |us|us|rw|rw|
//       |  |  |  |
//       |  |  |  +---> r/w of current access
//       |  +--+------> u/s,r/w combined of page dir & table (cached)
//       +------------> u/s of current access
//
//    -------------------------------------------------------------------
//       0  0  0  0 | sys read from supervisor page             | Allowed
//       0  0  0  1 | sys write to read only supervisor page    | Allowed : shadow stack page looks like read only page
//       0  0  1  0 | sys read from supervisor page             | Allowed
//       0  0  1  1 | sys write to supervisor page              | Allowed
//       0  1  0  0 | sys read from read only user page         | Not Allowed   : supervisor-mode shadow-stack access is not allowed to a user-mode page
//       0  1  0  1 | sys write to read only user page          | Not Allowed   : supervisor-mode shadow-stack access is not allowed to a user-mode page
//       0  1  1  0 | sys read from user page                   | Not Allowed   : supervisor-mode shadow-stack access is not allowed to a user-mode page
//       0  1  1  1 | sys write to user page                    | Not Allowed   : supervisor-mode shadow-stack access is not allowed to a user-mode page
//       1  0  0  0 | user read from read only supervisor page  | Not Allowed   : user-mode shadow-stack access is not allowed to a supervisor-mode page
//       1  0  0  1 | user write to read only supervisor page   | Not Allowed   : user-mode shadow-stack access is not allowed to a supervisor-mode page
//       1  0  1  0 | user read from supervisor page            | Not Allowed   : user-mode shadow-stack access is not allowed to a supervisor-mode page
//       1  0  1  1 | user write to supervisor page             | Not Allowed   : user-mode shadow-stack access is not allowed to a supervisor-mode page
//       1  1  0  0 | user read from read only user page        | Allowed
//       1  1  0  1 | user write to read only user page         | Allowed : shadow stack page looks like read only page
//       1  1  1  0 | user read from user page                  | Allowed
//       1  1  1  1 | user write to user page                   | Allowed
//

#define BX_PAGING_PHY_ADDRESS_RESERVED_BITS (BX_PHY_ADDRESS_RESERVED_BITS & BX_CONST64(0xfffffffffffff))

const Bit64u PAGE_DIRECTORY_NX_BIT = BX_CONST64(0x8000000000000000);

const Bit64u BX_CR3_PAGING_MASK = BX_CONST64(0x000ffffffffff000);

// Each entry in the TLB cache has 3 entries:
//
//   lpf:         Linear Page Frame (page aligned linear address of page)
//     bits 32..12  Linear page frame
//     bit  11      0: TLB HostPtr access allowed, 1: not allowed
//     bit  10...0  Invalidate index
//
//   ppf:         Physical Page Frame (page aligned phy address of page)
//
//   hostPageAddr:
//                Host Page Frame address used for direct access to
//                the mem.vector[] space allocated for the guest physical
//                memory.  If this is zero, it means that a pointer
//                to the host space could not be generated, likely because
//                that page of memory is not standard memory (it might
//                be memory mapped IO, ROM, etc).
//
//   accessBits:
//
//     bit  31:     Page is a global page.
//
//       The following bits are used for a very efficient permissions
//       check.  The goal is to be able, using only the current privilege
//       level and access type, to determine if the page tables allow the
//       access to occur or at least should rewalk the page tables.  On
//       the first read access, permissions are set to only read, so a
//       rewalk is necessary when a subsequent write fails the tests.
//       This allows for the dirty bit to be set properly, but for the
//       test to be efficient.  Note that the CR0.WP flag is not present.
//       The values in the following flags is based on the current CR0.WP
//       value, necessitating a TLB flush when CR0.WP changes.
//
//       The test bit:
//         OK = 1 << ((S<<2) | (W<<1) | U)
//
//       where S:1=Shadow Stack (CET)
//             W:1=Write, 0=Read;
//             U:1=CPL3, 0=CPL0-2
//
//       Thus for reads, it is:
//         OK = 0x01 << (          U )
//       for writes:
//         OK = 0x04 << (          U )
//       for shadow stack reads:
//         OK = 0x10 << (          U )
//       for shadow stack writes:
//         OK = 0x40 << (          U )
//
//     bit 3: Write   from User   privilege is OK
//     bit 2: Write   from System privilege is OK
//     bit 1: Read    from User   privilege is OK
//     bit 0: Read    from System privilege is OK
//
//       Note, that the TLB should have TLB_NoHostPtr bit set in the lpf when
//       direct access through host pointer is NOT allowed for the page.
//       A memory operation asking for a direct access through host pointer
//       will not set TLB_NoHostPtr bit in its lpf and thus get TLB miss
//       result when the direct access is not allowed.
//

const Bit32u TLB_NoHostPtr = 0x800; /* set this bit when direct access is NOT allowed */

#include "cpustats.h"

// ==============================================================

void BX_CPU_C::TLB_flush(void)
{
    INC_TLBFLUSH_STAT(tlbGlobalFlushes);

    invalidate_prefetch_q();
    invalidate_stack_cache();

    BX_CPU_THIS_PTR DTLB.flush();
    BX_CPU_THIS_PTR ITLB.flush();

#if BX_SUPPORT_MONITOR_MWAIT
    // invalidating of the TLB might change translation for monitored page
    // and cause subsequent MWAIT instruction to wait forever
    BX_CPU_THIS_PTR wakeup_monitor();
#endif

    // break all links bewteen traces
    BX_CPU_THIS_PTR iCache.breakLinks();
}


enum {
    ERROR_NOT_PRESENT = 0x00,
    ERROR_PROTECTION = 0x01,
    ERROR_WRITE_ACCESS = 0x02,
    ERROR_USER_ACCESS = 0x04,
    ERROR_RESERVED = 0x08,
    ERROR_CODE_ACCESS = 0x10,
    ERROR_PKEY = 0x20,
    ERROR_SHADOW_STACK = 0x40,
};

void BX_CPU_C::page_fault(unsigned fault, bx_address laddr, unsigned user, unsigned rw)
{
    unsigned isWrite = rw & 1;

    Bit32u error_code = fault | (user << 2) | (isWrite << 1);
#if BX_CPU_LEVEL >= 6
    if (rw == BX_EXECUTE) {
        if (BX_CPU_THIS_PTR cr4.get_SMEP())
            error_code |= ERROR_CODE_ACCESS; // I/D = 1
        if (BX_CPU_THIS_PTR cr4.get_PAE() && BX_CPU_THIS_PTR efer.get_NXE())
            error_code |= ERROR_CODE_ACCESS;
    }
#endif
#if BX_SUPPORT_CET
    bool is_shadow_stack = (rw & 4) != 0;
    if (is_shadow_stack)
        error_code |= ERROR_SHADOW_STACK;
#endif

#if BX_SUPPORT_SVM
    SvmInterceptException(BX_HARDWARE_EXCEPTION, BX_PF_EXCEPTION, error_code, 1, laddr); // before the CR2 was modified
#endif

#if BX_SUPPORT_VMX
    VMexit_Event(BX_HARDWARE_EXCEPTION, BX_PF_EXCEPTION, error_code, 1, laddr); // before the CR2 was modified
#endif

    BX_CPU_THIS_PTR cr2 = laddr;

#if BX_SUPPORT_X86_64
//debug    BX_DEBUG(("page fault for address %08x%08x @ %08x%08x",
//和上面是同一行        GET32H(laddr), GET32L(laddr), GET32H(RIP), GET32L(RIP)));
#else
    BX_DEBUG(("page fault for address %08x @ %08x", laddr, EIP));
#endif

//注释，异常    exception(BX_PF_EXCEPTION, error_code);
}


enum {
    BX_LEVEL_PML5 = 4,
    BX_LEVEL_PML4 = 3,
    BX_LEVEL_PDPTE = 2,
    BX_LEVEL_PDE = 1,
    BX_LEVEL_PTE = 0
};

static const char* bx_paging_level[5] = { " PTE", " PDE", " PDPE", " PML4", " PML5" }; // keep it 5 letters
#if BX_DEBUGGER
static const char* bx_nested_paging_level[5] = { "NPTE", "NPDE", "NPDPE", "NPML4", "NPML5" }; // keep it 5 letters
#endif

// combined_access legend:
// -----------------------
// 00    |
// 01    | R/W
// 02    | U/S
// 03    |
// ...
// 08    | Global
// 11-09 | Memtype (3 bits)


const Bit32u BX_COMBINED_ACCESS_WRITE = 0x2;
const Bit32u BX_COMBINED_ACCESS_USER = 0x4;
const Bit32u BX_COMBINED_ACCESS_GLOBAL_PAGE = 0x100;

#define IS_USER_PAGE(combined_access) (((combined_access) & BX_COMBINED_ACCESS_USER))
#define IS_WRITEABLE_PAGE(combined_access) (((combined_access) & BX_COMBINED_ACCESS_WRITE))
#define IS_NX_PAGE(combined_access) ((combined_access) & 0x1)

BX_CPP_INLINE Bit32u combine_memtype(Bit32u combined_access, BxMemtype memtype)
{
    return combined_access |= unsigned(memtype) << 9;
}

BX_CPP_INLINE BxMemtype extract_memtype(Bit32u combined_access)
{
    return BxMemtype((combined_access >> 9) & 0x7);
}

#if BX_CPU_LEVEL >= 6

//                Format of a Long Mode Non-Leaf Entry
// -----------------------------------------------------------
// 00    | Present (P)
// 01    | R/W
// 02    | U/S
// 03    | Page-Level Write-Through (PWT)
// 04    | Page-Level Cache-Disable (PCD)
// 05    | Accessed (A)
// 06    | (ignored)
// 07    | Page Size (PS), must be 0 if no Large Page on the level
// 11-08 | (ignored)
// PA-12 | Physical address of 4-KByte aligned page-directory-pointer table
// 51-PA | Reserved (must be zero)
// 62-52 | (ignored)
// 63    | Execute-Disable (XD) (if EFER.NXE=1, reserved otherwise)
// -----------------------------------------------------------

#define PAGING_PAE_RESERVED_BITS (BX_PAGING_PHY_ADDRESS_RESERVED_BITS)

// in legacy PAE mode bits [62:52] are reserved. bit 63 is NXE
#define PAGING_LEGACY_PAE_RESERVED_BITS (BX_PAGING_PHY_ADDRESS_RESERVED_BITS | BX_CONST64(0x7ff0000000000000))

//       Format of a PDPTE that References a 1-GByte Page
// -----------------------------------------------------------
// 00    | Present (P)
// 01    | R/W
// 02    | U/S
// 03    | Page-Level Write-Through (PWT)
// 04    | Page-Level Cache-Disable (PCD)
// 05    | Accessed (A)
// 06    | (ignored)
// 07    | Page Size, must be 1 to indicate a 1-GByte Page
// 08    | Global (G) (if CR4.PGE=1, ignored otherwise)
// 11-09 | (ignored)
// 12    | PAT (if PAT is supported, reserved otherwise)
// 29-13 | Reserved (must be zero)
// PA-30 | Physical address of the 1-Gbyte Page
// 51-PA | Reserved (must be zero)
// 62-52 | (ignored)
// 63    | Execute-Disable (XD) (if EFER.NXE=1, reserved otherwise)
// -----------------------------------------------------------

#define PAGING_PAE_PDPTE1G_RESERVED_BITS (BX_PAGING_PHY_ADDRESS_RESERVED_BITS | BX_CONST64(0x3FFFE000))

//        Format of a PAE PDE that Maps a 2-MByte Page
// -----------------------------------------------------------
// 00    | Present (P)
// 01    | R/W
// 02    | U/S
// 03    | Page-Level Write-Through (PWT)
// 04    | Page-Level Cache-Disable (PCD)
// 05    | Accessed (A)
// 06    | Dirty (D)
// 07    | Page Size (PS), must be 1 to indicate a 2-MByte Page
// 08    | Global (G) (if CR4.PGE=1, ignored otherwise)
// 11-09 | (ignored)
// 12    | PAT (if PAT is supported, reserved otherwise)
// 20-13 | Reserved (must be zero)
// PA-21 | Physical address of the 2-MByte page
// 51-PA | Reserved (must be zero)
// 62-52 | ignored in long mode, reserved (must be 0) in legacy PAE mode
// 63    | Execute-Disable (XD) (if EFER.NXE=1, reserved otherwise)
// -----------------------------------------------------------

#define PAGING_PAE_PDE2M_RESERVED_BITS (BX_PAGING_PHY_ADDRESS_RESERVED_BITS | BX_CONST64(0x001FE000))

//        Format of a PAE PTE that Maps a 4-KByte Page
// -----------------------------------------------------------
// 00    | Present (P)
// 01    | R/W
// 02    | U/S
// 03    | Page-Level Write-Through (PWT)
// 04    | Page-Level Cache-Disable (PCD)
// 05    | Accessed (A)
// 06    | Dirty (D)
// 07    | PAT (if PAT is supported, reserved otherwise)
// 08    | Global (G) (if CR4.PGE=1, ignored otherwise)
// 11-09 | (ignored)
// PA-12 | Physical address of the 4-KByte page
// 51-PA | Reserved (must be zero)
// 62-52 | ignored in long mode, reserved (must be 0) in legacy PAE mode
// 63    | Execute-Disable (XD) (if EFER.NXE=1, reserved otherwise)
// -----------------------------------------------------------

int BX_CPU_C::check_entry_PAE(const char* s, int leaf, Bit64u entry, Bit64u reserved, unsigned rw, bool* nx_page)
{
    if (!(entry & 0x1)) {
//debug        BX_DEBUG(("PAE %s: entry not present", s));
        return ERROR_NOT_PRESENT;
    }

    if (entry & reserved) {
//debug        BX_DEBUG(("PAE %s: reserved bit is set 0x" FMT_ADDRX64 "(reserved: " FMT_ADDRX64 ")", s, entry, entry & reserved));
        return ERROR_RESERVED | ERROR_PROTECTION;
    }

    // PS bit set
    if (entry & 0x80) {
        if (leaf > (BX_LEVEL_PDE + !!is_cpu_extension_supported(BX_ISA_1G_PAGES))) {
//debug            BX_DEBUG(("PAE %s: PS bit set !", s));
            return ERROR_RESERVED | ERROR_PROTECTION;
        }
    }

    if (entry & PAGE_DIRECTORY_NX_BIT) {
        *nx_page = true;
    }

    return -1;
}

#endif

#if BX_PHY_ADDRESS_WIDTH > 40
const Bit32u PAGING_PDE4M_RESERVED_BITS = 0; // there are no reserved bits in PDE4M when physical address is wider than 40 bit
#else
const Bit32u PAGING_PDE4M_RESERVED_BITS = ((1 << (41 - BX_PHY_ADDRESS_WIDTH)) - 1) << (13 + BX_PHY_ADDRESS_WIDTH - 32);
#endif

// Translate a linear address to a physical address in legacy paging mode
bx_phy_address BX_CPU_C::translate_linear_legacy(bx_address laddr, Bit32u& lpf_mask, unsigned user, unsigned rw)
{
    bx_phy_address entry_addr[2], ppf = (Bit32u)BX_CPU_THIS_PTR cr3 & BX_CR3_PAGING_MASK;
    Bit32u entry[2];
    BxMemtype entry_memtype[2] = { 0 };
    int leaf;

    lpf_mask = 0xfff;
    Bit32u combined_access = (BX_COMBINED_ACCESS_WRITE | BX_COMBINED_ACCESS_USER);
    Bit32u curr_entry = (Bit32u)BX_CPU_THIS_PTR cr3;

    for (leaf = BX_LEVEL_PDE;; --leaf) {
        entry_addr[leaf] = ppf + ((laddr >> (10 + 10 * leaf)) & 0xffc);
#if BX_SUPPORT_VMX >= 2
        if (BX_CPU_THIS_PTR in_vmx_guest) {
            if (BX_CPU_THIS_PTR vmcs.vmexec_ctrls2.EPT_ENABLE())
                entry_addr[leaf] = translate_guest_physical(entry_addr[leaf], laddr, true /* laddr_valid */, true /* page walk */,
                    IS_USER_PAGE(combined_access) != 0, IS_WRITEABLE_PAGE(combined_access) != 0, false /* nx */, BX_READ);
        }
#endif
#if BX_SUPPORT_SVM
        if (BX_CPU_THIS_PTR in_svm_guest && SVM_NESTED_PAGING_ENABLED) {
            entry_addr[leaf] = nested_walk(entry_addr[leaf], BX_RW, 1);
        }
#endif

#if BX_SUPPORT_MEMTYPE
        entry_memtype[leaf] = resolve_memtype(memtype_by_mtrr(entry_addr[leaf]), memtype_by_pat(calculate_pcd_pwt(curr_entry)));
#endif
        entry[leaf] = read_physical_dword(entry_addr[leaf], entry_memtype[leaf], AccessReason(BX_PTE_ACCESS + leaf));

        curr_entry = entry[leaf];
        if (!(curr_entry & 0x1)) {
//debug            BX_DEBUG(("%s: entry not present", bx_paging_level[leaf]));
            page_fault(ERROR_NOT_PRESENT, laddr, user, rw);
        }

        ppf = curr_entry & 0xfffff000;

        if (leaf == BX_LEVEL_PTE) break;

#if BX_CPU_LEVEL >= 5
        if ((curr_entry & 0x80) != 0 && BX_CPU_THIS_PTR cr4.get_PSE()) {
            // 4M paging, only if CR4.PSE enabled, ignore PDE.PS otherwise
            if (curr_entry & PAGING_PDE4M_RESERVED_BITS) {
//debug                BX_DEBUG(("PSE PDE4M: reserved bit is set: PDE=0x%08x", entry[BX_LEVEL_PDE]));
                page_fault(ERROR_RESERVED | ERROR_PROTECTION, laddr, user, rw);
            }

            // make up the physical frame number
            ppf = (curr_entry & 0xffc00000);
#if BX_PHY_ADDRESS_WIDTH > 32
            ppf |= ((bx_phy_address)(curr_entry & 0x003fe000)) << 19;
#endif
            lpf_mask = 0x3fffff;
            break;
        }
#endif

        combined_access &= curr_entry; // U/S and R/W
    }

    combined_access = check_leaf_entry_faults(laddr, entry[leaf], combined_access, user, rw);

#if BX_CPU_LEVEL >= 6
    if (BX_CPU_THIS_PTR cr4.get_PGE())
        combined_access |= (entry[leaf] & BX_COMBINED_ACCESS_GLOBAL_PAGE); // G

#if BX_SUPPORT_MEMTYPE
    combined_access = combine_memtype(combined_access, memtype_by_pat(calculate_pat((Bit32u)entry[leaf], lpf_mask)));
#endif
#endif

    bool isWrite = (rw & 1); // write or r-m-w

    update_access_dirty(entry_addr, entry, entry_memtype, leaf, isWrite);

    return (ppf | combined_access);
}

void BX_CPU_C::update_access_dirty(bx_phy_address* entry_addr, Bit32u* entry, BxMemtype* entry_memtype, unsigned leaf, unsigned write)
{
    if (leaf == BX_LEVEL_PTE) {
        // Update PDE A bit if needed
        if (!(entry[BX_LEVEL_PDE] & 0x20)) {
            entry[BX_LEVEL_PDE] |= 0x20;
            write_physical_dword(entry_addr[BX_LEVEL_PDE], entry[BX_LEVEL_PDE], entry_memtype[BX_LEVEL_PDE], BX_PDE_ACCESS); // should be done with locked RMW
        }
    }

    // Update A/D bits if needed
    // Specifically, a processor that supports CET will never set the dirty flag in a paging-structure entry in which the R/W flag is clear
    bool set_dirty = write && !(entry[leaf] & 0x40);
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_CET)) {
        if (set_dirty && !(entry[leaf] & 0x02)) {
//panic            BX_PANIC(("Legacy Paging: asked to set dirty on paging leaf entry with R/W bit clear"));
        }
    }
    if (!(entry[leaf] & 0x20) || set_dirty) {
        entry[leaf] |= 0x20; // Update A and possibly D bits
        if (set_dirty) entry[leaf] |= 0x40;
        write_physical_dword(entry_addr[leaf], entry[leaf], entry_memtype[leaf], AccessReason(BX_PTE_ACCESS + leaf)); // should be done with locked RMW
    }
}


// Translate a linear address to a physical address
bx_phy_address BX_CPU_C::translate_linear(bx_TLB_entry* tlbEntry, bx_address laddr, unsigned user, unsigned rw)
{
#if BX_SUPPORT_X86_64
    if (!long_mode()) laddr &= 0xffffffff;
#endif

    bx_phy_address paddress, ppf, poffset = PAGE_OFFSET(laddr);
    unsigned isWrite = rw & 1; // write or r-m-w
    unsigned isExecute = (rw == BX_EXECUTE);
    unsigned isShadowStack = (rw & 4); // 4 if shadowstack and 0 otherwise
    bx_address lpf = LPFOf(laddr);

    INC_TLB_STAT(tlbLookups);
    if (isExecute)
        INC_TLB_STAT(tlbExecuteLookups);
    if (isWrite)
        INC_TLB_STAT(tlbWriteLookups);

    // already looked up TLB for code access
    if (!isExecute && TLB_LPFOf(tlbEntry->lpf) == lpf)
    {
        paddress = tlbEntry->ppf | poffset;

#if BX_SUPPORT_PKEYS
        if (isWrite) {
            if (tlbEntry->accessBits & (1 << (isShadowStack | (isWrite << 1) | user)) & BX_CPU_THIS_PTR wr_pkey[tlbEntry->pkey])
                return paddress;
        }
        else {
            if (tlbEntry->accessBits & (1 << (isShadowStack | user)) & BX_CPU_THIS_PTR rd_pkey[tlbEntry->pkey])
                return paddress;
        }
#else
        if (tlbEntry->accessBits & (1 << (isShadowStack | (isWrite << 1) | user)))
            return paddress;
#endif

        // The current access does not have permission according to the info
        // in our TLB cache entry.  Re-walk the page tables, in case there is
        // updated information in the memory image, and let the long path code
        // generate an exception if one is warranted.

        // Invalidate the TLB entry before re-walk as re-walk may end with paging fault.
        // The entry will be reinitialized later if page walk succeeds.
        tlbEntry->invalidate();
    }

    INC_TLB_STAT(tlbMisses);
    if (isExecute)
        INC_TLB_STAT(tlbExecuteMisses);
    if (isWrite)
        INC_TLB_STAT(tlbWriteMisses);

    Bit32u lpf_mask = 0xfff; // 4K pages
    Bit32u combined_access = BX_COMBINED_ACCESS_WRITE | BX_COMBINED_ACCESS_USER;
#if BX_SUPPORT_X86_64
    Bit32u pkey = 0;
#endif

    if (BX_CPU_THIS_PTR cr0.get_PG())
    {
//        BX_DEBUG(("page walk for%s address 0x" FMT_LIN_ADDRX, isShadowStack ? " shadow stack" : "", laddr));

#if BX_CPU_LEVEL >= 6
#if BX_SUPPORT_X86_64
        if (long_mode())
            paddress = translate_linear_long_mode(laddr, lpf_mask, pkey, user, rw);
        else
#endif
            if (BX_CPU_THIS_PTR cr4.get_PAE())
                paddress = translate_linear_PAE(laddr, lpf_mask, user, rw);
            else
#endif
                paddress = translate_linear_legacy(laddr, lpf_mask, user, rw);

        // translate_linear functions return combined U/S, R/W bits, Global Page bit
        // and also effective page tables memory type in lower 12 bits of the physical address.
        // Bit 1 - R/W bit
        // Bit 2 - U/S bit
        // Bit 8 - Global bit
        // Bit 9,10,11 - Effective Memory Table from page tables
        combined_access = paddress & lpf_mask; // capture page walk info delivered with paddress
        paddress = (paddress & ~((Bit64u)lpf_mask)) | (laddr & lpf_mask);

#if BX_CPU_LEVEL >= 5
        if (lpf_mask > 0xfff) {
            if (isExecute)
                BX_CPU_THIS_PTR ITLB.split_large = true;
            else
                BX_CPU_THIS_PTR DTLB.split_large = true;
        }
#endif
    }
    else {
        // no paging
        paddress = (bx_phy_address)laddr;
        // treat as if page is USER, WRITEABLE and EXECUTABLE if no paging enabled
        combined_access = combine_memtype(combined_access, BX_MEMTYPE_WB); // act as PAT memory type is WB
    }

    // Calculate physical memory address and fill in TLB cache entry
#if BX_SUPPORT_VMX >= 2
    bool spp_page = false;
    if (BX_CPU_THIS_PTR in_vmx_guest) {
        if (BX_CPU_THIS_PTR vmcs.vmexec_ctrls2.EPT_ENABLE()) {
            paddress = translate_guest_physical(paddress, laddr, true /* laddr_valid */, false /* page walk */,
                IS_USER_PAGE(combined_access) != 0, IS_WRITEABLE_PAGE(combined_access) != 0, IS_NX_PAGE(combined_access), rw, (isShadowStack && !user), &spp_page);
        }
    }
#endif
#if BX_SUPPORT_SVM
    if (BX_CPU_THIS_PTR in_svm_guest && SVM_NESTED_PAGING_ENABLED) {
        // hack: ignore isExecute attribute in SMM mode under SVM virtualization
        if (BX_CPU_THIS_PTR in_smm && rw == BX_EXECUTE) rw = BX_READ;

        paddress = nested_walk(paddress, rw, 0);
    }
#endif
    paddress = A20ADDR(paddress);
    ppf = PPFOf(paddress);

    // direct memory access is NOT allowed by default
    tlbEntry->lpf = lpf | TLB_NoHostPtr;
    tlbEntry->lpf_mask = lpf_mask;
#if BX_SUPPORT_PKEYS
    tlbEntry->pkey = pkey;
#endif
    tlbEntry->ppf = ppf;
    tlbEntry->accessBits = 0;

    if (isExecute) {
        tlbEntry->accessBits |= TLB_SysExecuteOK;
    }
    else {
#if BX_SUPPORT_CET
        if (isShadowStack) {
            tlbEntry->accessBits |= TLB_SysReadOK | TLB_SysReadShadowStackOK;
            if (isWrite)
                tlbEntry->accessBits |= TLB_SysWriteShadowStackOK;
        }
        else
#endif
        {
            tlbEntry->accessBits |= TLB_SysReadOK;
            if (isWrite)
                tlbEntry->accessBits |= TLB_SysWriteOK;
        }
    }

    if (!BX_CPU_THIS_PTR cr0.get_PG()
#if BX_SUPPORT_VMX >= 2
        && !(BX_CPU_THIS_PTR in_vmx_guest && BX_CPU_THIS_PTR vmcs.vmexec_ctrls2.EPT_ENABLE())
#endif
#if BX_SUPPORT_SVM
        && !(BX_CPU_THIS_PTR in_svm_guest && SVM_NESTED_PAGING_ENABLED)
#endif
        ) {
        if (isExecute)
            tlbEntry->accessBits |= TLB_UserExecuteOK;
        else
            tlbEntry->accessBits |= TLB_UserReadOK | TLB_UserWriteOK;
    }
    else {
        if (IS_USER_PAGE(combined_access)) {

            if (user) {
                if (isExecute) {
                    tlbEntry->accessBits |= TLB_UserExecuteOK;
                }
                else {
#if BX_SUPPORT_CET
                    if (isShadowStack) {
                        tlbEntry->accessBits |= TLB_UserReadOK | TLB_UserReadShadowStackOK;
                        if (isWrite)
                            tlbEntry->accessBits |= TLB_UserWriteShadowStackOK;
                    }
                    else
#endif
                    {
                        tlbEntry->accessBits |= TLB_UserReadOK;
                        if (isWrite)
                            tlbEntry->accessBits |= TLB_UserWriteOK;
                    }
                }
            }

#if BX_CPU_LEVEL >= 6
            if (isExecute) {
                if (BX_CPU_THIS_PTR cr4.get_SMEP())
                    tlbEntry->accessBits &= ~TLB_SysExecuteOK;
            }
            else {
                if (BX_CPU_THIS_PTR cr4.get_SMAP())
                    tlbEntry->accessBits &= ~(TLB_SysReadOK | TLB_SysWriteOK);
            }
#endif

#if BX_SUPPORT_CET
            // system shadow stack accesses cannot access user pages
            tlbEntry->accessBits &= ~(TLB_SysReadShadowStackOK | TLB_SysWriteShadowStackOK);
#endif
        }

#if BX_SUPPORT_X86_64
        if (long64_mode() && BX_CPU_THIS_PTR cr4.get_LASS()) {
            if (lpf >> 63) { // supervisor, cannot be accessed by user
                tlbEntry->accessBits &= ~(TLB_UserReadOK | TLB_UserWriteOK | TLB_UserReadShadowStackOK | TLB_UserWriteShadowStackOK | TLB_UserExecuteOK);
            }
            else {           // user, cannot be executed by supervisor, cannot be accessed by supervisor if CR4.SMAP=1
                tlbEntry->accessBits &= ~(TLB_SysExecuteOK);
                if (BX_CPU_THIS_PTR cr4.get_SMAP())
                    tlbEntry->accessBits &= ~(TLB_SysReadOK | TLB_SysWriteOK | TLB_SysReadShadowStackOK | TLB_SysWriteShadowStackOK);
            }
        }
#endif
    }

#if BX_SUPPORT_VMX >= 2
    if (spp_page) {
        // the page was write-allowed only due to SPP, such pages cannot be cached as WriteOK
        tlbEntry->accessBits &= ~(TLB_SysWriteShadowStackOK | TLB_UserWriteShadowStackOK | TLB_SysWriteOK | TLB_UserWriteOK);
    }
#endif

#if BX_CPU_LEVEL >= 6
    if (combined_access & BX_COMBINED_ACCESS_GLOBAL_PAGE) // Global bit
        tlbEntry->accessBits |= TLB_GlobalPage;
#endif

    // Attempt to get a host pointer to this physical page. Put that
    // pointer in the TLB cache. Note if the request is vetoed, NULL
    // will be returned, and it's OK to OR zero in anyways.
    tlbEntry->hostPageAddr = BX_CPU_THIS_PTR getHostMemAddr(ppf, rw);
    if (tlbEntry->hostPageAddr) {
        // All access allowed also via direct pointer
#if BX_X86_DEBUGGER
        if (!hwbreakpoint_check(laddr, BX_HWDebugMemW, BX_HWDebugMemRW))
#endif
            tlbEntry->lpf = lpf; // allow direct access with HostPtr
    }

#if BX_SUPPORT_MEMTYPE
    tlbEntry->memtype = resolve_memtype(memtype_by_mtrr(tlbEntry->ppf), extract_memtype(combined_access) /* effective page tables memory type */);
#endif

    return paddress;
}

bx_hostpageaddr_t BX_CPU_C::getHostMemAddr(bx_phy_address paddr, unsigned rw)
{
#if BX_SUPPORT_VMX && BX_SUPPORT_X86_64
    if (is_virtual_apic_page(paddr))
        return 0; // Do not allow direct access to virtual apic page
#endif

#if BX_SUPPORT_APIC
    if (false)//注释，这里原本是这样的(BX_CPU_THIS_PTR lapic->is_selected(paddr))
        return 0; // Vetoed!  APIC address space
#endif

    return (bx_hostpageaddr_t)BX_MEM(0)->getHostMemAddr(BX_CPU_THIS, paddr, rw);
}

void BX_CPU_C::access_read_physical(bx_phy_address paddr, unsigned len, void* data)
{
#if BX_SUPPORT_VMX && BX_SUPPORT_X86_64
    if (is_virtual_apic_page(paddr)) {
        paddr = VMX_Virtual_Apic_Read(paddr, len, data);
    }
#endif

#if BX_SUPPORT_APIC
    if (BX_CPU_THIS_PTR lapic->is_selected(paddr)) {
//注释，设备        BX_CPU_THIS_PTR lapic->read(paddr, data, len);
        return;
    }
#endif

    BX_MEM(0)->readPhysicalPage(BX_CPU_THIS, paddr, len, data);
}

Bit8u BX_CPU_C::read_physical_byte(bx_phy_address paddr, BxMemtype memtype, AccessReason reason)
{
    Bit8u data;
    access_read_physical(paddr, 1, &data);
    BX_NOTIFY_PHY_MEMORY_ACCESS(paddr, 1, memtype, BX_READ, reason, &data);
    return data;
}

Bit16u BX_CPU_C::read_physical_word(bx_phy_address paddr, BxMemtype memtype, AccessReason reason)
{
    Bit16u data;
    access_read_physical(paddr, 2, (Bit8u*)(&data));
    BX_NOTIFY_PHY_MEMORY_ACCESS(paddr, 2, memtype, BX_READ, reason, (Bit8u*)(&data));
    return data;
}

Bit32u BX_CPU_C::read_physical_dword(bx_phy_address paddr, BxMemtype memtype, AccessReason reason)
{
    Bit32u data;
    access_read_physical(paddr, 4, (Bit8u*)(&data));
    BX_NOTIFY_PHY_MEMORY_ACCESS(paddr, 4, memtype, BX_READ, reason, (Bit8u*)(&data));
    return data;
}

Bit64u BX_CPU_C::read_physical_qword(bx_phy_address paddr, BxMemtype memtype, AccessReason reason)
{
    Bit64u data;
    access_read_physical(paddr, 8, (Bit8u*)(&data));
    BX_NOTIFY_PHY_MEMORY_ACCESS(paddr, 8, memtype, BX_READ, reason, (Bit8u*)(&data));
    return data;
}

void BX_CPU_C::access_write_physical(bx_phy_address paddr, unsigned len, void* data)
{
#if BX_SUPPORT_VMX && BX_SUPPORT_X86_64
    if (is_virtual_apic_page(paddr)) {
        VMX_Virtual_Apic_Write(paddr, len, data);
        return;
    }
#endif

#if BX_SUPPORT_APIC
    if (BX_CPU_THIS_PTR lapic->is_selected(paddr)) {
//注释，设备        BX_CPU_THIS_PTR lapic->write(paddr, data, len);
        return;
    }
#endif

    BX_MEM(0)->writePhysicalPage(BX_CPU_THIS, paddr, len, data);
}

void BX_CPU_C::write_physical_byte(bx_phy_address paddr, Bit8u val_8, BxMemtype memtype, AccessReason reason)
{
    access_write_physical(paddr, 1, &val_8);
    BX_NOTIFY_PHY_MEMORY_ACCESS(paddr, 1, memtype, BX_WRITE, reason, &val_8);
}

void BX_CPU_C::write_physical_word(bx_phy_address paddr, Bit16u val_16, BxMemtype memtype, AccessReason reason)
{
    access_write_physical(paddr, 2, &val_16);
    BX_NOTIFY_PHY_MEMORY_ACCESS(paddr, 2, memtype, BX_WRITE, reason, (Bit8u*)(&val_16));
}

void BX_CPU_C::write_physical_dword(bx_phy_address paddr, Bit32u val_32, BxMemtype memtype, AccessReason reason)
{
    access_write_physical(paddr, 4, &val_32);
    BX_NOTIFY_PHY_MEMORY_ACCESS(paddr, 4, memtype, BX_WRITE, reason, (Bit8u*)(&val_32));
}

void BX_CPU_C::write_physical_qword(bx_phy_address paddr, Bit64u val_64, BxMemtype memtype, AccessReason reason)
{
    access_write_physical(paddr, 8, &val_64);
    BX_NOTIFY_PHY_MEMORY_ACCESS(paddr, 8, memtype, BX_WRITE, reason, (Bit8u*)(&val_64));
}

#if BX_LARGE_RAMFILE
bool BX_CPU_C::check_addr_in_tlb_buffers(const Bit8u* addr, const Bit8u* end)
{
#if BX_SUPPORT_VMX
    if (BX_CPU_THIS_PTR vmcshostptr) {
        if ((BX_CPU_THIS_PTR vmcshostptr >= (const bx_hostpageaddr_t)addr) &&
            (BX_CPU_THIS_PTR vmcshostptr < (const bx_hostpageaddr_t)end)) return true;
    }
#endif

#if BX_SUPPORT_SVM
    if (BX_CPU_THIS_PTR vmcbhostptr) {
        if ((BX_CPU_THIS_PTR vmcbhostptr >= (const bx_hostpageaddr_t)addr) &&
            (BX_CPU_THIS_PTR vmcbhostptr < (const bx_hostpageaddr_t)end)) return true;
    }
#endif

    for (unsigned tlb_entry_num = 0; tlb_entry_num < BX_DTLB_SIZE; tlb_entry_num++) {
        bx_TLB_entry* tlbEntry = &BX_CPU_THIS_PTR DTLB.entry[tlb_entry_num];
        if (tlbEntry->valid()) {
            if ((tlbEntry->hostPageAddr >= (const bx_hostpageaddr_t)addr) &&
                (tlbEntry->hostPageAddr < (const bx_hostpageaddr_t)end))
                return true;
        }
    }

    for (unsigned tlb_entry_num = 0; tlb_entry_num < BX_ITLB_SIZE; tlb_entry_num++) {
        bx_TLB_entry* tlbEntry = &BX_CPU_THIS_PTR ITLB.entry[tlb_entry_num];
        if (tlbEntry->valid()) {
            if ((tlbEntry->hostPageAddr >= (const bx_hostpageaddr_t)addr) &&
                (tlbEntry->hostPageAddr < (const bx_hostpageaddr_t)end))
                return true;
        }
    }

    return false;
}
#endif

Bit32u BX_CPU_C::check_leaf_entry_faults(bx_address laddr, Bit64u leaf_entry, Bit32u combined_access, unsigned user, unsigned rw, bool nx_page)
{
#if BX_SUPPORT_CET
    bool shadow_stack = (rw & 4) != 0;
    if (shadow_stack) {
        // shadow stack pages:
        //  - R/W bit=1 in every paging structure entry except the leaf
        //  - R/W bit=0 and Dirty=1 for leaf entry
        bool shadow_stack_page = (IS_WRITEABLE_PAGE(combined_access) != 0) && ((leaf_entry & 0x40) != 0) && ((leaf_entry & 0x02) == 0);
        if (!shadow_stack_page) {
//debug            BX_DEBUG(("shadow stack access to not shadow stack page CA=%x entry=%x\n", combined_access, Bit32u(leaf_entry & 0xfff)));
            page_fault(ERROR_PROTECTION, laddr, user, rw);
        }

        combined_access &= leaf_entry; // U/S and R/W

        // must be to shadow stack page, check that U/S match
        if ((combined_access & BX_COMBINED_ACCESS_USER) ^ (user << 2)) {
//debug            BX_DEBUG(("shadow stack U/S access mismatch"));
            page_fault(ERROR_PROTECTION, laddr, user, rw);
        }
    }
    else
#endif
    {
        bool isWrite = (rw & 1); // write or r-m-w

        combined_access &= leaf_entry; // U/S and R/W

        unsigned priv_index =
#if BX_CPU_LEVEL >= 4
            (BX_CPU_THIS_PTR cr0.get_WP() << 4) |   // bit 4
#endif
            (user << 3) |                             // bit 3
            (combined_access & (BX_COMBINED_ACCESS_WRITE | BX_COMBINED_ACCESS_USER)) |
            (unsigned)isWrite;                     // bit 2,1,0

        if (!priv_check[priv_index] || (nx_page && rw == BX_EXECUTE))
            page_fault(ERROR_PROTECTION, laddr, user, rw);
    }

#if BX_CPU_LEVEL >= 6
    if (BX_CPU_THIS_PTR cr4.get_SMEP() && rw == BX_EXECUTE && !user) {
        if (IS_USER_PAGE(combined_access))
            page_fault(ERROR_PROTECTION, laddr, user, rw);
    }

    // SMAP protections are disabled if EFLAGS.AC=1
    if (BX_CPU_THIS_PTR cr4.get_SMAP() && !BX_CPU_THIS_PTR get_AC() && rw != BX_EXECUTE && !user) {
        if (IS_USER_PAGE(combined_access))
            page_fault(ERROR_PROTECTION, laddr, user, rw);
    }
#endif

    return combined_access;
}


#if BX_CPU_LEVEL >= 6

#if BX_SUPPORT_MEMTYPE
BX_CPP_INLINE Bit32u calculate_pcd_pwt(Bit32u entry)
{
    Bit32u pcd_pwt = (entry >> 3) & 0x3; // PCD, PWT are stored in bits 3 and 4
    return pcd_pwt;
}

// extract PCD, PWT and PAT pat bits from page table entry
BX_CPP_INLINE Bit32u calculate_pat(Bit32u entry, Bit32u lpf_mask)
{
    Bit32u pcd_pwt = calculate_pcd_pwt(entry);
    // PAT is stored in bit 12 for large pages and in bit 7 for small pages
    Bit32u pat = ((lpf_mask < 0x1000) ? (entry >> 7) : (entry >> 12)) & 0x1;
    return pcd_pwt | (pat << 2);
}
#endif

#if BX_SUPPORT_X86_64

#if BX_SUPPORT_PKEYS
Bit32u BX_CPU_C::handle_pkeys(bx_address laddr, Bit64u leaf_entry, unsigned user, unsigned rw)
{
    Bit32u pkey = 0;

    if (rw != BX_EXECUTE) {
        bool isWrite = (rw & 1); // write or r-m-w

        if (BX_CPU_THIS_PTR cr4.get_PKE()) {
            pkey = (leaf_entry >> 59) & 0xf;

            // check of accessDisable bit set
            if (user) {
                if (BX_CPU_THIS_PTR pkru & (1 << (pkey * 2))) {
                    BX_ERROR(("protection key access not allowed PKRU=%x pkey=%d", BX_CPU_THIS_PTR pkru, pkey));
                    page_fault(ERROR_PROTECTION | ERROR_PKEY, laddr, user, rw);
                }
            }

            // check of writeDisable bit set
            if (BX_CPU_THIS_PTR pkru & (1 << (pkey * 2 + 1))) {
                if (isWrite && (user || BX_CPU_THIS_PTR cr0.get_WP())) {
                    BX_ERROR(("protection key write not allowed PKRU=%x pkey=%d", BX_CPU_THIS_PTR pkru, pkey));
                    page_fault(ERROR_PROTECTION | ERROR_PKEY, laddr, user, rw);
                }
            }
        }

        if (BX_CPU_THIS_PTR cr4.get_PKS() && !user) {
            pkey = (leaf_entry >> 59) & 0xf;

            // check of accessDisable bit set
            if (BX_CPU_THIS_PTR pkrs & (1 << (pkey * 2))) {
                BX_ERROR(("protection key access not allowed PKRS=%x pkey=%d", BX_CPU_THIS_PTR pkrs, pkey));
                page_fault(ERROR_PROTECTION | ERROR_PKEY, laddr, user, rw);
            }

            // check of writeDisable bit set
            if (BX_CPU_THIS_PTR pkrs & (1 << (pkey * 2 + 1))) {
                if (isWrite && BX_CPU_THIS_PTR cr0.get_WP()) {
                    BX_ERROR(("protection key write not allowed PKRS=%x pkey=%d", BX_CPU_THIS_PTR pkrs, pkey));
                    page_fault(ERROR_PROTECTION | ERROR_PKEY, laddr, user, rw);
                }
            }
        }
    }

    return pkey;
}
#endif

// Translate a linear address to a physical address in long mode
bx_phy_address BX_CPU_C::translate_linear_long_mode(bx_address laddr, Bit32u& lpf_mask, Bit32u& pkey, unsigned user, unsigned rw)
{
    Bit64u curr_entry = BX_CPU_THIS_PTR cr3;

    bx_phy_address entry_addr[5];
    Bit64u entry[5];
    BxMemtype entry_memtype[5] = { BX_MEMTYPE_INVALID, BX_MEMTYPE_INVALID, BX_MEMTYPE_INVALID, BX_MEMTYPE_INVALID, BX_MEMTYPE_INVALID };

    Bit64u reserved = PAGING_PAE_RESERVED_BITS;
    if (!BX_CPU_THIS_PTR efer.get_NXE())
        reserved |= PAGE_DIRECTORY_NX_BIT;

    Bit64u offset_mask = ((BX_CONST64(1) << BX_CPU_THIS_PTR linaddr_width) - 1);
    lpf_mask = 0xfff;
    Bit32u combined_access = (BX_COMBINED_ACCESS_WRITE | BX_COMBINED_ACCESS_USER);
    bool nx_page = false;
    bx_phy_address ppf = curr_entry & BX_CR3_PAGING_MASK;

    int start_leaf = BX_CPU_THIS_PTR cr4.get_LA57() ? BX_LEVEL_PML5 : BX_LEVEL_PML4, leaf = start_leaf;

    for (;; --leaf) {
        entry_addr[leaf] = ppf + ((laddr >> (9 + 9 * leaf)) & 0xff8);
#if BX_SUPPORT_VMX >= 2
        if (BX_CPU_THIS_PTR in_vmx_guest) {
            if (BX_CPU_THIS_PTR vmcs.vmexec_ctrls2.EPT_ENABLE())
                entry_addr[leaf] = translate_guest_physical(entry_addr[leaf], laddr, true /* laddr_valid */, true /* page walk */,
                    IS_USER_PAGE(combined_access) != 0, IS_WRITEABLE_PAGE(combined_access) != 0, IS_NX_PAGE(combined_access), BX_READ);
        }
#endif
#if BX_SUPPORT_SVM
        if (BX_CPU_THIS_PTR in_svm_guest && SVM_NESTED_PAGING_ENABLED) {
            entry_addr[leaf] = nested_walk(entry_addr[leaf], BX_RW, 1);
        }
#endif

#if BX_SUPPORT_MEMTYPE
        entry_memtype[leaf] = resolve_memtype(memtype_by_mtrr(entry_addr[leaf]), memtype_by_pat(calculate_pcd_pwt((Bit32u)curr_entry)));
#endif
        entry[leaf] = read_physical_qword(entry_addr[leaf], entry_memtype[leaf], AccessReason(BX_PTE_ACCESS + leaf));

        offset_mask >>= 9;

        curr_entry = entry[leaf];
        int fault = check_entry_PAE(bx_paging_level[leaf], leaf, curr_entry, reserved, rw, &nx_page);
        if (fault >= 0)
            page_fault(fault, laddr, user, rw);

        ppf = curr_entry & BX_CONST64(0x000ffffffffff000);

        if (leaf == BX_LEVEL_PTE) break;

        if (curr_entry & 0x80) {
            ppf &= BX_CONST64(0x000fffffffffe000);
            if (ppf & offset_mask) {
//debug                BX_DEBUG(("long mode %s: reserved bit is set: 0x" FMT_ADDRX64, bx_paging_level[leaf], curr_entry));
                page_fault(ERROR_RESERVED | ERROR_PROTECTION, laddr, user, rw);
            }

            lpf_mask = (Bit32u)offset_mask;
            break;
        }

        combined_access &= curr_entry; // U/S and R/W
    }

#if BX_SUPPORT_PKEYS
    pkey = handle_pkeys(laddr, entry[leaf], user, rw);
#endif

    combined_access = check_leaf_entry_faults(laddr, entry[leaf], combined_access, user, rw, nx_page);

    if (BX_CPU_THIS_PTR cr4.get_PGE())
        combined_access |= (entry[leaf] & BX_COMBINED_ACCESS_GLOBAL_PAGE); // G
    combined_access |= (Bit32u)nx_page;

#if BX_SUPPORT_MEMTYPE
    combined_access = combine_memtype(combined_access, memtype_by_pat(calculate_pat((Bit32u)entry[leaf], lpf_mask)));
#endif

    bool isWrite = (rw & 1); // write or r-m-w

    // Update A/D bits if needed
    update_access_dirty_PAE(entry_addr, entry, entry_memtype, start_leaf, leaf, isWrite);

    return (ppf | combined_access);
}

#endif

void BX_CPU_C::update_access_dirty_PAE(bx_phy_address* entry_addr, Bit64u* entry, BxMemtype* entry_memtype, unsigned max_level, unsigned leaf, unsigned write)
{
    // Update A bit if needed
    for (unsigned level = max_level; level > leaf; level--) {
        if (!(entry[level] & 0x20)) {
            entry[level] |= 0x20;
            write_physical_qword(entry_addr[level], entry[level], entry_memtype[level], AccessReason(BX_PTE_ACCESS + level)); // should be done with locked RMW
        }
    }

    // Update A/D bits if needed
    // Specifically, a processor that supports CET will never set the dirty flag in a paging-structure entry in which the R/W flag is clear
    bool set_dirty = write && !(entry[leaf] & 0x40);
    if (BX_CPUID_SUPPORT_ISA_EXTENSION(BX_ISA_CET)) {
        if (set_dirty && !(entry[leaf] & 0x02)) {
//panic            BX_PANIC(("PAE: asked to set dirty on paging leaf entry with R/W bit clear"));
        }
    }
    if (!(entry[leaf] & 0x20) || set_dirty) {
        entry[leaf] |= 0x20; // Update A and possibly D bits
        if (set_dirty) entry[leaf] |= 0x40;
        write_physical_qword(entry_addr[leaf], entry[leaf], entry_memtype[leaf], AccessReason(BX_PTE_ACCESS + leaf)); // should be done with locked RMW
    }
}

//          Format of Legacy PAE PDPTR entry (PDPTE)
// -----------------------------------------------------------
// 00    | Present (P)
// 02-01 | Reserved (must be zero)
// 03    | Page-Level Write-Through (PWT) (486+), 0=reserved otherwise
// 04    | Page-Level Cache-Disable (PCD) (486+), 0=reserved otherwise
// 08-05 | Reserved (must be zero)
// 11-09 | (ignored)
// PA-12 | Physical address of 4-KByte aligned page directory
// 63-PA | Reserved (must be zero)
// -----------------------------------------------------------

#define PAGING_PAE_PDPTE_RESERVED_BITS (BX_PAGING_PHY_ADDRESS_RESERVED_BITS | BX_CONST64(0xFFF00000000001E6))

bool BX_CPP_AttrRegparmN(1) BX_CPU_C::CheckPDPTR(bx_phy_address cr3_val)
{
    // with Nested Paging PDPTRs are not loaded for guest page tables but
    // accessed on demand as part of the guest page walk
#if BX_SUPPORT_SVM
    if (BX_CPU_THIS_PTR in_svm_guest && SVM_NESTED_PAGING_ENABLED)
        return true;
#endif

    cr3_val &= 0xffffffe0;
#if BX_SUPPORT_VMX >= 2
    if (BX_CPU_THIS_PTR in_vmx_guest) {
        if (BX_CPU_THIS_PTR vmcs.vmexec_ctrls2.EPT_ENABLE())
            cr3_val = translate_guest_physical(cr3_val, 0, false /* laddr_valid */, true /* page walk */, 0, 0, 0, BX_READ);
    }
#endif

    Bit64u pdptr[4];
    unsigned n;

    for (n = 0; n < 4; n++) {
        // read and check PDPTE entries
        bx_phy_address pdpe_entry_addr = (bx_phy_address)(cr3_val | (n << 3));
        pdptr[n] = read_physical_qword(pdpe_entry_addr, BX_MEMTYPE_INVALID, AccessReason(BX_PDPTR0_ACCESS + n));

        if (pdptr[n] & 0x1) {
            if (pdptr[n] & PAGING_PAE_PDPTE_RESERVED_BITS) return false;
        }
    }

    // load new PDPTRs
    for (n = 0; n < 4; n++)
        BX_CPU_THIS_PTR PDPTR_CACHE.entry[n] = pdptr[n];

    return true; /* PDPTRs are fine */
}

#if BX_SUPPORT_VMX >= 2
bool BX_CPP_AttrRegparmN(1) BX_CPU_C::CheckPDPTR(const Bit64u* pdptr)
{
    for (unsigned n = 0; n < 4; n++) {
        if (pdptr[n] & 0x1) {
            if (pdptr[n] & PAGING_PAE_PDPTE_RESERVED_BITS) return false;
        }
    }

    return true; /* PDPTRs are fine */
}
#endif

bx_phy_address BX_CPU_C::translate_linear_load_PDPTR(bx_address laddr, unsigned user, unsigned rw)
{
    unsigned index = (laddr >> 30) & 0x3;
    Bit64u pdptr;

#if BX_SUPPORT_SVM
    if (BX_CPU_THIS_PTR in_svm_guest && SVM_NESTED_PAGING_ENABLED)
    {
        bx_phy_address cr3_val = BX_CPU_THIS_PTR cr3 & 0xffffffe0;
        cr3_val = nested_walk(cr3_val, BX_RW, 1);

        bx_phy_address pdpe_entry_addr = (bx_phy_address)(cr3_val | (index << 3));
        pdptr = read_physical_qword(pdpe_entry_addr, BX_MEMTYPE_INVALID, AccessReason(BX_PDPTR0_ACCESS + index));

        if (pdptr & 0x1) {
            if (pdptr & PAGING_PAE_PDPTE_RESERVED_BITS) {
                BX_DEBUG(("PAE PDPTE%d entry reserved bits set: 0x" FMT_ADDRX64, index, pdptr));
                page_fault(ERROR_RESERVED | ERROR_PROTECTION, laddr, user, rw);
            }
        }
    }
    else
#endif
    {
        pdptr = BX_CPU_THIS_PTR PDPTR_CACHE.entry[index];
    }

    if (!(pdptr & 0x1)) {
//debug        BX_DEBUG(("PAE PDPTE entry not present !"));
        page_fault(ERROR_NOT_PRESENT, laddr, user, rw);
    }

    return pdptr;
}

// Translate a linear address to a physical address in PAE paging mode
bx_phy_address BX_CPU_C::translate_linear_PAE(bx_address laddr, Bit32u& lpf_mask, unsigned user, unsigned rw)
{
    bx_phy_address entry_addr[2];
    Bit64u entry[2];
    BxMemtype entry_memtype[2] = { 0 };
    bool nx_page = false;
    int leaf;

    lpf_mask = 0xfff;
    Bit32u combined_access = (BX_COMBINED_ACCESS_WRITE | BX_COMBINED_ACCESS_USER);

    Bit64u reserved = PAGING_LEGACY_PAE_RESERVED_BITS;
    if (!BX_CPU_THIS_PTR efer.get_NXE())
        reserved |= PAGE_DIRECTORY_NX_BIT;

    Bit64u pdpte = translate_linear_load_PDPTR(laddr, user, rw);
    bx_phy_address ppf = pdpte & BX_CONST64(0x000ffffffffff000);
    Bit64u curr_entry = pdpte;

    for (leaf = BX_LEVEL_PDE;; --leaf) {
        entry_addr[leaf] = ppf + ((laddr >> (9 + 9 * leaf)) & 0xff8);
#if BX_SUPPORT_VMX >= 2
        if (BX_CPU_THIS_PTR in_vmx_guest) {
            if (BX_CPU_THIS_PTR vmcs.vmexec_ctrls2.EPT_ENABLE())
                entry_addr[leaf] = translate_guest_physical(entry_addr[leaf], laddr, true /* laddr_valid */, true /* page walk */,
                    IS_USER_PAGE(combined_access) != 0, IS_WRITEABLE_PAGE(combined_access) != 0, IS_NX_PAGE(combined_access), BX_READ);
        }
#endif
#if BX_SUPPORT_SVM
        if (BX_CPU_THIS_PTR in_svm_guest && SVM_NESTED_PAGING_ENABLED) {
            entry_addr[leaf] = nested_walk(entry_addr[leaf], BX_RW, 1);
        }
#endif

#if BX_SUPPORT_MEMTYPE
        entry_memtype[leaf] = resolve_memtype(memtype_by_mtrr(entry_addr[leaf]), memtype_by_pat(calculate_pcd_pwt((Bit32u)curr_entry)));
#endif
        entry[leaf] = read_physical_qword(entry_addr[leaf], entry_memtype[leaf], AccessReason(BX_PTE_ACCESS + leaf));

        curr_entry = entry[leaf];
        int fault = check_entry_PAE(bx_paging_level[leaf], leaf, curr_entry, reserved, rw, &nx_page);
        if (fault >= 0)
            page_fault(fault, laddr, user, rw);

        ppf = curr_entry & BX_CONST64(0x000ffffffffff000);

        if (leaf == BX_LEVEL_PTE) break;

        // Ignore CR4.PSE in PAE mode
        if (curr_entry & 0x80) {
            if (curr_entry & PAGING_PAE_PDE2M_RESERVED_BITS) {
//debug                BX_DEBUG(("PAE PDE2M: reserved bit is set PDE=0x" FMT_ADDRX64, curr_entry));
                page_fault(ERROR_RESERVED | ERROR_PROTECTION, laddr, user, rw);
            }

            // Make up the physical page frame address
            ppf = (bx_phy_address)(curr_entry & BX_CONST64(0x000fffffffe00000));
            lpf_mask = 0x1fffff;
            break;
        }

        combined_access &= curr_entry; // U/S and R/W
    }

    combined_access = check_leaf_entry_faults(laddr, entry[leaf], combined_access, user, rw, nx_page);

    if (BX_CPU_THIS_PTR cr4.get_PGE())
        combined_access |= (entry[leaf] & BX_COMBINED_ACCESS_GLOBAL_PAGE); // G
    combined_access |= (Bit32u)nx_page;

#if BX_SUPPORT_MEMTYPE
    combined_access = combine_memtype(combined_access, memtype_by_pat(calculate_pat((Bit32u)entry[leaf], lpf_mask)));
#endif

    bool isWrite = (rw & 1); // write or r-m-w

    // Update A/D bits if needed
    update_access_dirty_PAE(entry_addr, entry, entry_memtype, BX_LEVEL_PDE, leaf, isWrite);

    return (ppf | combined_access);
}

#endif
