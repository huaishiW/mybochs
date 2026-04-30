/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2001-2024  The Bochs Project
//
//  I/O memory handlers API Copyright (C) 2003 by Frank Cornelis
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
//  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"

#include "wucpu.h"
//注释，暂时还没有这个#include "iodev/iodev.h"
//用下面这两替代iodev.h
#include "pc_system.h"
#include "memory-bochs.h"
#define LOG_THIS BX_MEM(0)->

#define BX_MEM_HANDLERS   ((BX_CONST64(1) << BX_PHY_ADDRESS_WIDTH) >> 20) /* one per megabyte */

#define FLASH_READ_ARRAY  0xff
#define FLASH_INT_ID      0x90
#define FLASH_READ_STATUS 0x70
#define FLASH_CLR_STATUS  0x50
#define FLASH_ERASE_SETUP 0x20
#define FLASH_ERASE_SUSP  0xb0
#define FLASH_PROG_SETUP  0x40
#define FLASH_ERASE       0xd0

BX_MEM_C::BX_MEM_C() : BX_MEMORY_STUB_C()
{
	memory_handlers = NULL;
}

BX_MEM_C::~BX_MEM_C()
{
	cleanup_memory();
}

void BX_MEM_C::cleanup_memory()
{
    if (BX_MEM_THIS flash_modified) {
#if 0 //注释因为里面的flash_data
        bx_param_string_c* flash_data = SIM->get_param_string(BXPN_ROM_FLASH_DATA);
        if (!flash_data->isempty()) {
            BX_MEM_THIS save_flash_data(flash_data->getptr());
        }
#endif
        BX_MEM_THIS flash_modified = false;
    }

    BX_MEMORY_STUB_C::cleanup_memory();

    if (BX_MEM_THIS memory_handlers != NULL) {
        for (unsigned idx = 0; idx < BX_MEM_HANDLERS; idx++) {
            struct memory_handler_struct* memory_handler = BX_MEM_THIS memory_handlers[idx];
            struct memory_handler_struct* prev = NULL;
            while (memory_handler) {
                prev = memory_handler;
                memory_handler = memory_handler->next;
                delete prev;
            }
        }
        delete[] BX_MEM_THIS memory_handlers;
        BX_MEM_THIS memory_handlers = NULL;
    }
}

Bit8u* BX_MEM_C::getHostMemAddr(BX_CPU_C* cpu, bx_phy_address addr, unsigned rw)
{
    bx_phy_address a20addr = A20ADDR(addr);

    bool is_bios = (a20addr >= (bx_phy_address)BX_MEM_THIS bios_rom_addr);
#if BX_PHY_ADDRESS_LONG
    if (a20addr > BX_CONST64(0xffffffff)) is_bios = false;
#endif

    bool write = rw & 1;

    // allow direct access to SMRAM memory space for code and veto data
    if ((cpu != NULL) && (rw == BX_EXECUTE)) {
        // reading from SMRAM memory space
        if ((a20addr >= 0x000a0000 && a20addr < 0x000c0000) && (BX_MEM_THIS smram_available))
        {
            if (BX_MEM_THIS smram_enable || cpu->smm_mode())
                return BX_MEM_THIS get_vector(a20addr);
        }
    }

#if BX_SUPPORT_MONITOR_MWAIT
    if (write && BX_MEM_THIS is_monitor(a20addr & ~((bx_phy_address)(0xfff)), 0xfff)) {
        // Vetoed! Write monitored page !
        return(NULL);
    }
#endif

    struct memory_handler_struct* memory_handler = BX_MEM_THIS memory_handlers[a20addr >> 20];
    while (memory_handler) {
        if (memory_handler->begin <= a20addr &&
            memory_handler->end >= a20addr) {
            if (memory_handler->da_handler)
                return memory_handler->da_handler(a20addr, rw, memory_handler->param);
            else
                return(NULL); // Vetoed! memory handler for i/o apic, vram, mmio and PCI PnP
        }
        memory_handler = memory_handler->next;
    }

    if (!write) {
        if ((a20addr >= 0x000a0000 && a20addr < 0x000c0000))
            return(NULL); // Vetoed!  Mem mapped IO (VGA)
#if BX_SUPPORT_PCI
        else if (BX_MEM_THIS pci_enabled && (a20addr >= 0x000c0000 && a20addr < 0x00100000)) {
            unsigned area = (unsigned)(a20addr >> 14) & 0x0f;
            if (area > BX_MEM_AREA_F0000) area = BX_MEM_AREA_F0000;
            if (BX_MEM_THIS memory_type[area][0] == false) {
                // Read from ROM
                if ((a20addr & 0xfffe0000) == 0x000e0000) {
                    // last 128K of BIOS ROM mapped to 0xE0000-0xFFFFF
                    return (Bit8u*)&BX_MEM_THIS rom[BIOS_MAP_LAST128K(a20addr)];
                }
                else {
                    return (Bit8u*)&BX_MEM_THIS rom[(a20addr & EXROM_MASK) + BIOSROMSZ];
                }
            }
            else {
                // Read from ShadowRAM
                return BX_MEM_THIS get_vector(a20addr);
            }
        }
#endif
        else if ((a20addr < BX_MEM_THIS len) && !is_bios)
        {
            if (a20addr < 0x000c0000 || a20addr >= 0x00100000) {
                return BX_MEM_THIS get_vector(a20addr);
            }
            // must be in C0000 - FFFFF range
            else if ((a20addr & 0xfffe0000) == 0x000e0000) {
                // last 128K of BIOS ROM mapped to 0xE0000-0xFFFFF
                return (Bit8u*)&BX_MEM_THIS rom[BIOS_MAP_LAST128K(a20addr)];
            }
            else {
                return((Bit8u*)&BX_MEM_THIS rom[(a20addr & EXROM_MASK) + BIOSROMSZ]);
            }
        }
#if BX_PHY_ADDRESS_LONG
        else if (a20addr > BX_CONST64(0xffffffff)) {
            // Error, requested addr is out of bounds.
            return (Bit8u*)&BX_MEM_THIS bogus[a20addr & 0xfff];
        }
#endif
        else if (is_bios)
        {
            return (Bit8u*)&BX_MEM_THIS rom[a20addr & BIOS_MASK];
        }
        else
        {
            // Error, requested addr is out of bounds.
            return (Bit8u*)&BX_MEM_THIS bogus[a20addr & 0xfff];
        }
    }
    else
    { // op == {BX_WRITE, BX_RW}
        if ((a20addr >= BX_MEM_THIS len) || is_bios)
            return(NULL); // Error, requested addr is out of bounds.
        else if (a20addr >= 0x000a0000 && a20addr < 0x000c0000)
            return(NULL); // Vetoed!  Mem mapped IO (VGA)
#if BX_SUPPORT_PCI
        else if (BX_MEM_THIS pci_enabled && (a20addr >= 0x000c0000 && a20addr < 0x00100000))
        {
            // Veto direct writes to this area. Otherwise, there is a chance
            // for Guest2HostTLB and memory consistency problems, for example
            // when some 16K block marked as write-only using PAM registers.
            return(NULL);
        }
#endif
        else
        {
            if (a20addr < 0x000c0000 || a20addr >= 0x00100000) {
                return BX_MEM_THIS get_vector(a20addr);
            }
            else {
                return(NULL);  // Vetoed!  ROMs
            }
        }
    }
}

Bit8u BX_MEM_C::flash_read(Bit32u addr)
{
    Bit8u ret = 0;

    switch (BX_MEM_THIS flash_wsm_state) {
    case FLASH_INT_ID:
        if (addr & 1) {
            ret = (BX_MEM_THIS flash_type == 2) ? 0x7c : 0x94;
        }
        else {
            ret = 0x89;
        }
//debug        BX_DEBUG(("flash read ID (address = 0x%08x value = 0x%02x)", addr, ret));
        break;
    case FLASH_READ_ARRAY:
//debug        BX_DEBUG(("flash read from ROM (address = 0x%08x)", addr));
        ret = BX_MEM_THIS rom[addr];
        break;
    default:
        ret = BX_MEM_THIS flash_status;
        if (BX_MEM_THIS flash_wsm_state == FLASH_ERASE) {
            BX_MEM_THIS flash_status |= 0x80;
        }
//debug        BX_DEBUG(("flash read status (address = 0x%08x value = 0x%02x)", addr, ret));
    }
    return ret;
}

void BX_MEM_C::flash_write(Bit32u addr, Bit8u data)
{
    Bit32u flash_addr;
    int i;

    if (BX_MEM_THIS flash_type == 2) {
        flash_addr = addr & 0x3ffff;
    }
    else {
        flash_addr = addr & 0x1ffff;
    }
    if (BX_MEM_THIS flash_wsm_state == FLASH_PROG_SETUP) {
//debug        BX_DEBUG(("flash write to ROM (address = 0x%08x, data = 0x%02x)", flash_addr, data));
        BX_MEM_THIS rom[addr] &= data;
        BX_MEM_THIS flash_wsm_state = FLASH_READ_STATUS;
        BX_MEM_THIS flash_modified = true;
    }
    else {
//debug        BX_DEBUG(("flash write command (address = 0x%08x, code = 0x%02x)", flash_addr, data));
        switch (data) {
        case FLASH_INT_ID:
        case FLASH_READ_ARRAY:
        case FLASH_ERASE_SETUP:
        case FLASH_ERASE_SUSP:
        case FLASH_PROG_SETUP:
            BX_MEM_THIS flash_wsm_state = data;
            break;
        case FLASH_READ_STATUS:
            if (BX_MEM_THIS flash_wsm_state != FLASH_ERASE) {
                BX_MEM_THIS flash_wsm_state = data;
            }
            break;
        case FLASH_CLR_STATUS:
            BX_MEM_THIS flash_status &= ~0x38;
            BX_MEM_THIS flash_wsm_state = FLASH_READ_ARRAY;
            break;
        case FLASH_ERASE:
            if (BX_MEM_THIS flash_wsm_state == FLASH_ERASE_SETUP) {
                BX_MEM_THIS flash_status &= ~0xc0;
                BX_MEM_THIS flash_wsm_state = FLASH_ERASE;
                if ((BX_MEM_THIS flash_type == 1) &&
                    ((flash_addr == 0x1c000) || (flash_addr == 0x1d000))) {
                    for (i = 0; i < 0x1000; i++) {
                        BX_MEM_THIS rom[addr + i] = 0xff;
                    }
                    BX_MEM_THIS flash_modified = true;
                }
                else if ((BX_MEM_THIS flash_type == 2) &&
                    ((flash_addr == 0x38000) || (flash_addr == 0x3a000))) {
                    for (i = 0; i < 0x2000; i++) {
                        BX_MEM_THIS rom[addr + i] = 0xff;
                    }
                    BX_MEM_THIS flash_modified = true;
                }
            }
            else if (BX_MEM_THIS flash_wsm_state == FLASH_ERASE_SUSP) {
                BX_MEM_THIS flash_status &= ~0x40;
                BX_MEM_THIS flash_wsm_state = FLASH_ERASE;
            }
            else {
//debug                BX_DEBUG(("flash_write(): unexpected ERASE CONFIRM / ERASE RESUME"));
            }
            break;
//同下        default:
//debug            BX_DEBUG(("flash_write(): unsupported code 0x%02x", data));
        }
    }
}

