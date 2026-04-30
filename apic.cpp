/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (c) 2002-2023 Zwane Mwaikambo, Stanislav Shwartsman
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
//  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
//
/////////////////////////////////////////////////////////////////////////

#define NEED_CPU_REG_SHORTCUTS 1
#include "bochs.h"
#include "wucpu.h"

#if BX_SUPPORT_APIC

#include "apic.h"
#include "scalar_arith.h"
//注释，暂时还没有这个#include "iodev/iodev.h"
//用下面这两替代iodev.h
#include "pc_system.h"
#include "memory-bochs.h"

extern bool simulate_xapic;

#define LOG_THIS this->

#define BX_CPU_APIC(i) (BX_CPU(i)->lapic)

const unsigned BX_LAPIC_FIRST_VECTOR = 0x10;
const unsigned BX_LAPIC_LAST_VECTOR = 0xff;

///////////// APIC BUS /////////////

bool apic_bus_deliver_interrupt(Bit8u vector, apic_dest_t dest, Bit8u delivery_mode, bool logical_dest, bool level, bool trig_mode)
{
    if (delivery_mode == APIC_DM_LOWPRI)
    {
        if (!logical_dest) {
            // I/O subsytem initiated interrupt with lowest priority delivery
            // which is not supported in physical destination mode
            return false;
        }
        else {
            return apic_bus_deliver_lowest_priority(vector, dest, trig_mode, 0);
        }
    }

    // determine destination local apics and deliver
    if (!logical_dest) {
        // physical destination mode
        if ((dest & apic_id_mask) == apic_id_mask) {
            return apic_bus_broadcast_interrupt(vector, delivery_mode, trig_mode, apic_id_mask);
        }
        else {
            // the destination is single agent
            for (unsigned i = 0; i < BX_NUM_LOCAL_APICS; i++)
            {
                if (BX_CPU_APIC(i)->get_id() == dest) {
                    BX_CPU_APIC(i)->deliver(vector, delivery_mode, trig_mode);
                    return true;
                }
            }

            return false;
        }
    }
    else {
        // logical destination mode
        if (dest == 0) return false;

        bool interrupt_delivered = false;

        for (int i = 0; i < BX_NUM_LOCAL_APICS; i++) {
            if (BX_CPU_APIC(i)->match_logical_addr(dest)) {
                BX_CPU_APIC(i)->deliver(vector, delivery_mode, trig_mode);
                interrupt_delivered = true;
            }
        }

        return interrupt_delivered;
    }
}

bool apic_bus_deliver_lowest_priority(Bit8u vector, apic_dest_t dest, bool trig_mode, bool broadcast)
{
    int i;

    if (!BX_CPU_APIC(0)->is_xapic()) {
        // search for if focus processor exists
        for (i = 0; i < BX_NUM_LOCAL_APICS; i++) {
            if (BX_CPU_APIC(i)->is_focus(vector)) {
                BX_CPU_APIC(i)->deliver(vector, APIC_DM_LOWPRI, trig_mode);
                return true;
            }
        }
    }

    // focus processor not found, looking for lowest priority agent
    int lowest_priority_agent = -1, lowest_priority = 0x100, priority;

    for (i = 0; i < BX_NUM_LOCAL_APICS; i++) {
        if (broadcast || BX_CPU_APIC(i)->match_logical_addr(dest)) {
            if (BX_CPU_APIC(i)->is_xapic())
                priority = BX_CPU_APIC(i)->get_tpr();
            else
                priority = BX_CPU_APIC(i)->get_apr();
            if (priority < lowest_priority) {
                lowest_priority = priority;
                lowest_priority_agent = i;
            }
        }
    }

    if (lowest_priority_agent >= 0)
    {
        BX_CPU_APIC(lowest_priority_agent)->deliver(vector, APIC_DM_LOWPRI, trig_mode);
        return true;
    }

    return false;
}

bool apic_bus_broadcast_interrupt(Bit8u vector, Bit8u delivery_mode, bool trig_mode, int exclude_cpu)
{
    if (delivery_mode == APIC_DM_LOWPRI)
    {
        return apic_bus_deliver_lowest_priority(vector, 0 /* doesn't matter */, trig_mode, 1);
    }

    // deliver to all bus agents except 'exclude_cpu'
    for (int i = 0; i < BX_NUM_LOCAL_APICS; i++) {
        if (i == exclude_cpu) continue;
        BX_CPU_APIC(i)->deliver(vector, delivery_mode, trig_mode);
    }

    return true;
}
#if 0 //注释，不确定plugin.h要不要
static void apic_bus_broadcast_eoi(Bit8u vector)
{
    DEV_ioapic_receive_eoi(vector);
}
#endif
#endif

bool bx_local_apic_c::get_vector(const Bit32u* reg, unsigned vector)
{
    return (reg[vector / 32] >> (vector % 32)) & 0x1;
}

void bx_local_apic_c::set_vector(Bit32u* reg, unsigned vector)
{
    reg[vector / 32] |= (1 << (vector % 32));
}

void bx_local_apic_c::clear_vector(Bit32u* reg, unsigned vector)
{
    reg[vector / 32] &= ~(1 << (vector % 32));
}

void bx_local_apic_c::startup_msg(Bit8u vector)
{
    cpu->deliver_SIPI(vector);
}

int bx_local_apic_c::highest_priority_int(const Bit32u* array) const
{
    for (int reg = 7; reg >= 0; reg--) {
        Bit32u tmp = array[reg];
#if BX_CPU_LEVEL >= 6
        tmp &= ier[reg];
#endif
        // ignore of interrupt vectors < 16 happen naturally as there is no way to ISR to it
        //  if (reg == 0) tmp &= 0xffff0000;
        if (tmp) {
            int vector = (reg * 32) + most_significant_bitd(tmp);
            return vector;
        }
    }

    return -1;
}


void bx_local_apic_c::service_local_apic(void)
{
#if 0 //注释，因为bx_dbg 
    if (bx_dbg.apic) {
        BX_INFO(("service_local_apic()"));
        print_status();
    }
#endif

    if (cpu->is_pending(BX_EVENT_PENDING_LAPIC_INTR)) return;  // INTR already up; do nothing

    // find first interrupt in irr.
    int first_irr = highest_priority_int(irr);
    if (first_irr < 0) return;   // no interrupts, leave INTR=0
    int first_isr = highest_priority_int(isr);
    if (first_isr >= 0 && first_irr <= first_isr) {
//debug        BX_DEBUG(("lapic(%d): not delivering int 0x%02x because int 0x%02x is in service", apic_id, first_irr, first_isr));
        return;
    }
    if (((Bit32u)(first_irr) & 0xf0) <= (task_priority & 0xf0)) {
//debug        BX_DEBUG(("lapic(%d): not delivering int 0x%02X because task_priority is 0x%02X", apic_id, first_irr, task_priority));
        return;
    }
    // interrupt has appeared in irr. Raise INTR. When the CPU
    // acknowledges, we will run highest_priority_int again and
    // return it.
//debug    BX_DEBUG(("service_local_apic(): setting INTR=1 for vector 0x%02x", first_irr));
    cpu->signal_event(BX_EVENT_PENDING_LAPIC_INTR);
}

bool bx_local_apic_c::is_selected(bx_phy_address addr)
{
    if (mode != BX_APIC_XAPIC_MODE) return 0;

    if ((addr & ~0xfff) == base_addr) {
        if ((addr & 0xf) != 0)
//info            BX_INFO(("warning: misaligned APIC access. addr=0x" FMT_PHY_ADDRX, addr));
        return true;
    }
    return false;
}

bool bx_local_apic_c::deliver(Bit8u vector, Bit8u delivery_mode, Bit8u trig_mode)
{
    switch (delivery_mode) {
    case APIC_DM_FIXED:
    case APIC_DM_LOWPRI:
//debug        BX_DEBUG(("Deliver lowest priority of fixed interrupt vector %02x", vector));
        trigger_irq(vector, trig_mode);
        break;
    case APIC_DM_SMI:
//info        BX_INFO(("Deliver SMI"));
        cpu->deliver_SMI();
        break;
    case APIC_DM_NMI:
//info         BX_INFO(("Deliver NMI"));
        cpu->deliver_NMI();
        break;
    case APIC_DM_INIT:
//info         BX_INFO(("Deliver INIT IPI"));
        cpu->deliver_INIT();
        break;
    case APIC_DM_SIPI:
//info         BX_INFO(("Deliver Start Up IPI"));
        startup_msg(vector);
        break;
    case APIC_DM_EXTINT:
//debug        BX_DEBUG(("Deliver EXTINT vector %02x", vector));
        trigger_irq(vector, trig_mode, 1);
        break;
    default:
        return false;
    }

    return true;
}

void bx_local_apic_c::trigger_irq(Bit8u vector, unsigned trigger_mode, bool bypass_irr_isr)
{
//debug    BX_DEBUG(("trigger interrupt vector=0x%02x", vector));

    if (/* vector > BX_LAPIC_LAST_VECTOR || */ vector < BX_LAPIC_FIRST_VECTOR) {
        shadow_error_status |= APIC_ERR_RX_ILLEGAL_VEC;
//info        BX_INFO(("bogus vector %#x, ignoring ...", vector));
        return;
    }

//debug    BX_DEBUG(("triggered vector %#02x", vector));

    if (!bypass_irr_isr) {
        if (get_vector(irr, vector)) {
//debug            BX_DEBUG(("triggered vector %#02x not accepted", vector));
            return;
        }
    }

    set_vector(irr, vector);
    if (trigger_mode)
        set_vector(tmr, vector); // set for level triggered
    else
        clear_vector(tmr, vector);

    service_local_apic();
}


bool bx_local_apic_c::match_logical_addr(apic_dest_t address)
{
    bool match = false;

#if BX_CPU_LEVEL >= 6
    if (mode == BX_APIC_X2APIC_MODE) {
        // only cluster model supported in x2apic mode
        if (address == 0xffffffff) // // broadcast all
            return true;
        if ((address & 0xffff0000) == (ldr & 0xffff0000))
            match = ((address & ldr & 0x0000ffff) != 0);
        return match;
    }
#endif

    // In both flat and clustered logical mode, a destination mask of all set bits indicates a broadcast.
    // See AMD spec. 16.6.1 "Receiving System and IPI Interrupts".
    if (address == 0xff) // broadcast all
        return true;

    if (dest_format == 0xf) {
        // flat model
        match = ((address & ldr) != 0);
//debug        BX_DEBUG(("comparing MDA %02x to my LDR %02x -> %s", address,
//同上            ldr, match ? "Match" : "Not a match"));
    }
    else if (dest_format == 0) {
        // cluster model
        if ((unsigned)(address & 0xf0) == (unsigned)(ldr & 0xf0))
            match = ((address & ldr & 0x0f) != 0);
    }
    else {
//panic        BX_PANIC(("bx_local_apic_c::match_logical_addr: unsupported dest format 0x%x", dest_format));
    }

    return match;
}

Bit8u bx_local_apic_c::get_apr(void)
{
    Bit32u tpr = (task_priority >> 4) & 0xf;
    int first_isr = highest_priority_int(isr);
    if (first_isr < 0) first_isr = 0;
    int first_irr = highest_priority_int(irr);
    if (first_irr < 0) first_irr = 0;
    Bit32u isrv = (first_isr >> 4) & 0xf;
    Bit32u irrv = (first_irr >> 4) & 0xf;
    Bit8u  apr;

    if ((tpr >= irrv) && (tpr > isrv)) {
        apr = task_priority & 0xff;
    }
    else {
        apr = ((tpr & isrv) > irrv) ? (tpr & isrv) : irrv;
        apr <<= 4;
    }

//debug    BX_DEBUG(("apr = %d", apr));

    return(Bit8u)apr;
}

bool bx_local_apic_c::is_focus(Bit8u vector) const
{
    if (focus_disable) return 0;
    return get_vector(irr, vector) || get_vector(isr, vector);
}

void bx_local_apic_c::deactivate_mwaitx_timer(void)
{
    if (!mwaitx_timer_active) return;
    bx_pc_system.deactivate_timer(mwaitx_timer_handle);
    mwaitx_timer_active = false;
}

