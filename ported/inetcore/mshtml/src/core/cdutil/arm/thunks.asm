;++
;
; Module Name:
;
;    thunks.asm
;
; Abstract:
;
;    The tearoff thunks of Trident for ARM (tearoff.cxx), as amd64\thunks.asm has them: method N
;    of a torn-off interface is a call of TearoffThunkN with the TEAROFF_THUNK as "this" (r0); the
;    thunk records N in the thunk (n), puts the object the thunk delegates to in r0 and jumps to
;    entry N of that object's array of pointers to member functions (single inheritance: a code
;    address each), the other arguments (r1 to r3, the stack) and lr as the caller left them.
;    Methods 3 to 15 take the second object and its array when bit N of dwMask is set, the
;    others always the first.
;
;    The callee finds the thunk by _GetTearoff (GET_TEAROFF_THUNK of tearoff.hxx,
;    CONTEXTTHUNK_SETCONTEXT of wintoff.hxx). x86 passes it in eax and AMD64 in r11, a scratch
;    register the callee must read before anything else uses it. On ARM the scratch register
;    is r12, which the code the compiler puts at the head of a function (a stack probe, an
;    address of its own) may use before the read; so the thunk leaves it in the thread's
;    environment block instead, in NtTib.ArbitraryUserPointer (TEB + 0x14), which nothing
;    else of the thread writes between the jump and the read (the loader uses it only around
;    the mapping of an image). It is the same contract as x86's: read at once, valid until
;    the next tearoff call of the thread.
;
;--

#include "ksarm.h"
#include "kxarm.h"

offsetof_pvObject1      EQU 12
offsetof_apfnObject1    EQU 16
offsetof_pvObject2      EQU 20
offsetof_apfnObject2    EQU 24
offsetof_mask           EQU 28
offsetof_n              EQU 32
TebArbitraryUserPointer EQU 0x14

        TEXTAREA

;
; void * _GetTearoff(void): the thunk of the tearoff call being handled.
;

        LEAF_ENTRY _GetTearoff

        mrc     p15, 0, r0, c13, c0, 2          ; the TEB
        ldr     r0, [r0, #TebArbitraryUserPointer]
        bx      lr

        LEAF_END _GetTearoff

;
; Methods 3 to 15: the object of dwMask.
;

        MACRO
        COMPARE_THUNK $Number

        LEAF_ENTRY TearoffThunk$Number

        mrc     p15, 0, r12, c13, c0, 2         ; the TEB
        str     r0, [r12, #TebArbitraryUserPointer] ; the thunk, for _GetTearoff
        mov     r12, #$Number
        str     r12, [r0, #offsetof_n]          ; the index of the method called
        ldr     r12, [r0, #offsetof_mask]
        tst     r12, #(1 << $Number)
        bne     %F1
        ldr     r12, [r0, #offsetof_apfnObject1] ; the first object's functions
        ldr     r0, [r0, #offsetof_pvObject1]   ; and "this"
        ldr     pc, [r12, #($Number * 4)]
1       ldr     r12, [r0, #offsetof_apfnObject2] ; the second object's functions
        ldr     r0, [r0, #offsetof_pvObject2]   ; and "this"
        ldr     pc, [r12, #($Number * 4)]

        LEAF_END TearoffThunk$Number

        MEND

;
; Methods 16 to 199: the first object.
;

        MACRO
        SIMPLE_THUNK $Number

        LEAF_ENTRY TearoffThunk$Number

        mrc     p15, 0, r12, c13, c0, 2         ; the TEB
        str     r0, [r12, #TebArbitraryUserPointer] ; the thunk, for _GetTearoff
        mov     r12, #$Number
        str     r12, [r0, #offsetof_n]          ; the index of the method called
        ldr     r12, [r0, #offsetof_apfnObject1] ; the object's functions
        ldr     r0, [r0, #offsetof_pvObject1]   ; and "this"
        ldr     pc, [r12, #($Number * 4)]

        LEAF_END TearoffThunk$Number

        MEND

        COMPARE_THUNK 3
        COMPARE_THUNK 4
        COMPARE_THUNK 5
        COMPARE_THUNK 6
        COMPARE_THUNK 7
        COMPARE_THUNK 8
        COMPARE_THUNK 9
        COMPARE_THUNK 10
        COMPARE_THUNK 11
        COMPARE_THUNK 12
        COMPARE_THUNK 13
        COMPARE_THUNK 14
        COMPARE_THUNK 15

        SIMPLE_THUNK 16
        SIMPLE_THUNK 17
        SIMPLE_THUNK 18
        SIMPLE_THUNK 19
        SIMPLE_THUNK 20
        SIMPLE_THUNK 21
        SIMPLE_THUNK 22
        SIMPLE_THUNK 23
        SIMPLE_THUNK 24
        SIMPLE_THUNK 25
        SIMPLE_THUNK 26
        SIMPLE_THUNK 27
        SIMPLE_THUNK 28
        SIMPLE_THUNK 29
        SIMPLE_THUNK 30
        SIMPLE_THUNK 31
        SIMPLE_THUNK 32
        SIMPLE_THUNK 33
        SIMPLE_THUNK 34
        SIMPLE_THUNK 35
        SIMPLE_THUNK 36
        SIMPLE_THUNK 37
        SIMPLE_THUNK 38
        SIMPLE_THUNK 39
        SIMPLE_THUNK 40
        SIMPLE_THUNK 41
        SIMPLE_THUNK 42
        SIMPLE_THUNK 43
        SIMPLE_THUNK 44
        SIMPLE_THUNK 45
        SIMPLE_THUNK 46
        SIMPLE_THUNK 47
        SIMPLE_THUNK 48
        SIMPLE_THUNK 49
        SIMPLE_THUNK 50
        SIMPLE_THUNK 51
        SIMPLE_THUNK 52
        SIMPLE_THUNK 53
        SIMPLE_THUNK 54
        SIMPLE_THUNK 55
        SIMPLE_THUNK 56
        SIMPLE_THUNK 57
        SIMPLE_THUNK 58
        SIMPLE_THUNK 59
        SIMPLE_THUNK 60
        SIMPLE_THUNK 61
        SIMPLE_THUNK 62
        SIMPLE_THUNK 63
        SIMPLE_THUNK 64
        SIMPLE_THUNK 65
        SIMPLE_THUNK 66
        SIMPLE_THUNK 67
        SIMPLE_THUNK 68
        SIMPLE_THUNK 69
        SIMPLE_THUNK 70
        SIMPLE_THUNK 71
        SIMPLE_THUNK 72
        SIMPLE_THUNK 73
        SIMPLE_THUNK 74
        SIMPLE_THUNK 75
        SIMPLE_THUNK 76
        SIMPLE_THUNK 77
        SIMPLE_THUNK 78
        SIMPLE_THUNK 79
        SIMPLE_THUNK 80
        SIMPLE_THUNK 81
        SIMPLE_THUNK 82
        SIMPLE_THUNK 83
        SIMPLE_THUNK 84
        SIMPLE_THUNK 85
        SIMPLE_THUNK 86
        SIMPLE_THUNK 87
        SIMPLE_THUNK 88
        SIMPLE_THUNK 89
        SIMPLE_THUNK 90
        SIMPLE_THUNK 91
        SIMPLE_THUNK 92
        SIMPLE_THUNK 93
        SIMPLE_THUNK 94
        SIMPLE_THUNK 95
        SIMPLE_THUNK 96
        SIMPLE_THUNK 97
        SIMPLE_THUNK 98
        SIMPLE_THUNK 99
        SIMPLE_THUNK 100
        SIMPLE_THUNK 101
        SIMPLE_THUNK 102
        SIMPLE_THUNK 103
        SIMPLE_THUNK 104
        SIMPLE_THUNK 105
        SIMPLE_THUNK 106
        SIMPLE_THUNK 107
        SIMPLE_THUNK 108
        SIMPLE_THUNK 109
        SIMPLE_THUNK 110
        SIMPLE_THUNK 111
        SIMPLE_THUNK 112
        SIMPLE_THUNK 113
        SIMPLE_THUNK 114
        SIMPLE_THUNK 115
        SIMPLE_THUNK 116
        SIMPLE_THUNK 117
        SIMPLE_THUNK 118
        SIMPLE_THUNK 119
        SIMPLE_THUNK 120
        SIMPLE_THUNK 121
        SIMPLE_THUNK 122
        SIMPLE_THUNK 123
        SIMPLE_THUNK 124
        SIMPLE_THUNK 125
        SIMPLE_THUNK 126
        SIMPLE_THUNK 127
        SIMPLE_THUNK 128
        SIMPLE_THUNK 129
        SIMPLE_THUNK 130
        SIMPLE_THUNK 131
        SIMPLE_THUNK 132
        SIMPLE_THUNK 133
        SIMPLE_THUNK 134
        SIMPLE_THUNK 135
        SIMPLE_THUNK 136
        SIMPLE_THUNK 137
        SIMPLE_THUNK 138
        SIMPLE_THUNK 139
        SIMPLE_THUNK 140
        SIMPLE_THUNK 141
        SIMPLE_THUNK 142
        SIMPLE_THUNK 143
        SIMPLE_THUNK 144
        SIMPLE_THUNK 145
        SIMPLE_THUNK 146
        SIMPLE_THUNK 147
        SIMPLE_THUNK 148
        SIMPLE_THUNK 149
        SIMPLE_THUNK 150
        SIMPLE_THUNK 151
        SIMPLE_THUNK 152
        SIMPLE_THUNK 153
        SIMPLE_THUNK 154
        SIMPLE_THUNK 155
        SIMPLE_THUNK 156
        SIMPLE_THUNK 157
        SIMPLE_THUNK 158
        SIMPLE_THUNK 159
        SIMPLE_THUNK 160
        SIMPLE_THUNK 161
        SIMPLE_THUNK 162
        SIMPLE_THUNK 163
        SIMPLE_THUNK 164
        SIMPLE_THUNK 165
        SIMPLE_THUNK 166
        SIMPLE_THUNK 167
        SIMPLE_THUNK 168
        SIMPLE_THUNK 169
        SIMPLE_THUNK 170
        SIMPLE_THUNK 171
        SIMPLE_THUNK 172
        SIMPLE_THUNK 173
        SIMPLE_THUNK 174
        SIMPLE_THUNK 175
        SIMPLE_THUNK 176
        SIMPLE_THUNK 177
        SIMPLE_THUNK 178
        SIMPLE_THUNK 179
        SIMPLE_THUNK 180
        SIMPLE_THUNK 181
        SIMPLE_THUNK 182
        SIMPLE_THUNK 183
        SIMPLE_THUNK 184
        SIMPLE_THUNK 185
        SIMPLE_THUNK 186
        SIMPLE_THUNK 187
        SIMPLE_THUNK 188
        SIMPLE_THUNK 189
        SIMPLE_THUNK 190
        SIMPLE_THUNK 191
        SIMPLE_THUNK 192
        SIMPLE_THUNK 193
        SIMPLE_THUNK 194
        SIMPLE_THUNK 195
        SIMPLE_THUNK 196
        SIMPLE_THUNK 197
        SIMPLE_THUNK 198
        SIMPLE_THUNK 199

        END
