#include "config.h"
#include "pc_system.h" //现在由于没有#include "iodev/iodev.h"所以直接引用pc_system

void   initialize(Bit32u ips) {

}

// constructor
bx_pc_system_c::bx_pc_system_c()
{
	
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
