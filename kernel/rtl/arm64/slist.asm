;++
;
; Module Name:
;
;    slist.asm
;
; Abstract:
;
;    This module implements the functions of the interlocked sequenced
;    singly linked list (the ARM64 analog of rtl\amd64\slist.asm, whose list
;    header this is: one quadword with the depth of the list in its bits 0 to
;    15, a sequence number in bits 16 to 24, and the address of the first
;    entry, which is aligned on 16 bytes, shifted left by 21 in bits 25 to
;    63).
;
;    The header is changed by a load and a store exclusive of the quadword,
;    which stores only when the header is still the one the new value was
;    computed from.
;
;    The high order bits of the address of an entry that the header does not
;    hold are zero for user mode addresses and one for system addresses.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

#define SLIST_ADDRESS 0xfffffffffe000000
#define SLIST_SEQUENCE_DEPTH 0x1ffffff
#define SLIST_SEQUENCE 0x1ff0000
#define SLIST_DEPTH 0xffff
#define SLIST_SHIFT 21

;
; Extract the address of the first entry of a list (Reg holds the header and
; receives the address; zero stays zero).
;

        MACRO
        SLIST_FIRST $Reg, $Label
        ands    $Reg, $Reg, #SLIST_ADDRESS      ; isolate packed address

#if defined(NTOS_KERNEL_RUNTIME)

        beq     $Label                          ; list is empty
        orr     $Reg, $Reg, #0x1fffff           ; sign-extend resultant address
$Label

#endif

        ror     $Reg, $Reg, #SLIST_SHIFT        ; extract entry address
        MEND

        TEXTAREA

;++
;
; PSINGLE_LIST_ENTRY
; FirstEntrySList (
;     IN PSLIST_HEADER SListHead
;     )
;
; Routine Description:
;
;    This function returns the address of the first entry in the SLIST or
;    NULL.
;
;--

        LEAF_ENTRY FirstEntrySList
        ldr     x0, [x0]                        ; address, sequence, and depth
        SLIST_FIRST x0, FirstEntrySListEmpty
        ret
        LEAF_END FirstEntrySList

;++
;
; PSINGLE_LIST_ENTRY
; RtlpInterlockedPopEntrySList (
;     IN PSINGLE_LIST_ENTRY ListHead
;     )
;
; Routine Description:
;
;    This function removes an entry from the front of a sequenced singly
;    linked list so that access to the list is synchronized in an MP system.
;    If there are no entries in the list, then a value of NULL is returned.
;    Otherwise, the address of the entry that is removed is returned as the
;    function value.
;
; Arguments:
;
;    ListHead (x0) - Supplies a pointer to the sequenced listhead from
;       which an entry is to be removed.
;
; Return Value:
;
;    The address of the entry removed from the list, or NULL if the list is
;    empty.
;
;--

        LEAF_ENTRY RtlpInterlockedPopEntrySList
        ALTERNATE_ENTRY ExpInterlockedPopEntrySList

;
; N.B. The following code is the continuation address should a fault occur
;      in the rare case described below.
;

        ALTERNATE_ENTRY ExpInterlockedPopEntrySListResume
        ldr     x8, [x0]                        ; address, sequence, and depth
        mov     x9, x8
        ands    x9, x9, #SLIST_ADDRESS          ; isolate packed address
        beq     PopEmpty                        ; list is empty

#if defined(NTOS_KERNEL_RUNTIME)

        orr     x9, x9, #0x1fffff               ; sign-extend resultant address

#endif

        ror     x9, x9, #SLIST_SHIFT            ; extract first entry address

;
; N.B. It is possible for the following instruction to fault in the rare
;      case where the first entry in the list is allocated on another
;      processor and free between the time the free pointer is read above
;      and the following instruction. When this happens, the access fault
;      code continues execution at the resume address above, and the entire
;      operation is retried.
;

        ALTERNATE_ENTRY ExpInterlockedPopEntrySListFault
        ldr     x10, [x9]                       ; address of successor entry
        lsl     x10, x10, #SLIST_SHIFT          ; shift address into position
        sub     x11, x8, #1                     ; adjust depth but not sequence
        and     x11, x11, #SLIST_SEQUENCE_DEPTH ; isolate sequence and depth
        orr     x10, x10, x11                   ; merge address, sequence, and depth
        ALTERNATE_ENTRY ExpInterlockedPopEntrySListEnd
PopStore
        ldxr    x12, [x0]                       ; compare and exchange
        cmp     x12, x8
        bne     PopChanged
        stxr    w13, x10, [x0]
        cbnz    w13, PopStore
        dmb     ish
        mov     x0, x9                          ; address of the entry removed
        ret

PopChanged
        clrex
        b       ExpInterlockedPopEntrySListResume

PopEmpty
        mov     x0, #0
        ret
        LEAF_END RtlpInterlockedPopEntrySList

;++
;
; PSINGLE_LIST_ENTRY
; RtlpInterlockedPushEntrySList (
;     IN PSINGLE_LIST_ENTRY ListHead,
;     IN PSINGLE_LIST_ENTRY ListEntry
;     )
;
; Routine Description:
;
;    This function inserts an entry at the head of a sequenced singly linked
;    list so that access to the list is synchronized in an MP system.
;
; Arguments:
;
;    ListHead (x0) - Supplies a pointer to the sequenced listhead into which
;       an entry is to be inserted.
;
;    ListEntry (x1) - Supplies a pointer to the entry to be inserted at the
;       head of the list.
;
; Return Value:
;
;    Previous contents of list head. NULL implies list went from empty to not
;    empty.
;
;--

        LEAF_ENTRY RtlpInterlockedPushEntrySList
        ALTERNATE_ENTRY ExpInterlockedPushEntrySList
        lsl     x9, x1, #SLIST_SHIFT            ; shift address into position
PushRetry
        ldr     x8, [x0]                        ; address, sequence, and depth
        mov     x10, x8
        SLIST_FIRST x10, PushEmpty              ; previous first entry
        str     x10, [x1]                       ; set next entry to previous first
        add     x11, x8, #1                     ; increment depth
        add     x11, x11, #0x10, lsl #12        ; and sequence
        and     x11, x11, #SLIST_SEQUENCE_DEPTH ; isolate sequence and depth
        orr     x11, x11, x9                    ; merge address, sequence, and depth
PushStore
        ldxr    x12, [x0]                       ; compare and exchange
        cmp     x12, x8
        bne     PushChanged
        stxr    w13, x11, [x0]
        cbnz    w13, PushStore
        dmb     ish
        mov     x0, x10                         ; previous first entry
        ret

PushChanged
        clrex
        b       PushRetry
        LEAF_END RtlpInterlockedPushEntrySList

;++
;
; PSINGLE_LIST_ENTRY
; RtlpInterlockedFlushSList (
;     IN PSINGLE_LIST_ENTRY ListHead
;     )
;
; Routine Description:
;
;    This function removes the entire list from a sequenced singly
;    linked list so that access to the list is synchronized in an MP system.
;    If there are no entries in the list, then a value of NULL is returned.
;    Otherwise, the address of the entry at the top of the list is removed
;    and returned as the function value and the list header is set to point
;    to NULL.
;
; Arguments:
;
;    ListHead (x0) - Supplies a pointer to the sequenced listhead from
;       which the list is to be flushed.
;
; Return Value:
;
;    The address of the entire current list, or NULL if the list is
;    empty.
;
;--

        LEAF_ENTRY RtlpInterlockedFlushSList
        ALTERNATE_ENTRY ExpInterlockedFlushSList
FlushRetry
        ldr     x8, [x0]                        ; address, sequence, and depth
        mov     x9, x8
        ands    x9, x9, #SLIST_ADDRESS          ; isolate packed address
        beq     FlushEmpty                      ; list is empty

#if defined(NTOS_KERNEL_RUNTIME)

        orr     x9, x9, #0x1fffff               ; sign-extend resultant address

#endif

        ror     x9, x9, #SLIST_SHIFT            ; extract first entry address
        and     x10, x8, #SLIST_SEQUENCE        ; isolate sequence number
FlushStore
        ldxr    x12, [x0]                       ; compare and exchange
        cmp     x12, x8
        bne     FlushChanged
        stxr    w13, x10, [x0]
        cbnz    w13, FlushStore
        dmb     ish
        mov     x0, x9                          ; address of first entry
        ret

FlushChanged
        clrex
        b       FlushRetry

FlushEmpty
        mov     x0, #0
        ret
        LEAF_END RtlpInterlockedFlushSList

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
;    This function pushes the specified singly linked list onto the front of
;    a sequenced list.
;
; Arguments:
;
;    ListHead (x0) - Supplies a pointer to the sequenced listhead into which
;       the specified list is inserted.
;
;    List (x1) - Supplies a pointer to the first entry in the list to be
;       pushed onto the front of the specified sequenced list.
;
;    ListEnd (x2) - Supplies a pointer to the last entry in the list to be
;       pushed onto the front of the specified sequence list.
;
;    Count (w3) - Supplies the number of entries in the list.
;
; Return Value:
;
;    Previous contents of list head. NULL implies list went from empty to not
;    empty.
;
;--

        LEAF_ENTRY InterlockedPushListSList
        lsl     x9, x1, #SLIST_SHIFT            ; shift first address into position
PushListRetry
        ldr     x8, [x0]                        ; address, sequence, and depth
        mov     x10, x8
        SLIST_FIRST x10, PushListEmpty          ; previous first entry
        str     x10, [x2]                       ; link old first to last in list
        add     w11, w8, w3                     ; add length of list to depth
        and     x11, x11, #SLIST_DEPTH          ; wrap depth if overflow
        add     x14, x8, #0x10, lsl #12         ; increment sequence
        and     x14, x14, #SLIST_SEQUENCE       ; wrap sequence if overflow
        orr     x11, x11, x14                   ; merge address, sequence, and depth
        orr     x11, x11, x9
PushListStore
        ldxr    x12, [x0]                       ; compare and exchange
        cmp     x12, x8
        bne     PushListChanged
        stxr    w13, x11, [x0]
        cbnz    w13, PushListStore
        dmb     ish
        mov     x0, x10                         ; previous first entry
        ret

PushListChanged
        clrex
        b       PushListRetry
        LEAF_END InterlockedPushListSList

        END
