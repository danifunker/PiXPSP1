//++
//
// Module Name:
//
//    methods.s
//
// Abstract:
//
//    The methods of the vtables of the COM interceptors on RISC-V 64 (forwarder.cpp, interceptor.cpp,
//    stublessclient.cpp), methods 3 to 1023 of each (vtableimpl.h), as arm64\methods.asm has them. The
//    C++ they call has the same names as there. Each method puts its number in t1 and joins the
//    common code of its kind.
//
//    A forwarder calls the same method of another object with the arguments as they are; C++ says which,
//    and the argument registers are kept meanwhile. An interceptor or a stubless client hands its
//    arguments to C++ as one list: a0 - a7 are stored right below those on the stack of the caller. An
//    argument in fa0 - fa7 is not part of the list, as on ARM64 (GAPS.md).
//
//--

#include "kxriscv64.h"

        .text

//
// t1 the method number, a0 "this".
// void *Target(void *This, ULONG iMethod, void **ppNewThis) returns the function to jump to.
//
//      sp + 0    the new "this"
//      sp + 8    the return address
//      sp + 16   a0 - a7
//      sp + 80   fa0 - fa7
//

        .macro  FORWARDER_COMMON Name, Target

        NESTED_ENTRY \Name

        PROLOG_STACK_ALLOC 144
        PROLOG_SAVE_REG ra, 8
        END_PROLOG

        sd      a0, 16(sp)
        sd      a1, 24(sp)
        sd      a2, 32(sp)
        sd      a3, 40(sp)
        sd      a4, 48(sp)
        sd      a5, 56(sp)
        sd      a6, 64(sp)
        sd      a7, 72(sp)
        fsd     fa0, 80(sp)
        fsd     fa1, 88(sp)
        fsd     fa2, 96(sp)
        fsd     fa3, 104(sp)
        fsd     fa4, 112(sp)
        fsd     fa5, 120(sp)
        fsd     fa6, 128(sp)
        fsd     fa7, 136(sp)
        mv      a1, t1                          // the method number
        mv      a2, sp                          // where the new "this" goes
        call    \Target
        mv      t1, a0                          // the function to call
        ld      a0, 0(sp)                       // its "this"
        ld      a1, 24(sp)
        ld      a2, 32(sp)
        ld      a3, 40(sp)
        ld      a4, 48(sp)
        ld      a5, 56(sp)
        ld      a6, 64(sp)
        ld      a7, 72(sp)
        fld     fa0, 80(sp)
        fld     fa1, 88(sp)
        fld     fa2, 96(sp)
        fld     fa3, 104(sp)
        fld     fa4, 112(sp)
        fld     fa5, 120(sp)
        fld     fa6, 128(sp)
        fld     fa7, 136(sp)

        START_EPILOG
        EPILOG_RESTORE_REG ra, 8
        EPILOG_STACK_FREE 144
        WIDE    jalr zero, 0(t1)
        .seh_endepilogue_w

        NESTED_END \Name

        .endm

        FORWARDER_COMMON ForwarderProxyCommon, ForwarderProxyTargetArm
        FORWARDER_COMMON ForwarderStubCommon, ForwarderStubTargetArm

//
// t1 the method number. HRESULT Call(void **pArgs, ULONG iMethod), pArgs[0] "this".
//
//      sp + 8    the return address
//      sp + 16   a0 - a7
//      sp + 80   the stack of the caller
//

        .macro  LIST_COMMON Name, Routine

        NESTED_ENTRY \Name

        PROLOG_STACK_ALLOC 80
        PROLOG_SAVE_REG ra, 8
        END_PROLOG

        sd      a0, 16(sp)
        sd      a1, 24(sp)
        sd      a2, 32(sp)
        sd      a3, 40(sp)
        sd      a4, 48(sp)
        sd      a5, 56(sp)
        sd      a6, 64(sp)
        sd      a7, 72(sp)
        addi    a0, sp, 16                      // the argument list
        mv      a1, t1                          // the method number
        call    \Routine

        START_EPILOG
        EPILOG_RESTORE_REG ra, 8
        EPILOG_STACK_FREE 80
        EPILOG_RETURN

        NESTED_END \Name

        .endm

        LIST_COMMON InterceptorCommon, InterceptorCallArm64
        LIST_COMMON StublessClientCommon, StublessClientCallArm64

        .macro  METHOD Prefix, Method, Common
        LEAF_ENTRY \Prefix\Method
        li      t1, \Method
        j       \Common
        LEAF_END \Prefix\Method
        .endm

        .macro  METHODS Prefix, Common
        .set    Method, 3
        .rept   1021
        METHOD  \Prefix, %Method, \Common
        .set    Method, Method + 1
        .endr
        .endm

        METHODS __ForwarderProxy_meth, ForwarderProxyCommon
        METHODS __ForwarderStub_meth, ForwarderStubCommon
        METHODS __Interceptor_meth, InterceptorCommon
        METHODS __StublessClient_meth, StublessClientCommon
