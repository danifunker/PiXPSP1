//++
//
// Module Name:
//
//    forward.s
//
// Abstract:
//
//    The proxy forwarding functions on RISC-V 64: a call is forwarded to the proxy of the base
//    interface, which is kept SUBCLASS_OFFSET bytes past This, in the same method of its vtable with
//    the other arguments untouched.
//
//--

#include "kxriscv64.h"

        .text

        .equ    SUBCLASS_OFFSET, 32

        .macro  DELEGATION_FORWARDER Method
        LEAF_ENTRY NdrProxyForwardingFunction\Method
        ld      a0, SUBCLASS_OFFSET(a0)         // the proxy of the base interface
        ld      t1, 0(a0)                       // its vtable
        ld      t1, \Method * 8(t1)
        jr      t1
        LEAF_END NdrProxyForwardingFunction\Method
        .endm

        .set    Method, 3
        .rept   253
        DELEGATION_FORWARDER %Method
        .set    Method, Method + 1
        .endr
