/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2019-2023  The Bochs Project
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

#if BX_SUPPORT_SVM
#include "svm.h"
#endif

#if BX_SUPPORT_APIC
#include "apic.h"
#endif

#include "pc_system.h"

#include "ia_opcodes.h"

#if BX_SUPPORT_MONITOR_MWAIT
bool BX_CPU_C::is_monitor(bx_phy_address begin_addr, unsigned len)
{
    if (!BX_CPU_THIS_PTR monitor.armed()) return false;

    bx_phy_address monitor_begin = BX_CPU_THIS_PTR monitor.monitor_addr;
    bx_phy_address monitor_end = monitor_begin + CACHE_LINE_SIZE - 1;

    bx_phy_address end_addr = begin_addr + len;
    if (begin_addr >= monitor_end || end_addr <= monitor_begin)
        return false;
    else
        return true;
}

void BX_CPU_C::check_monitor(bx_phy_address begin_addr, unsigned len)
{
    if (is_monitor(begin_addr, len)) wakeup_monitor();
}

void BX_CPU_C::wakeup_monitor(void)
{
    // wakeup from MWAIT state
    if (BX_CPU_THIS_PTR activity_state >= BX_ACTIVITY_STATE_MWAIT)
        BX_CPU_THIS_PTR activity_state = BX_ACTIVITY_STATE_ACTIVE;
    // clear monitor
    BX_CPU_THIS_PTR monitor.reset_monitor();
    // deactivate mwaitx timer if was active to avoid its redundant firing
//×¢ÊÍ£¬Ê±ÖÓ    BX_CPU_THIS_PTR lapic->deactivate_mwaitx_timer();
}
#endif
