//
// slist.s: the interlocked sequenced singly linked list (rtl\arm64\slist.asm,
// whose list header this is): one quadword with the depth of the list in bits
// 0 to 15, a sequence number in bits 16 to 24, and bits 4 to 42 of the
// address of the first entry, which is aligned on 16 bytes, in bits 25 to 63.
//
// An address of Sv39 is 39 bits with the last of them repeated above it, in
// user mode and in kernel mode, so the bits the header has no room for are
// bit 42 again: an arithmetic shift brings them back, and zero stays zero.
//
// The header is changed by lr.d and sc.d, which store only when it is still
// what the new value was computed from. Nothing but the comparison is between
// the two, as the architecture wants it for the pair to succeed in the end.
// sc.d.rl has the links that were written in memory before the header, and the
// fence after it makes the function a full barrier.
//

#include "ksriscv64.h"
#include "kxriscv64.h"

#define SLIST_ADDRESS_BIT 25            // where the address begins in the header
#define SLIST_ENTRY_BIT 4               // the alignment of an entry

        .macro  SLIST_FIRST Address, Header
        srai    \Address, \Header, SLIST_ADDRESS_BIT
        slli    \Address, \Address, SLIST_ENTRY_BIT
        .endm

//
// Store New in the header at a0 if it still holds Old, else go to Retry.
//

        .macro  SLIST_EXCHANGE New, Old, Retry
.Lstore\@:
        lr.d    t5, (a0)
        bne     t5, \Old, \Retry
        sc.d.rl t6, \New, (a0)
        bnez    t6, .Lstore\@
        fence   rw, rw
        .endm

//
// PSINGLE_LIST_ENTRY FirstEntrySList (IN PSLIST_HEADER SListHead);
//

        LEAF_ENTRY FirstEntrySList
        ld      a0, (a0)
        SLIST_FIRST a0, a0
        ret
        LEAF_END FirstEntrySList

//
// PSINGLE_LIST_ENTRY RtlpInterlockedPopEntrySList (IN PSLIST_HEADER ListHead);
//
//    Returns the entry removed, or NULL if the list is empty.
//
// N.B. The load at ExpInterlockedPopEntrySListFault may fault: another
//      processor can take the first entry and free its memory after the header
//      was read. The access fault code then continues at the resume address,
//      and the operation is done again.
//

        LEAF_ENTRY RtlpInterlockedPopEntrySList
        ALTERNATE_ENTRY ExpInterlockedPopEntrySList
        ALTERNATE_ENTRY ExpInterlockedPopEntrySListResume
        ld      t0, (a0)                        // address, sequence and depth
        SLIST_FIRST t1, t0
        beqz    t1, PopEmpty
        ALTERNATE_ENTRY ExpInterlockedPopEntrySListFault
        ld      t2, (t1)                        // the entry after it
        slli    t2, t2, SLIST_ADDRESS_BIT - SLIST_ENTRY_BIT
        addi    t3, t0, -1                      // the depth is one less, the sequence stays
        slli    t3, t3, 64 - SLIST_ADDRESS_BIT
        srli    t3, t3, 64 - SLIST_ADDRESS_BIT
        or      t2, t2, t3
        ALTERNATE_ENTRY ExpInterlockedPopEntrySListEnd
        SLIST_EXCHANGE t2, t0, ExpInterlockedPopEntrySListResume
        mv      a0, t1
        ret

PopEmpty:
        li      a0, 0
        ret
        LEAF_END RtlpInterlockedPopEntrySList

//
// PSINGLE_LIST_ENTRY RtlpInterlockedPushEntrySList (
//     IN PSLIST_HEADER ListHead, IN PSINGLE_LIST_ENTRY ListEntry);
//
//    Returns the entry that was the first, or NULL if the list was empty.
//

        LEAF_ENTRY RtlpInterlockedPushEntrySList
        ALTERNATE_ENTRY ExpInterlockedPushEntrySList
        slli    t4, a1, SLIST_ADDRESS_BIT - SLIST_ENTRY_BIT
        li      t2, 0x10001                     // one in the sequence and in the depth
PushRetry:
        ld      t0, (a0)                        // address, sequence and depth
        SLIST_FIRST t1, t0
        sd      t1, (a1)                        // the old first follows the new
        add     t3, t0, t2
        slli    t3, t3, 64 - SLIST_ADDRESS_BIT
        srli    t3, t3, 64 - SLIST_ADDRESS_BIT
        or      t3, t3, t4
        SLIST_EXCHANGE t3, t0, PushRetry
        mv      a0, t1
        ret
        LEAF_END RtlpInterlockedPushEntrySList

//
// PSINGLE_LIST_ENTRY RtlpInterlockedFlushSList (IN PSLIST_HEADER ListHead);
//
//    Empties the list and returns its first entry, or NULL if it was empty.
//

        LEAF_ENTRY RtlpInterlockedFlushSList
        ALTERNATE_ENTRY ExpInterlockedFlushSList
        li      t3, 0x1ff0000                   // the sequence number, which stays
FlushRetry:
        ld      t0, (a0)
        SLIST_FIRST t1, t0
        beqz    t1, FlushEmpty
        and     t2, t0, t3
        SLIST_EXCHANGE t2, t0, FlushRetry
        mv      a0, t1
        ret

FlushEmpty:
        li      a0, 0
        ret
        LEAF_END RtlpInterlockedFlushSList

//
// PSINGLE_LIST_ENTRY InterlockedPushListSList (
//    IN PSLIST_HEADER ListHead, IN PSINGLE_LIST_ENTRY List,
//    IN PSINGLE_LIST_ENTRY ListEnd, IN ULONG Count);
//
//    Puts the Count entries from List to ListEnd before the first entry.
//    Returns the entry that was the first, or NULL if the list was empty.
//

        LEAF_ENTRY InterlockedPushListSList
        slli    t4, a1, SLIST_ADDRESS_BIT - SLIST_ENTRY_BIT
        li      a4, 0x10000                     // one in the sequence
        li      a5, 0x1ff0000
PushListRetry:
        ld      t0, (a0)
        SLIST_FIRST t1, t0
        sd      t1, (a2)                        // the old first follows the last of the new
        add     t2, t0, a3                      // the depth, which wraps in its 16 bits
        slli    t2, t2, 48
        srli    t2, t2, 48
        add     t3, t0, a4                      // the sequence, in its nine
        and     t3, t3, a5
        or      t2, t2, t3
        or      t2, t2, t4
        SLIST_EXCHANGE t2, t0, PushListRetry
        mv      a0, t1
        ret
        LEAF_END InterlockedPushListSList
