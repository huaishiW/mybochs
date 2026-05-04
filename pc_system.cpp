/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2001-2017  The Bochs Project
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
#include "iodev.h"
//注释，没有这个文件#include "bx_debug/debug.h"
#define LOG_THIS bx_pc_system.

#if defined(PROVIDE_M_IPS)
double     m_ips; // Millions of Instructions Per Second
#endif

// Option for turning off BX_TIMER_DEBUG?
// Check out m_ips and ips

#define SpewPeriodicTimerInfo 0
#define MinAllowableTimerPeriod 1

const Bit64u bx_pc_system_c::NullTimerInterval = 0xffffffff;


// constructor
bx_pc_system_c::bx_pc_system_c()
{
//logio.cc    this->put("pc_system", "SYS");

//assert    BX_ASSERT(numTimers == 0);

    // Timer[0] is the null timer.  It is initialized as a special
    // case here.  It should never be turned off or modified, and its
    // duration should always remain the same.
    ticksTotal = 0; // Reset ticks since emulator started.
    timer[0].inUse = 1;
    timer[0].period = NullTimerInterval;
    timer[0].active = 1;
    timer[0].continuous = 1;
    timer[0].funct = nullTimer;
    timer[0].this_ptr = this;
    numTimers = 1; // So far, only the nullTimer.
}

void bx_pc_system_c::initialize(Bit32u ips)
{
    ticksTotal = 0;
    timer[0].timeToFire = NullTimerInterval;
    currCountdown = NullTimerInterval;
    currCountdownPeriod = NullTimerInterval;
    lastTimeUsec = 0;
    usecSinceLast = 0;
    triggeredTimer = 0;
    HRQ = 0;
    kill_bochs_request = 0;

    // parameter 'ips' is the processor speed in Instructions-Per-Second
    m_ips = double(ips) / 1000000.0L;

//debug    BX_DEBUG(("ips = %u", (unsigned)ips));
}


void bx_pc_system_c::deactivate_timer(unsigned i)
{
#if BX_TIMER_DEBUG
    if (i >= numTimers)
        BX_PANIC(("deactivate_timer: timer %u OOB", i));
    if (i == 0)
        BX_PANIC(("deactivate_timer: timer 0 is the nullTimer!"));
#endif

    timer[i].active = 0;
}

int bx_pc_system_c::Reset(unsigned type)
{
    // type is BX_RESET_HARDWARE or BX_RESET_SOFTWARE
//info    BX_INFO(("bx_pc_system_c::Reset(%s) called", type == BX_RESET_HARDWARE ? "HARDWARE" : "SOFTWARE"));

    set_enable_a20(1);

    // Always reset cpu
    for (int i = 0; i < BX_SMP_PROCESSORS; i++) {
        BX_CPU(i)->reset(type);
    }

    // Reset devices only on Hardware resets
    if (type == BX_RESET_HARDWARE) {
//plugin.h        DEV_reset_devices(type);
    }

    return(0);
}

void bx_pc_system_c::set_enable_a20(bool value)
{
#if BX_SUPPORT_A20
    bool old_enable_a20 = enable_a20;

    if (value) {
        enable_a20 = 1;
#if BX_CPU_LEVEL < 2
        a20_mask = 0xfffff;
#elif BX_CPU_LEVEL == 2
        a20_mask = 0xffffff;
#elif BX_PHY_ADDRESS_LONG
        a20_mask = BX_CONST64(0xffffffffffffffff);
#else  /* 386+ */
        a20_mask = 0xffffffff;
#endif
    }
    else {
        enable_a20 = 0;
        /* mask off A20 address line */
#if BX_PHY_ADDRESS_LONG
        a20_mask = BX_CONST64(0xffffffffffefffff);
#else
        a20_mask = 0xffefffff;
#endif
    }

    BX_DBG_A20_REPORT(enable_a20);

//debug    BX_DEBUG(("A20: set() = %u", (unsigned)enable_a20));

    // If there has been a transition, we need to notify the CPUs so
    // they can potentially invalidate certain cache info based on
    // A20-line-applied physical addresses.
    if (old_enable_a20 != enable_a20) MemoryMappingChanged();
#else
    BX_DEBUG(("set_enable_a20: ignoring: BX_SUPPORT_A20 = 0"));
#endif
}

void bx_pc_system_c::MemoryMappingChanged(void)
{
    for (unsigned i = 0; i < BX_SMP_PROCESSORS; i++)
        BX_CPU(i)->TLB_flush();
}

void bx_pc_system_c::activate_timer_ticks(unsigned i, Bit64u ticks, bool continuous)
{
#if BX_TIMER_DEBUG
    if (i >= numTimers)
        BX_PANIC(("activate_timer_ticks: timer %u OOB", i));
    if (i == 0)
        BX_PANIC(("activate_timer_ticks: timer 0 is the NullTimer!"));
    if (timer[i].period < MinAllowableTimerPeriod)
        BX_PANIC(("activate_timer_ticks: timer[%u].period of " FMT_LL "u < min of %u",
            i, timer[i].period, MinAllowableTimerPeriod));
#endif

    // If the timer frequency is rediculously low, make it more sane.
    // This happens when 'ips' is too low.
    if (ticks < MinAllowableTimerPeriod) {
        //BX_INFO(("activate_timer_ticks: adjusting ticks of %llu to min of %u",
        //          ticks, MinAllowableTimerPeriod));
        ticks = MinAllowableTimerPeriod;
    }

    timer[i].period = ticks;
    timer[i].timeToFire = (ticksTotal + Bit64u(currCountdownPeriod - currCountdown)) + ticks;
    timer[i].active = 1;
    timer[i].continuous = continuous;

    if (ticks < Bit64u(currCountdown)) {
        // This new timer needs to fire before the current countdown.
        // Skew the current countdown and countdown period to be smaller
        // by the delta.
        currCountdownPeriod -= (currCountdown - Bit32u(ticks));
        currCountdown = Bit32u(ticks);
    }
}

int bx_pc_system_c::register_timer_ticks(void* this_ptr, bx_timer_handler_t funct,
    Bit64u ticks, bool continuous, bool active, const char* id)
{
    unsigned i;

    // If the timer frequency is rediculously low, make it more sane.
    // This happens when 'ips' is too low.
    if (ticks < MinAllowableTimerPeriod) {
        //BX_INFO(("register_timer_ticks: adjusting ticks of %llu to min of %u",
        //          ticks, MinAllowableTimerPeriod));
        ticks = MinAllowableTimerPeriod;
    }

    // search for new timer (i = 0 is reserved for NullTimer)
    for (i = 1; i < numTimers; i++) {
        if (timer[i].inUse == 0)
            break;
    }

    if (numTimers >= BX_MAX_TIMERS) {
//panic        BX_PANIC(("register_timer: too many registered timers"));
        return -1;
    }
#if BX_TIMER_DEBUG
    if (this_ptr == NULL)
        BX_PANIC(("register_timer_ticks: this_ptr is NULL!"));
    if (funct == NULL)
        BX_PANIC(("register_timer_ticks: funct is NULL!"));
#endif

    timer[i].inUse = 1;
    timer[i].period = ticks;
    timer[i].timeToFire = (ticksTotal + Bit64u(currCountdownPeriod - currCountdown)) + ticks;
    timer[i].active = active;
    timer[i].continuous = continuous;
    timer[i].funct = funct;
    timer[i].this_ptr = this_ptr;
    strncpy(timer[i].id, id, BxMaxTimerIDLen);
    timer[i].id[BxMaxTimerIDLen - 1] = 0; // Null terminate if not already.
    timer[i].param = 0;

    if (active) {
        if (ticks < Bit64u(currCountdown)) {
            // This new timer needs to fire before the current countdown.
            // Skew the current countdown and countdown period to be smaller
            // by the delta.
            currCountdownPeriod -= (currCountdown - Bit32u(ticks));
            currCountdown = Bit32u(ticks);
        }
    }

//debug    BX_DEBUG(("timer id %d registered for '%s'", i, id));
    // If we didn't find a free slot, increment the bound, numTimers.
    if (i == numTimers)
        numTimers++; // One new timer installed.

    // Return timer id.
    return i;
}

void bx_pc_system_c::start_timers(void) {}

void bx_pc_system_c::nullTimer(void* this_ptr)
{
    // This function is always inserted in timer[0].  It is sort of
    // a heartbeat timer.  It ensures that at least one timer is
    // always active to make the timer logic more simple, and has
    // a duration of less than the maximum 32-bit integer, so that
    // a 32-bit size can be used for the hot countdown timer.  The
    // rest of the timer info can be 64-bits.  This is also a good
    // place for some logic to report actual emulated
    // instructions-per-second (IPS) data when measured relative to
    // the host computer's wall clock.

    UNUSED(this_ptr);

#if SpewPeriodicTimerInfo
    BX_INFO(("==================================="));
    for (unsigned i = 0; i < bx_pc_system.numTimers; i++) {
        if (bx_pc_system.timer[i].active) {
            BX_INFO(("BxTimer(%s): period=" FMT_LL "u, continuous=%u",
                bx_pc_system.timer[i].id, bx_pc_system.timer[i].period,
                bx_pc_system.timer[i].continuous));
        }
    }
#endif
}
