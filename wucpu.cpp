#include "bochs.h"
#include "wucpu.h"


//cpu.cc 33
#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS

#define BX_SYNC_TIME_IF_SINGLE_PROCESSOR(allowed_delta) {                               \
  if (BX_SMP_PROCESSORS == 1) {                                                         \
    Bit32u delta = (Bit32u)(BX_CPU_THIS_PTR icount - BX_CPU_THIS_PTR icount_last_sync); \
    if (delta >= allowed_delta) {                                                       \
      BX_CPU_THIS_PTR sync_icount();                                                    \
      BX_TICKN(delta);                                                                  \
    }                                                                                   \
  }                                                                                     \
}

#else

#define BX_SYNC_TIME_IF_SINGLE_PROCESSOR(allowed_delta) \
  if (BX_SMP_PROCESSORS == 1) BX_TICK1()

#endif

jmp_buf BX_CPU_C::jmp_buf_env; //cpu.cc 52

//cpu.cc 129
void BX_CPU_C::cpu_loop(void)
{
#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS
    volatile Bit8u stack_anchor = 0;

    BX_CPU_THIS_PTR cpuloop_stack_anchor = &stack_anchor;
#endif

#if BX_DEBUGGER
    BX_ASSERT(!bx_dbg.debugger_active);
#endif
#if 0 //注释 时钟第一条指令用不上先注释
    if (setjmp(BX_CPU_THIS_PTR jmp_buf_env)) {
        // can get here only from exception function or VMEXIT
        BX_CPU_THIS_PTR icount++;
        BX_SYNC_TIME_IF_SINGLE_PROCESSOR(0);
#if BX_GDBSTUB
        if (gdbstub_instruction_epilog() || bx_dbg.gdbstub_enabled) return;
#endif
#endif
    }

    // We get here either by a normal function call, or by a longjmp
    // back from an exception() call.  In either case, commit the
    // new EIP/ESP, and set up other environmental fields.  This code
    // mirrors similar code below, after the interrupt() call.
    BX_CPU_THIS_PTR prev_rip = RIP; // commit new EIP
    BX_CPU_THIS_PTR speculative_rsp = false;

#if BX_SUPPORT_CET && BX_SUPPORT_VMX
    if (BX_CPU_THIS_PTR in_vmx_guest) {
        VMCS_CACHE* vm = &BX_CPU_THIS_PTR vmcs;
        if (vm->shadow_stack_prematurely_busy)
            BX_PANIC(("Shadow stack prematurely busy is left set !"));
        vm->shadow_stack_prematurely_busy = false; // for safety
    }
#endif

    while (1) {

        // check on events which occurred for previous instructions (traps)
        // and ones which are asynchronous to the CPU (hardware interrupts)
        if (BX_CPU_THIS_PTR async_event) {
            if (handleAsyncEvent()) {
                // If request to return to caller ASAP.
                return;
            }
        }

        bxICacheEntry_c* entry = getICacheEntry();
        bxInstruction_c* i = entry->i;

#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS
        for (;;) {
            // want to allow changing of the instruction inside instrumentation callback
            BX_INSTR_BEFORE_EXECUTION(BX_CPU_ID, i);
            RIP += i->ilen();
            // when handlers chaining is enabled this single call will execute entire trace
            BX_CPU_CALL_METHOD(i->execute1, (i)); // might iterate repeat instruction

            BX_SYNC_TIME_IF_SINGLE_PROCESSOR(0);

            if (BX_CPU_THIS_PTR async_event) break;

            i = getICacheEntry()->i;
        }
#else // BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS == 0

        bxInstruction_c* last = i + (entry->tlen);

        for (;;) {

            // want to allow changing of the instruction inside instrumentation callback
            BX_INSTR_BEFORE_EXECUTION(BX_CPU_ID, i);
            RIP += i->ilen();
            BX_CPU_CALL_METHOD(i->execute1, (i)); // might iterate repeat instruction
            BX_CPU_THIS_PTR prev_rip = RIP; // commit new RIP
            BX_INSTR_AFTER_EXECUTION(BX_CPU_ID, i);
            BX_CPU_THIS_PTR icount++;

            BX_SYNC_TIME_IF_SINGLE_PROCESSOR(0);

            // note instructions generating exceptions never reach this point
#if BX_GDBSTUB
            if (gdbstub_instruction_epilog()) return;
#endif

            if (BX_CPU_THIS_PTR async_event) break;

            if (++i == last) {
                entry = getICacheEntry();
                i = entry->i;
                last = i + (entry->tlen);
            }
        }
#endif

        // clear stop trace magic indication that probably was set by repeat or branch32/64
        BX_CPU_THIS_PTR async_event &= ~BX_ASYNC_EVENT_STOP_TRACE;

    }  // while (1)
}

