/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2001-2023  The Bochs Project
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

#include "bochs.h"
#include "bxversion.h"
#include "param_names.h"
#include "wucpu.h"
#include "iodev.h"



#ifdef HAVE_LOCALE_H
#include <locale.h>
#endif

#if BX_WITH_SDL || BX_WITH_SDL2
// since SDL redefines main() to SDL_main(), we must include SDL.h so that the
// C language prototype is found.  Otherwise SDL_main() will get its name
// mangled and not match what the SDL library is expecting.
#include <SDL.h>

#if defined(macintosh)
// Work around a bug in SDL 1.2.4 on MacOS X, which redefines getenv to
// SDL_getenv, but then neglects to provide SDL_getenv.  It happens
// because we are defining -Dmacintosh.
#undef getenv
#endif
#endif

#if BX_WITH_CARBON
#include <Carbon/Carbon.h>
#endif

extern "C" {
#include <signal.h>
}

#if BX_GUI_SIGHANDLER
bool bx_gui_sighandler = 0;
#endif

static const char* divider = "========================================================================";

bx_startup_flags_t bx_startup_flags;
bool bx_user_quit;
Bit8u bx_cpu_count;
#if BX_SUPPORT_APIC
Bit32u apic_id_mask; // determinted by XAPIC option
bool simulate_xapic;
#endif

/* typedefs */

#define LOG_THIS genlog->

bx_pc_system_c bx_pc_system;

bx_debug_t bx_dbg;

typedef BX_CPU_C* BX_CPU_C_PTR;

#if BX_SUPPORT_SMP
// multiprocessor simulation, we need an array of cpus
BOCHSAPI BX_CPU_C_PTR* bx_cpu_array = NULL;
#else
// single processor simulation, so there's one of everything
BOCHSAPI BX_CPU_C bx_cpu;
#endif

BOCHSAPI BX_MEM_C bx_mem;

char* bochsrc_filename = NULL;

#if BX_SHOW_IPS
void bx_show_ips_handler(void)
{
    static Bit64u ticks_count = 0;
    static Bit64u counts = 0;

    // amount of system ticks passed from last time the handler was called
    Bit64u ips_count = bx_pc_system.time_ticks() - ticks_count;
    if (ips_count) {
// 注释gui         bx_gui->show_ips((Bit32u)ips_count);
        ticks_count = bx_pc_system.time_ticks();
        counts++;
        if (bx_dbg.print_timestamps) {
            printf("IPS: %u\taverage = %u\t\t(%us)\n",
                (unsigned)ips_count, (unsigned)(ticks_count / counts), (unsigned)counts);
            fflush(stdout);
        }
    }
    return;
}
#endif

void CDECL bx_signal_handler(int signum)
{
    // in a multithreaded environment, a signal such as SIGINT can be sent to all
    // threads.  This function is only intended to handle signals in the
    // simulator thread.  It will simply return if called from any other thread.
    // Otherwise the BX_PANIC() below can be called in multiple threads at
    // once, leading to multiple threads trying to display a dialog box,
    // leading to GUI deadlock.
    if (!SIM->is_sim_thread())
    {
        // info        BX_INFO(("bx_signal_handler: ignored sig %d because it wasn't called from the simulator thread", signum));
        return;
    }
#if BX_GUI_SIGHANDLER
    if (bx_gui_sighandler)
    {
        // GUI signal handler gets first priority, if the mask says it's wanted
        if ((1 << signum) & bx_gui->get_sighandler_mask())
        {
            bx_gui->sighandler(signum);
            return;
        }
    }
#endif

#if BX_SHOW_IPS
    if (signum == SIGALRM)
    {
        bx_show_ips_handler();
#if defined(WIN32)//注释，这里原本是 #if !defined(WIN32)
        if (!SIM->is_wx_selected())
        {
            signal(SIGALRM, bx_signal_handler);
            alarm(1);
        }
#endif
        return;
    }
#endif

#if BX_GUI_SIGHANDLER
    if (bx_gui_sighandler)
    {
        if ((1 << signum) & bx_gui->get_sighandler_mask())
        {
            bx_gui->sighandler(signum);
            return;
        }
    }
#endif

    // panic    BX_PANIC(("SIGNAL %u caught", signum));
}

void init() {
    // 注释，设备    plugin_startup();

    bx_pc_system.initialize(15000000);

    BX_MEM(0)->init_memory(0x0000000002000000, 0x0000000002000000, 0x00020000);

    BX_MEM(0)->load_ROM("D:\mybochs_wu\BIOS-bochs-latest", 0, 0);

#if BX_SUPPORT_SMP == 0
    BX_CPU(0)->initialize();
    BX_CPU(0)->sanity_checks();
//    BX_CPU(0)->register_state();
    BX_INSTR_INITIALIZE(0);
#endif
    // 注释，设备    DEV_init_devices();

    bx_pc_system.Reset(BX_RESET_HARDWARE);
    // 注释gui    bx_gui->init_signal_handlers();
    bx_pc_system.start_timers();
    signal(SIGINT, bx_signal_handler);
}



int main() {
    printf("the func:%s is called......\n", __func__);

    // 初始化
    init();

    // 循环
    BX_CPU(0)->cpu_loop();
    return 0;
}