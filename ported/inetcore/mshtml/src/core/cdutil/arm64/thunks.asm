;++
;
; Module Name:
;
;    thunks.asm
;
; Abstract:
;
;    The tearoff thunks of Trident for ARM64 (tearoff.cxx), as arm\thunks.asm and amd64\thunks.asm
;    have them: method N of a torn-off interface is a call of TearoffThunkN with the TEAROFF_THUNK
;    as "this" (x0); the thunk records N in the thunk (n), puts the object the thunk delegates to
;    in x0 and jumps to entry N of that object's array of pointers to member functions (single
;    inheritance: a code address each, eight bytes), the other arguments (x1 to x7, the vector
;    registers, the stack) and lr as the caller left them. Methods 3 to 15 take the second
;    object and its array when bit N of dwMask is set, the others always the first.
;
;    The callee finds the thunk by _GetTearoff (GET_TEAROFF_THUNK of tearoff.hxx). As on ARM
;    it is not left in a scratch register (x16 and x17 are the stack probe's and the linker's
;    between the jump and the read) but in the thread's environment block, in
;    NtTib.ArbitraryUserPointer (TEB + 0x28; the TEB is x18 in user mode): read at once, valid
;    until the next tearoff call of the thread.
;
;    The offsets are those of the 64-bit TEAROFF_THUNK (amd64\thunks.asm has the same).
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

offsetof_pvObject1      EQU 24
offsetof_apfnObject1    EQU 32
offsetof_pvObject2      EQU 40
offsetof_apfnObject2    EQU 48
offsetof_mask           EQU 56
offsetof_n              EQU 60
TebArbitraryUserPointer EQU 0x28

        TEXTAREA

;
; void * _GetTearoff(void): the thunk of the tearoff call being handled.
;

        LEAF_ENTRY _GetTearoff

        ldr     x0, [x18, #TebArbitraryUserPointer]
        ret

        LEAF_END _GetTearoff

;
; Methods 3 to 15: the object of dwMask.
;

        MACRO
        COMPARE_THUNK $Number

        LEAF_ENTRY TearoffThunk$Number

        str     x0, [x18, #TebArbitraryUserPointer] ; the thunk, for _GetTearoff
        mov     w16, #$Number
        str     w16, [x0, #offsetof_n]          ; the index of the method called
        ldr     w16, [x0, #offsetof_mask]
        tbnz    w16, #$Number, %F1
        ldr     x16, [x0, #offsetof_apfnObject1] ; the first object's functions
        ldr     x0, [x0, #offsetof_pvObject1]   ; and "this"
        ldr     x16, [x16, #($Number * 8)]
        br      x16
1       ldr     x16, [x0, #offsetof_apfnObject2] ; the second object's functions
        ldr     x0, [x0, #offsetof_pvObject2]   ; and "this"
        ldr     x16, [x16, #($Number * 8)]
        br      x16

        LEAF_END TearoffThunk$Number

        MEND

;
; Methods 16 to 199: the first object.
;

        MACRO
        SIMPLE_THUNK $Number

        LEAF_ENTRY TearoffThunk$Number

        str     x0, [x18, #TebArbitraryUserPointer] ; the thunk, for _GetTearoff
        mov     w16, #$Number
        str     w16, [x0, #offsetof_n]          ; the index of the method called
        ldr     x16, [x0, #offsetof_apfnObject1] ; the object's functions
        ldr     x0, [x0, #offsetof_pvObject1]   ; and "this"
        ldr     x16, [x16, #($Number * 8)]
        br      x16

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
