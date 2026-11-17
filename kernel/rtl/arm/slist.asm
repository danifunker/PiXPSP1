;++
;
; Module Name:
;
;    slist.asm
;
; Abstract:
;
;    The sequenced singly linked lists of NT 5 on ARM (RTL\AMD64\SLIST.ASM):
;    pop, push, flush and push of a chain, as the run-time routines of user
;    mode (Rtlp...) and of the executive (Exp...), whose kernel exports
;    InterlockedPopEntrySList and InterlockedPushEntrySList are. The list
;    head is a quadword: the first entry, and above it the depth of the list
;    (low half) and a sequence that each change increments (high half). The
;    head is read, the change made ready, and the head reloaded exclusively
;    and stored only if it is the same: no other access comes between ldrexd
;    and strexd, and the sequence makes a head that was changed and changed
;    back differ. The memory barriers order an entry before it is in the list
;    and after it is removed.
;
;    A pop reads the successor of the first entry, which another processor
;    may have popped and freed meanwhile: the load at
;    ExpInterlockedPopEntrySListFault may then fault, and the data abort
;    handler resumes the pop at ExpInterlockedPopEntrySListResume when memory
;    management finds the access invalid (KeInvalidAccessAllowed): the head
;    has changed and is read again. ExpInterlockedPopEntrySListEnd ends the
;    range of the pop.
;
;--

#include "ksarm.h"
#include "kxarm.h"

        TEXTAREA

;++
;
; PSINGLE_LIST_ENTRY
; RtlpInterlockedPopEntrySList (
;    IN PSLIST_HEADER ListHead
;    )
;
; Return Value:
;
;    The entry removed, NULL if the list is empty.
;
;--

        EXPORT  ExpInterlockedPopEntrySListResume
        EXPORT  ExpInterlockedPopEntrySListFault
        EXPORT  ExpInterlockedPopEntrySListEnd

        NESTED_ENTRY RtlpInterlockedPopEntrySList
        PROLOG_PUSH {r4-r6, lr}

ExpInterlockedPopEntrySListResume
10      ldrd    r2, r3, [r0]                    ; first entry, depth and sequence
        cbz     r2, %F20                        ; the list is empty

ExpInterlockedPopEntrySListFault
        ldr     r1, [r2]                        ; its successor
        ldrexd  r4, r5, [r0]                    ; reload the head exclusively
        cmp     r4, r2
        it      eq
        cmpeq   r5, r3
        bne     %B10                            ; the head has changed
        sub     r5, r3, #1                      ; depth - 1
        add     r5, r5, #0x10000                ; sequence + 1
        strexd  r6, r1, r5, [r0]                ; the successor is first
        cmp     r6, #0
        bne     %B10
        dmb

ExpInterlockedPopEntrySListEnd
20      mov     r0, r2
        EPILOG_POP {r4-r6, pc}
        NESTED_END RtlpInterlockedPopEntrySList

;++
;
; PSINGLE_LIST_ENTRY
; RtlpInterlockedPushEntrySList (
;    IN PSLIST_HEADER ListHead,
;    IN PSINGLE_LIST_ENTRY ListEntry
;    )
;
; Return Value:
;
;    The previous first entry.
;
;--

        NESTED_ENTRY RtlpInterlockedPushEntrySList
        PROLOG_PUSH {r4-r6, lr}
10      ldrd    r2, r3, [r0]                    ; first entry, depth and sequence
        str     r2, [r1]                        ; it follows the new entry
        dmb
        ldrexd  r4, r5, [r0]                    ; reload the head exclusively
        cmp     r4, r2
        it      eq
        cmpeq   r5, r3
        bne     %B10                            ; the head has changed
        add     r5, r3, #1                      ; depth + 1
        add     r5, r5, #0x10000                ; sequence + 1
        strexd  r6, r1, r5, [r0]                ; the new entry is first
        cmp     r6, #0
        bne     %B10
        mov     r0, r2
        EPILOG_POP {r4-r6, pc}
        NESTED_END RtlpInterlockedPushEntrySList

;++
;
; PSINGLE_LIST_ENTRY
; RtlpInterlockedFlushSList (
;    IN PSLIST_HEADER ListHead
;    )
;
; Routine Description:
;
;    This function removes the entire list: the head becomes empty, of depth
;    zero.
;
; Return Value:
;
;    The first entry of the list removed, NULL if it was empty.
;
;--

        NESTED_ENTRY RtlpInterlockedFlushSList
        PROLOG_PUSH {r4-r6, lr}
10      ldrexd  r2, r3, [r0]                    ; first entry, depth and sequence
        cbz     r2, %F20                        ; the list is empty
        movs    r4, #0                          ; no first entry
        lsr     r5, r3, #16
        add     r5, r5, #1
        lsl     r5, r5, #16                     ; depth 0, sequence + 1
        strexd  r6, r4, r5, [r0]
        cmp     r6, #0
        bne     %B10
        dmb
        mov     r0, r2
        EPILOG_POP {r4-r6, pc}
20      clrex
        movs    r0, #0
        EPILOG_POP {r4-r6, pc}
        NESTED_END RtlpInterlockedFlushSList

;++
;
; PSINGLE_LIST_ENTRY
; InterlockedPushListSList (
;    IN PSLIST_HEADER ListHead,
;    IN PSINGLE_LIST_ENTRY List,
;    IN PSINGLE_LIST_ENTRY ListEnd,
;    IN ULONG Count
;    )
;
; Routine Description:
;
;    This function pushes a chain of Count entries, from List to ListEnd,
;    onto the list.
;
; Return Value:
;
;    The previous first entry.
;
;--

        NESTED_ENTRY InterlockedPushListSList
        PROLOG_PUSH {r4-r8, lr}
10      ldrd    r4, r5, [r0]                    ; first entry, depth and sequence
        str     r4, [r2]                        ; it follows the end of the chain
        dmb
        ldrexd  r6, r7, [r0]                    ; reload the head exclusively
        cmp     r6, r4
        it      eq
        cmpeq   r7, r5
        bne     %B10                            ; the head has changed
        add     r7, r5, r3                      ; depth + Count
        bic     r7, r7, #0xff0000
        bic     r7, r7, #0xff000000             ; (the depth only)
        lsr     r8, r5, #16
        add     r8, r8, #1
        orr     r7, r7, r8, lsl #16             ; sequence + 1
        strexd  r8, r1, r7, [r0]                ; the chain is first
        cmp     r8, #0
        bne     %B10
        mov     r0, r4
        EPILOG_POP {r4-r8, pc}
        NESTED_END InterlockedPushListSList

;
; The names of the executive and the kernel exports.
;

        LEAF_ENTRY ExpInterlockedPopEntrySList
        b       RtlpInterlockedPopEntrySList
        LEAF_END ExpInterlockedPopEntrySList

        LEAF_ENTRY InterlockedPopEntrySList
        b       RtlpInterlockedPopEntrySList
        LEAF_END InterlockedPopEntrySList

        LEAF_ENTRY ExpInterlockedPushEntrySList
        b       RtlpInterlockedPushEntrySList
        LEAF_END ExpInterlockedPushEntrySList

        LEAF_ENTRY InterlockedPushEntrySList
        b       RtlpInterlockedPushEntrySList
        LEAF_END InterlockedPushEntrySList

        LEAF_ENTRY ExpInterlockedFlushSList
        b       RtlpInterlockedFlushSList
        LEAF_END ExpInterlockedFlushSList

        LEAF_ENTRY ExInterlockedFlushSList
        b       RtlpInterlockedFlushSList
        LEAF_END ExInterlockedFlushSList

        LEAF_ENTRY RtlpInterlockedPushListSList
        b       InterlockedPushListSList
        LEAF_END RtlpInterlockedPushListSList

;++
;
; PSINGLE_LIST_ENTRY
; FirstEntrySList (
;    IN const SLIST_HEADER *ListHead
;    )
;
; Routine Description:
;
;    This function returns the first entry of a sequenced singly linked list
;    without removing it (ntdll's RtlFirstEntrySList, as AMD64's): the low
;    word of the head.
;
;--

        LEAF_ENTRY FirstEntrySList
        ldr     r0, [r0]                        ; the first entry
        bx      lr
        LEAF_END FirstEntrySList

;++
;
; LONGLONG
; FASTCALL
; RtlInterlockedCompareExchange64 (
;    IN OUT PLONGLONG Destination,
;    IN PLONGLONG Exchange,
;    IN PLONGLONG Comperand
;    )
;
; Routine Description:
;
;    This function stores the exchange value in the destination if the
;    destination holds the comparand, atomically, and returns what the
;    destination held: the 64-bit compare and exchange of the heap of a
;    32-bit machine (rtl\heaplowf.c; rtl\i386\slist.asm on cmpxchg8b), on
;    ldrexd and strexd, as ke\arm\interlock.asm's ExpInterlockedCompareExchange64.
;
;--

        NESTED_ENTRY RtlInterlockedCompareExchange64
        PROLOG_PUSH {r4-r6, lr}
        mov     r12, r0                         ; destination
        ldrd    r4, r5, [r2]                    ; comperand
        ldrd    r2, r3, [r1]                    ; exchange value
        dmb
10      ldrexd  r0, r1, [r12]                   ; old value
        cmp     r0, r4
        it      eq
        cmpeq   r1, r5
        bne     %F20                            ; not the comperand
        strexd  r6, r2, r3, [r12]
        cmp     r6, #0
        bne     %B10
20      dmb
        EPILOG_POP {r4-r6, pc}
        NESTED_END RtlInterlockedCompareExchange64


        END
