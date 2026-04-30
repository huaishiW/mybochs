/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//   Copyright (c) 2011-2023 Stanislav Shwartsman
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
/////////////////////////////////////////////////////////////////////////

#define NEED_CPU_REG_SHORTCUTS 1
#include "bochs.h"
#include "wucpu.h"
#define LOG_THIS BX_CPU_THIS_PTR

#if BX_SUPPORT_APIC
#include "apic.h"
#endif

//注释，暂时还没有这个#include "iodev/iodev.h"
//用下面这两替代iodev.h
#include "pc_system.h"
#include "memory-bochs.h"

void BX_CPU_C::deliver_SIPI(unsigned vector)
{
    if (BX_CPU_THIS_PTR activity_state == BX_ACTIVITY_STATE_WAIT_FOR_SIPI) {
#if BX_SUPPORT_VMX
        if (BX_CPU_THIS_PTR in_vmx_guest)
            VMexit(VMX_VMEXIT_SIPI, vector);
#endif
        BX_CPU_THIS_PTR activity_state = BX_ACTIVITY_STATE_ACTIVE;
        RIP = 0;
        load_seg_reg(&BX_CPU_THIS_PTR sregs[BX_SEG_REG_CS], vector * 0x100);
        unmask_event(BX_EVENT_INIT | BX_EVENT_SMI | BX_EVENT_NMI);
//info        BX_INFO(("CPU %d started up at %04X:%08X by APIC",
//同上            BX_CPU_THIS_PTR bx_cpuid, vector * 0x100, EIP));
    }
    else {
//info        BX_INFO(("CPU %d started up by APIC, but was not halted at that time", BX_CPU_THIS_PTR bx_cpuid));
    }
}


void BX_CPU_C::deliver_INIT(void)
{
    if (!is_masked_event(BX_EVENT_INIT)) {
        signal_event(BX_EVENT_INIT);
    }
}

void BX_CPU_C::deliver_NMI(void)
{
    signal_event(BX_EVENT_NMI);
}

void BX_CPU_C::deliver_SMI(void)
{
    signal_event(BX_EVENT_SMI);
}

void BX_CPU_C::raise_INTR(void)
{
    signal_event(BX_EVENT_PENDING_INTR);
}

void BX_CPU_C::clear_INTR(void)
{
    clear_event(BX_EVENT_PENDING_INTR);
}
