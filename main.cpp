#include "bochs.h"
#include "wucpu.h"
#include "pc_system.h" //现在由于没有#include "iodev/iodev.h"所以直接引用pc_system

bx_pc_system_c bx_pc_system;


#if BX_SUPPORT_SMP
// multiprocessor simulation, we need an array of cpus
BOCHSAPI BX_CPU_C_PTR* bx_cpu_array = NULL;
#else
// single processor simulation, so there's one of everything
BOCHSAPI BX_CPU_C bx_cpu;
#endif



void init() {

}



int main() {
	init(); //全部的初始化

	BX_CPU(0)->cpu_loop();//cpu循环

}