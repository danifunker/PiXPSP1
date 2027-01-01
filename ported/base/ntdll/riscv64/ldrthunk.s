//
// Module Name:
//
//    ldrthunk.s
//
// Abstract:
//
//    The thunk of the loader's initialization APC (ntdll\amd64\ldrthunk.asm).
//

#include "kxriscv64.h"

//
// VOID
// LdrInitializeThunk (
//    IN PVOID NormalContext,
//    IN PVOID SystemArgument1,
//    IN PVOID SystemArgument2
//    )
//
// The first code a thread executes in user mode, as an APC routine: the user
// APC dispatcher calls it with the thread's context frame at the stack
// pointer (rtl\riscv64\trampoln.s), and it hands that frame to the loader's
// initialization in place of the APC's context argument.
//

        LEAF_ENTRY LdrInitializeThunk
        mv      a0, sp                          // context record
        tail    LdrpInitialize
        LEAF_END LdrInitializeThunk

//
// The three names Service Pack 3 gives the ways into the kernel of its system
// call stubs, which are x86 code. Here there is one way, and every stub has
// it itself. The names do the same as there: the service whose number is in
// t0, with the arguments where the caller of the stub has put them.
//

        LEAF_ENTRY KiFastSystemCall
        ecall
        ALTERNATE_ENTRY KiFastSystemCallRet
        ret
        LEAF_END KiFastSystemCall

        LEAF_ENTRY KiIntSystemCall
        ecall
        ret
        LEAF_END KiIntSystemCall
