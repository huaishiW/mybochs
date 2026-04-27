#pragma once

#include <setjmp.h>

#include "decoder.h"
#include "instrument.h"
#include "instr.h"
#include "tlb.h"
#include "icache.h"

class BX_CPU_C;
class BX_MEM_C;
class bxInstruction_c;
class bx_local_apic_c;
class AMX;

#if BX_USE_CPU_SMF == 0
// normal member functions.  This can ONLY be used within BX_CPU_C classes.
// Anyone on the outside should use the BX_CPU macro (defined in bochs.h)
// instead.
#  define BX_CPU_THIS_PTR  this->
#  define BX_CPU_THIS      this
#  define BX_SMF
// with normal member functions, calling a member fn pointer looks like
// object->*(fnptr)(arg, ...);
// Since this is different from when SMF=1, encapsulate it in a macro.
#  define BX_CPU_CALL_METHOD(func, args) \
            (this->*((BxExecutePtr_tR) (func))) args
#  define BX_CPU_CALL_REP_ITERATION(func, args) \
            (this->*((BxRepIterationPtr_tR) (func))) args
#else
// static member functions.  With SMF, there is only one CPU by definition.
#  define BX_CPU_THIS_PTR  BX_CPU(0)->
#  define BX_CPU_THIS      BX_CPU(0)
#  define BX_SMF           static
#  define BX_CPU_CALL_METHOD(func, args) \
            ((BxExecutePtr_tR) (func)) args
#  define BX_CPU_CALL_REP_ITERATION(func, args) \
            ((BxRepIterationPtr_tR) (func)) args
#endif

#if BX_SUPPORT_SMP
// multiprocessor simulation, we need an array of cpus and memories
BOCHSAPI extern BX_CPU_C** bx_cpu_array;
#else
// single processor simulation, so there's one of everything
BOCHSAPI extern BX_CPU_C   bx_cpu;
#endif

#ifdef BX_BIG_ENDIAN
typedef struct {
    union {
        struct {
            Bit32u dword_filler;
            Bit16u  word_filler;
            union {
                Bit16u rx;
                struct {
                    Bit8u rh;
                    Bit8u rl;
                } byte;
            };
        } word;
        Bit64u rrx;
        struct {
            Bit32u hrx;  // hi 32 bits
            Bit32u erx;  // lo 32 bits
        } dword;
    };
} bx_gen_reg_t;
#else
typedef struct {
    union {
        struct {
            union {
                Bit16u rx;
                struct {
                    Bit8u rl;
                    Bit8u rh;
                } byte;
            };
            Bit16u  word_filler;
            Bit32u dword_filler;
        } word;
        Bit64u rrx;
        struct {
            Bit32u erx;  // lo 32 bits
            Bit32u hrx;  // hi 32 bits
        } dword;
    };
} bx_gen_reg_t;

#endif

#if BX_SUPPORT_X86_64

// accesss to 64 bit general registers
#define RAX (BX_CPU_THIS_PTR gen_reg[0].rrx)
#define RCX (BX_CPU_THIS_PTR gen_reg[1].rrx)
#define RDX (BX_CPU_THIS_PTR gen_reg[2].rrx)
#define RBX (BX_CPU_THIS_PTR gen_reg[3].rrx)
#define RSP (BX_CPU_THIS_PTR gen_reg[4].rrx)
#define RBP (BX_CPU_THIS_PTR gen_reg[5].rrx)
#define RSI (BX_CPU_THIS_PTR gen_reg[6].rrx)
#define RDI (BX_CPU_THIS_PTR gen_reg[7].rrx)
#define R8  (BX_CPU_THIS_PTR gen_reg[8].rrx)
#define R9  (BX_CPU_THIS_PTR gen_reg[9].rrx)
#define R10 (BX_CPU_THIS_PTR gen_reg[10].rrx)
#define R11 (BX_CPU_THIS_PTR gen_reg[11].rrx)
#define R12 (BX_CPU_THIS_PTR gen_reg[12].rrx)
#define R13 (BX_CPU_THIS_PTR gen_reg[13].rrx)
#define R14 (BX_CPU_THIS_PTR gen_reg[14].rrx)
#define R15 (BX_CPU_THIS_PTR gen_reg[15].rrx)

// access to 64 bit instruction pointer
#define RIP (BX_CPU_THIS_PTR gen_reg[BX_64BIT_REG_RIP].rrx)

#define SSP (BX_CPU_THIS_PTR gen_reg[BX_64BIT_REG_SSP].rrx)

#define TMP64 (BX_CPU_THIS_PTR gen_reg[BX_TMP_REGISTER].rrx)

// access to 64 bit MSR registers
#define MSR_FSBASE  (BX_CPU_THIS_PTR sregs[BX_SEG_REG_FS].cache.u.segment.base)
#define MSR_GSBASE  (BX_CPU_THIS_PTR sregs[BX_SEG_REG_GS].cache.u.segment.base)

#else // simplify merge between 32-bit and 64-bit mode

#define RAX EAX
#define RCX ECX
#define RDX EDX
#define RBX EBX
#define RSP ESP
#define RBP EBP
#define RSI ESI
#define RDI EDI
#define RIP EIP

#endif // BX_SUPPORT_X86_64 == 0

class BOCHSAPI BX_CPU_C {
public:

    bx_address prev_rip;
    bx_address prev_rsp;

    bx_gen_reg_t gen_reg[BX_GENERAL_REGISTERS + 4]; //930

    bool    speculative_rsp;
    Bit64u icount; //cpu.h 955
    Bit64u icount_last_sync;

    Bit32u  pending_event;
    Bit32u  event_mask;
    Bit32u  async_event; // keep 32-bit because of BX_ASYNC_EVENT_STOP_TRACE

    // 对于例外情况 for exceptions
    static jmp_buf jmp_buf_env;  //cpu.h 1252
    unsigned last_exception_type;

#if BX_SUPPORT_HANDLERS_CHAINING_SPEEDUPS //cpu.h 1255
    const volatile Bit8u* cpuloop_stack_anchor = NULL;
#endif

    // Boundaries of current code page, based on EIP
    bx_address eipPageBias;
    Bit32u     eipPageWindowSize;
    const Bit8u* eipFetchPtr;
    bx_phy_address pAddrFetchPage; // Guest physical address of current instruction page

    // Boundaries of current stack page, based on ESP
    bx_address espPageBias;        // Linear address of current stack page
    Bit32u     espPageWindowSize;
    const Bit8u* espHostPtr;
    bx_phy_address pAddrStackPage; // Guest physical address of current stack page

    // An instruction cache.  Each entry should be exactly 32 bytes, and
    // this structure should be aligned on a 32-byte boundary to be friendly
    // with the host cache lines.
    bxICache_c iCache BX_CPP_AlignN(32);
    Bit32u fetchModeMask;

    //接下来是某些辅助功能 now for some ancillary functions...
    void cpu_loop(void);  // cpu.h 4476

    BX_SMF BX_CPP_INLINE Bit64u get_icount(void) { return BX_CPU_THIS_PTR icount; }
    BX_SMF BX_CPP_INLINE void sync_icount(void) { BX_CPU_THIS_PTR icount_last_sync = BX_CPU_THIS_PTR icount; }
    BX_SMF BX_CPP_INLINE Bit64u get_icount_last_sync(void) { return BX_CPU_THIS_PTR icount_last_sync; }

    BX_SMF BX_CPP_INLINE bx_address get_instruction_pointer(void);

    BX_SMF BX_CPP_INLINE Bit32u get_eip(void) { return (BX_CPU_THIS_PTR gen_reg[BX_32BIT_REG_EIP].dword.erx); }
    BX_SMF BX_CPP_INLINE Bit16u get_ip(void) { return (BX_CPU_THIS_PTR gen_reg[BX_16BIT_REG_IP].word.rx); }
#if BX_SUPPORT_X86_64
    BX_SMF BX_CPP_INLINE Bit64u get_rip(void) { return (BX_CPU_THIS_PTR gen_reg[BX_64BIT_REG_RIP].rrx); }
#endif

    BX_SMF bxICacheEntry_c* serveICacheMiss(Bit32u eipBiased, bx_phy_address pAddr);
    BX_SMF bxICacheEntry_c* getICacheEntry(void);
    BX_SMF bool mergeTraces(bxICacheEntry_c* entry, bxInstruction_c* i, bx_phy_address pAddr);

    BX_SMF void prefetch(void);
    BX_SMF void updateFetchModeMask(void);
    BX_SMF BX_CPP_INLINE void invalidate_prefetch_q(void)
    {
        BX_CPU_THIS_PTR eipPageWindowSize = 0;
    }

    BX_SMF BX_CPP_INLINE void invalidate_stack_cache(void)
    {
        BX_CPU_THIS_PTR espPageWindowSize = 0;
    }
};