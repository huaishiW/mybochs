#include "bochs.h"
#include "wucpu.h"
#include "pc_system.h" //现在由于没有#include "iodev/iodev.h"所以直接引用pc_system
#include "memory-bochs.h" //现在由于没有#include "iodev/iodev.h"所以直接引用memory-bochs

bx_pc_system_c bx_pc_system;

bool bx_user_quit;
Bit8u bx_cpu_count;
#if BX_SUPPORT_APIC
Bit32u apic_id_mask; // determinted by XAPIC option
bool simulate_xapic;
#endif

#if BX_SUPPORT_SMP
// multiprocessor simulation, we need an array of cpus
BOCHSAPI BX_CPU_C_PTR* bx_cpu_array = NULL;
#else
// single processor simulation, so there's one of everything
BOCHSAPI BX_CPU_C bx_cpu;
#endif

BOCHSAPI BX_MEM_C bx_mem;


void init() {

}



int main() {
	init(); //全部的初始化

	BX_CPU(0)->cpu_loop();//cpu循环

}