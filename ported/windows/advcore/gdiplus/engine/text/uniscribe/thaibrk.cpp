////    THAIBRK.CPP - Thai word breaking (ThaiBreak)
//
//      Reconstructed from the x86 gdiplus.dll of XP SP1 (1.0.10.0), which the XP and 2003 trees
//      lack the source of. The characters are converted to TIS-620; the Thai character clusters
//      give the character stops; the word breaker finds the words in the SIAM dictionaries,
//      resources SIAMMAIN (the words) and SIAMSPL (exceptions) of type SIAMDB of gdiplus.rc, and a
//      table-driven parser of Thai syllables measures what no dictionary word covers.
//      Addresses in the comments are those of the x86 image (base 0x70d00000).


#include "precomp.hpp"




/////   The SIAM dictionaries
//
//      Each resource starts with a SIAM_HEADER (Magic 'iRC.'). SIAMMAIN, version 0: Count index
//      entries (and one more, the end of the last), sorted by their first two characters, each the
//      offset (from the end of the header) of the records of the words that start with them. The
//      records of a prefix are sorted by length; a record is the length of a word in characters
//      (a WORD), and for a length other than 2 the number of words and their hashes (WORDs, in
//      ascending order). The hash of a word, of its characters from the second on, is
//      h = (c & 0x7f) * (h + 1) in 16 bits, from h = 0xffff.
//
//      SIAMSPL, version 1: exceptions, Thai characters (> 0x80) ending in '~' (a length not to
//      break at: recorded negative), or in a character with its top bit cleared that must follow
//      (a length to break at). '|' within an entry marks the break the entry forces when it all
//      matches. 0x03 ends the list. Count is the offset of the first entry that starts with a
//      character of 0xca or above, where the search of those starts.


#define SIAM_MAGIC      0x2e435269      // 'iRC.'

struct SIAM_HEADER {
    DWORD   Magic;
    DWORD   Version;            // 0: SIAMMAIN, 1: SIAMSPL
    DWORD   Size;               // of the data after the header
    DWORD   Count;              // SIAMMAIN: index entries; SIAMSPL: offset of the second list
};

struct SIAM_INDEX_ENTRY {
    BYTE    First;              // the first two characters of the words (TIS-620)
    BYTE    Second;
    WORD    Reserved;
    DWORD   Offset;             // of their records, from the end of the header
};


static const SIAM_INDEX_ENTRY  *SiamIndex;      // 70e85030
static DWORD                    SiamIndexCount; // 70e8503c
static const BYTE              *SiamExceptions;         // 70e85034 the words below 0xca
static const BYTE              *SiamExceptionsHigh;     // 70e85038 those of 0xca and above
static const BYTE               SiamNoExceptions[4] = { 0 };   // 70e85040




/////   The word breaker interface
//
//      ThaiBreak calls the breaker through three functions the loading of the dictionaries sets
//      (none when a dictionary is missing): Init allocates the buffers for a string of length
//      characters, Break writes the lengths of its words, Term frees the buffers.


struct THAI_BREAK_BUFFERS {
    BYTE   *Block;              // the allocation
    BYTE   *WordLengths;        // length + 1 bytes: the words, in characters, ended by 0
    BYTE   *Text;               // length + 1 bytes: the string in TIS-620, ended by 0
};

struct THAI_BREAKER {           // 70e85020
    VOID (WINAPI *Break)(BYTE *text, INT length, BYTE *wordLengths, INT maxWords);
    VOID (WINAPI *Init)(THAI_BREAK_BUFFERS *buffers, INT length);
    VOID (WINAPI *Term)(THAI_BREAK_BUFFERS *buffers);
};

static THAI_BREAKER ThaiBreaker;
static LONG         ThaiBreakerState = -1;     // 70e7eb90: -1 until the dictionaries are loaded




/////   Tables (from the .data of the binary)
//
//      ThaiCharacterClasses: per TIS-620 character less 0xa0, its class for the clusters in the
//      low nibble. ThaiClusterStates: 9 states of 9 classes; a state's high nibble is 0 where the
//      character cannot follow, its low nibble the next state. ThaiCharacterTypes: per TIS-620
//      byte, -1 for none of Thai, 0 to 3 the kind of character (odd: one a word may end before).
//
//      The syllable parser: ParseTokenClasses gives the token of each byte (0x27 the end, at 0).
//      The transitions of state s are ParseBase[s] to ParseDefault[s], the tokens in descending
//      order, ParseDefault[s] taken for any other; then up to ParseBase[s + 1] those of the
//      non-terminals of reductions (gotos), in ascending order. ParseAction is the function of a
//      transition (ParseTokenActions, ParseRecoverActions or ParseGotoActions), ParseNext its
//      argument: a state, or a rule (ParseRuleLength symbols, reduced to ParseRuleLhs).
//      ParseRuleResults: 1 when the reduction of the rule ends a syllable, 2 one that ends a
//      syllable to be checked.


static const BYTE ThaiCharacterClasses[96] = {     // 70e5db60
    0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0a, 0x28, 0x28,
    0x29, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x18, 0x08, 0x18, 0x08, 0x18,
    0x08, 0x08, 0x08, 0x08, 0x28, 0x08, 0x28, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
    0x07, 0x02, 0x07, 0x01, 0x02, 0x02, 0x02, 0x02, 0x03, 0x03, 0x03, 0x07, 0x07, 0x07, 0x07, 0x07,
    0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07, 0x02, 0x04, 0x04, 0x04, 0x04, 0x05, 0x02, 0x02, 0x06,
    0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07
};

static const BYTE ThaiClusterStates[81] = {     // 70e5b610
    0x18, 0x01, 0x07, 0x07, 0x01, 0x01, 0x16, 0x16, 0x12,
    0x18, 0x01, 0x01, 0x01, 0x01, 0x01, 0x16, 0x16, 0x12,
    0x18, 0x11, 0x14, 0x15, 0x13, 0x11, 0x16, 0x16, 0x12,
    0x18, 0x11, 0x01, 0x01, 0x01, 0x01, 0x16, 0x16, 0x12,
    0x18, 0x01, 0x01, 0x01, 0x11, 0x11, 0x16, 0x16, 0x12,
    0x18, 0x01, 0x01, 0x01, 0x11, 0x11, 0x16, 0x16, 0x12,
    0x18, 0x06, 0x06, 0x06, 0x06, 0x06, 0x16, 0x16, 0x12,
    0x18, 0x01, 0x01, 0x01, 0x11, 0x11, 0x16, 0x16, 0x12,
    0x18, 0x11, 0x17, 0x11, 0x11, 0x11, 0x16, 0x16, 0x12
};

static const INT ThaiCharacterTypes[256] = {     // 70e7eba0
     3, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1,  3,  3,  0,  3,  0,  3,  3,  3,  3,  3,  3,  3,  3,  3,  2,
     3,  3,  2,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  0,  3,  3,  3,  3,  3,  2,  3,  3,  3,
     2,  0,  2,  2,  2,  2,  2,  0,  2,  2,  2, -1, -1, -1, -1, -1,
     1,  1,  1,  1,  1,  2,  3,  2,  2,  2,  2,  2,  2,  2,  2, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,  2,  2, -1, -1, -1, -1
};

static const BYTE ParseTokenClasses[256] = {     // 70e60360
    0x27, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x28, 0x29, 0x2a, 0x29, 0x2a, 0x2a, 0x2b, 0x2c, 0x2a, 0x2a, 0x2d, 0x2a, 0x2e, 0x2a, 0x2a,
    0x2a, 0x2a, 0x2a, 0x2a, 0x2f, 0x30, 0x2a, 0x30, 0x2a, 0x2b, 0x31, 0x32, 0x33, 0x2a, 0x32, 0x32,
    0x2a, 0x2b, 0x25, 0x14, 0x2a, 0x16, 0x2a, 0x0b, 0x2d, 0x2a, 0x2d, 0x1b, 0x2a, 0x21, 0x2a, 0x00,
    0x12, 0x35, 0x19, 0x34, 0x1d, 0x24, 0x38, 0x26, 0x38, 0x38, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x18, 0x1f, 0x36, 0x37, 0x37, 0x00, 0x00, 0x10, 0x09, 0x09, 0x09, 0x09, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const BYTE ParseRuleResults[8] = {     // 70e60358
    0, 0, 0, 0, 0, 0, 1, 2
};

static const WORD ParseBase[81] = {     // 70e60a60 (the 81st: the first of ParseDefault)
    0x000, 0x01a, 0x02d, 0x040, 0x048, 0x05b, 0x06e, 0x073, 0x078, 0x07b,
    0x084, 0x087, 0x090, 0x094, 0x099, 0x09d, 0x0a3, 0x0a6, 0x0a9, 0x0ad,
    0x0c0, 0x0c4, 0x0c9, 0x0cf, 0x0d4, 0x0d9, 0x0e0, 0x0e6, 0x0f2, 0x0f9,
    0x101, 0x108, 0x10f, 0x118, 0x11b, 0x11e, 0x120, 0x123, 0x126, 0x129,
    0x13c, 0x14f, 0x162, 0x165, 0x168, 0x16b, 0x16e, 0x171, 0x174, 0x17c,
    0x184, 0x18b, 0x18f, 0x191, 0x193, 0x195, 0x19d, 0x1a5, 0x1a7, 0x1a9,
    0x1ab, 0x1ad, 0x1b0, 0x1b3, 0x1b6, 0x1b9, 0x1bb, 0x1be, 0x1c1, 0x1c4,
    0x1c7, 0x1c9, 0x1cc, 0x1ce, 0x1d0, 0x1e3, 0x1e5, 0x1e7, 0x1fa, 0x1fc,
    0x016
};

static const WORD ParseDefault[80] = {     // 70e60b00
    0x016, 0x02c, 0x03f, 0x046, 0x05a, 0x06d, 0x06f, 0x074, 0x079, 0x082,
    0x085, 0x08e, 0x092, 0x097, 0x09b, 0x0a1, 0x0a4, 0x0a7, 0x0ac, 0x0bf,
    0x0c2, 0x0c7, 0x0cd, 0x0d2, 0x0d7, 0x0de, 0x0e4, 0x0f0, 0x0f7, 0x0ff,
    0x106, 0x10d, 0x116, 0x119, 0x11c, 0x11f, 0x121, 0x124, 0x127, 0x13b,
    0x14e, 0x161, 0x163, 0x166, 0x169, 0x16c, 0x170, 0x172, 0x17a, 0x182,
    0x189, 0x18d, 0x190, 0x192, 0x194, 0x19c, 0x1a4, 0x1a6, 0x1a8, 0x1aa,
    0x1ac, 0x1ae, 0x1b1, 0x1b4, 0x1b7, 0x1ba, 0x1bc, 0x1bf, 0x1c2, 0x1c5,
    0x1c8, 0x1ca, 0x1cd, 0x1cf, 0x1e2, 0x1e4, 0x1e6, 0x1f9, 0x1fb, 0x1fc
};

static const BYTE ParseClass[509] = {     // 70e60460
    0x37, 0x36, 0x33, 0x32, 0x31, 0x30, 0x2f, 0x2e, 0x2d, 0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21,
    0x1f, 0x1b, 0x18, 0x16, 0x14, 0x0b, 0x00, 0x01, 0x02, 0x07, 0x33, 0x32, 0x31, 0x30, 0x2f, 0x2e,
    0x2d, 0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14, 0x0b, 0x00, 0x33, 0x32, 0x31,
    0x30, 0x2f, 0x2e, 0x2d, 0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14, 0x0b, 0x00,
    0x38, 0x35, 0x26, 0x24, 0x1d, 0x09, 0x00, 0x0c, 0x33, 0x32, 0x31, 0x30, 0x2f, 0x2e, 0x2d, 0x2c,
    0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14, 0x0b, 0x00, 0x33, 0x32, 0x31, 0x30, 0x2f,
    0x2e, 0x2d, 0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14, 0x0b, 0x00, 0x03, 0x00,
    0x04, 0x05, 0x06, 0x03, 0x00, 0x04, 0x05, 0x06, 0x09, 0x00, 0x0c, 0x2e, 0x2b, 0x25, 0x16, 0x14,
    0x0b, 0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x2e, 0x2b, 0x25, 0x16, 0x14, 0x0b, 0x09, 0x00, 0x0c,
    0x16, 0x09, 0x00, 0x0c, 0x16, 0x14, 0x09, 0x00, 0x0c, 0x14, 0x09, 0x00, 0x0c, 0x16, 0x14, 0x0b,
    0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x34, 0x19, 0x12, 0x00, 0x33, 0x32, 0x31,
    0x30, 0x2f, 0x2e, 0x2d, 0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14, 0x0b, 0x00,
    0x10, 0x09, 0x00, 0x0c, 0x16, 0x10, 0x09, 0x00, 0x0c, 0x16, 0x14, 0x10, 0x09, 0x00, 0x0c, 0x14,
    0x10, 0x09, 0x00, 0x0c, 0x14, 0x10, 0x09, 0x00, 0x0c, 0x16, 0x14, 0x10, 0x0b, 0x09, 0x00, 0x0c,
    0x26, 0x24, 0x10, 0x09, 0x00, 0x0c, 0x2e, 0x2b, 0x26, 0x25, 0x24, 0x16, 0x14, 0x10, 0x0b, 0x09,
    0x00, 0x0c, 0x26, 0x24, 0x16, 0x10, 0x09, 0x00, 0x0c, 0x26, 0x24, 0x16, 0x14, 0x10, 0x09, 0x00,
    0x0c, 0x26, 0x24, 0x14, 0x10, 0x09, 0x00, 0x0c, 0x26, 0x24, 0x14, 0x10, 0x09, 0x00, 0x0c, 0x26,
    0x24, 0x16, 0x14, 0x10, 0x0b, 0x09, 0x00, 0x0c, 0x03, 0x00, 0x04, 0x09, 0x00, 0x0c, 0x12, 0x00,
    0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x33, 0x32, 0x31, 0x30, 0x2f, 0x2e, 0x2d,
    0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14, 0x0b, 0x00, 0x33, 0x32, 0x31, 0x30,
    0x2f, 0x2e, 0x2d, 0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14, 0x0b, 0x00, 0x33,
    0x32, 0x31, 0x30, 0x2f, 0x2e, 0x2d, 0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14,
    0x0b, 0x00, 0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x19, 0x12,
    0x00, 0x09, 0x00, 0x0c, 0x38, 0x26, 0x24, 0x1d, 0x19, 0x09, 0x00, 0x0c, 0x38, 0x26, 0x24, 0x1d,
    0x19, 0x09, 0x00, 0x0c, 0x38, 0x24, 0x1d, 0x19, 0x09, 0x00, 0x0c, 0x24, 0x09, 0x00, 0x0c, 0x12,
    0x00, 0x12, 0x00, 0x12, 0x00, 0x31, 0x30, 0x2f, 0x2b, 0x28, 0x12, 0x0b, 0x00, 0x31, 0x30, 0x2f,
    0x2b, 0x28, 0x12, 0x0b, 0x00, 0x21, 0x00, 0x25, 0x00, 0x12, 0x00, 0x19, 0x00, 0x09, 0x00, 0x0c,
    0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x12, 0x00, 0x09, 0x00, 0x0c, 0x09, 0x00,
    0x0c, 0x09, 0x00, 0x0c, 0x09, 0x00, 0x0c, 0x12, 0x00, 0x09, 0x00, 0x0c, 0x21, 0x00, 0x25, 0x00,
    0x33, 0x32, 0x31, 0x30, 0x2f, 0x2e, 0x2d, 0x2c, 0x2b, 0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16,
    0x14, 0x0b, 0x00, 0x21, 0x00, 0x25, 0x00, 0x33, 0x32, 0x31, 0x30, 0x2f, 0x2e, 0x2d, 0x2c, 0x2b,
    0x2a, 0x29, 0x28, 0x25, 0x21, 0x1b, 0x16, 0x14, 0x0b, 0x00, 0x25, 0x00, 0x00
};

static const BYTE ParseAction[509] = {     // 70e60660
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,
     1,  1,  1,  1,  1,  1,  7,  0,  1,  1,  1,  1,  1,  1,  1,  1,
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  7,  1,  1,  1,
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  7,
     1,  1,  1,  1,  1,  1,  8,  1,  1,  1,  1,  1,  1,  1,  1,  1,
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  7,  1,  1,  1,  1,  1,
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  7,  1,  5,
     1,  1,  2,  1,  5,  1,  1,  2,  3,  5,  3,  1,  1,  1,  1,  1,
     1,  3,  5,  3,  1,  8,  1,  1,  1,  1,  1,  1,  1,  1,  8,  1,
     1,  1,  8,  1,  1,  1,  1,  8,  1,  1,  1,  8,  1,  1,  1,  1,
     1,  8,  1,  3,  5,  3,  1,  8,  1,  3,  3,  3,  7,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  1,  5,
     1,  1,  8,  1,  1,  1,  1,  8,  1,  1,  1,  1,  1,  8,  1,  1,
     1,  1,  8,  1,  1,  1,  1,  8,  1,  1,  1,  1,  1,  1,  8,  1,
     1,  1,  1,  1,  8,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,
     8,  1,  1,  1,  1,  1,  1,  8,  1,  1,  1,  1,  1,  1,  1,  8,
     1,  1,  1,  1,  1,  1,  8,  1,  1,  1,  1,  1,  1,  8,  1,  1,
     1,  1,  1,  1,  1,  1,  8,  1,  9,  5,  3,  3,  5,  3,  3,  5,
     1,  8,  1,  1,  8,  1,  1,  8,  1,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  7,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  7,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  7,  1,  8,  1,  1,  8,  1,  1,  8,  1,  1,  8,  1,  1,  3,
     5,  1,  8,  1,  1,  1,  1,  1,  1,  1,  8,  1,  1,  1,  1,  1,
     1,  1,  8,  1,  1,  1,  1,  1,  1,  8,  1,  1,  1,  8,  1,  3,
     7,  3,  7,  3,  7,  3,  3,  3,  3,  3,  3,  3,  7,  3,  3,  3,
     3,  3,  3,  3,  7,  3,  7,  3,  7,  3,  7,  3,  7,  1,  8,  1,
     3,  5,  3,  1,  8,  1,  1,  8,  1,  3,  7,  1,  8,  1,  3,  5,
     3,  1,  8,  1,  1,  8,  1,  3,  7,  1,  8,  1,  3,  7,  3,  5,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  5,  3,  7,  3,  5,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  5,  3,  7,  0
};

static const BYTE ParseNext[509] = {     // 70e60860
    0x01, 0x02, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03,
    0x04, 0x03, 0x05, 0x03, 0x03, 0x03, 0x00, 0x00, 0x07, 0x06, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
    0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x09, 0x08, 0x08, 0x08, 0x01, 0x0c, 0x0d, 0x0d,
    0x0e, 0x0a, 0x0a, 0x0e, 0x0e, 0x0a, 0x0a, 0x0f, 0x0f, 0x0a, 0x0a, 0x0b, 0x0a, 0x0a, 0x0a, 0x02,
    0x10, 0x11, 0x11, 0x10, 0x10, 0x13, 0x12, 0x12, 0x15, 0x16, 0x16, 0x17, 0x14, 0x14, 0x18, 0x17,
    0x14, 0x14, 0x19, 0x19, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x04, 0x1c, 0x1d, 0x1d, 0x1e, 0x1a,
    0x1a, 0x1f, 0x1e, 0x1a, 0x1a, 0x20, 0x20, 0x1a, 0x1a, 0x1b, 0x1a, 0x1a, 0x1a, 0x05, 0x21, 0x04,
    0x21, 0x21, 0x07, 0x21, 0x04, 0x21, 0x21, 0x06, 0x1f, 0x0a, 0x1f, 0x22, 0x22, 0x22, 0x22, 0x22,
    0x22, 0x1f, 0x0a, 0x1f, 0x23, 0x23, 0x23, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x23, 0x23, 0x23,
    0x24, 0x23, 0x23, 0x23, 0x24, 0x25, 0x23, 0x23, 0x23, 0x25, 0x23, 0x23, 0x23, 0x24, 0x25, 0x26,
    0x23, 0x23, 0x23, 0x1e, 0x0a, 0x1e, 0x27, 0x27, 0x27, 0x0c, 0x1d, 0x0c, 0x12, 0x08, 0x08, 0x08,
    0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x1c, 0x08, 0x08, 0x08, 0x28, 0x0b,
    0x29, 0x23, 0x23, 0x23, 0x2a, 0x29, 0x23, 0x23, 0x23, 0x2a, 0x2b, 0x29, 0x23, 0x23, 0x23, 0x2b,
    0x29, 0x23, 0x23, 0x23, 0x25, 0x29, 0x23, 0x23, 0x23, 0x2a, 0x2b, 0x29, 0x26, 0x23, 0x23, 0x23,
    0x2c, 0x2d, 0x29, 0x2e, 0x2e, 0x2e, 0x2f, 0x2f, 0x2c, 0x2f, 0x2d, 0x2f, 0x2f, 0x29, 0x2f, 0x2e,
    0x2e, 0x2e, 0x2c, 0x2d, 0x30, 0x29, 0x2e, 0x2e, 0x2e, 0x2c, 0x2d, 0x30, 0x31, 0x29, 0x2e, 0x2e,
    0x2e, 0x2c, 0x2d, 0x31, 0x29, 0x2e, 0x2e, 0x2e, 0x2c, 0x2d, 0x32, 0x29, 0x2e, 0x2e, 0x2e, 0x2c,
    0x2d, 0x30, 0x31, 0x29, 0x33, 0x2e, 0x2e, 0x2e, 0x03, 0x05, 0x03, 0x16, 0x0a, 0x16, 0x0f, 0x1f,
    0x34, 0x34, 0x34, 0x35, 0x35, 0x35, 0x36, 0x36, 0x36, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
    0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x27, 0x09, 0x09, 0x09, 0x09,
    0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x28, 0x0e,
    0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e,
    0x0e, 0x29, 0x37, 0x37, 0x37, 0x38, 0x38, 0x38, 0x39, 0x39, 0x39, 0x3a, 0x3a, 0x3a, 0x3b, 0x0f,
    0x1f, 0x3c, 0x3c, 0x3c, 0x3e, 0x3d, 0x3f, 0x40, 0x41, 0x34, 0x34, 0x34, 0x43, 0x42, 0x44, 0x45,
    0x46, 0x35, 0x35, 0x35, 0x43, 0x43, 0x43, 0x46, 0x35, 0x35, 0x35, 0x47, 0x36, 0x36, 0x36, 0x11,
    0x34, 0x10, 0x35, 0x12, 0x36, 0x1a, 0x1a, 0x1a, 0x1a, 0x1a, 0x11, 0x1a, 0x37, 0x19, 0x19, 0x19,
    0x19, 0x19, 0x10, 0x19, 0x38, 0x23, 0x39, 0x22, 0x3a, 0x13, 0x3b, 0x1b, 0x3c, 0x48, 0x48, 0x48,
    0x21, 0x0a, 0x21, 0x49, 0x49, 0x49, 0x4a, 0x4a, 0x4a, 0x15, 0x41, 0x4b, 0x4b, 0x4b, 0x20, 0x0a,
    0x20, 0x4c, 0x4c, 0x4c, 0x4d, 0x4d, 0x4d, 0x14, 0x46, 0x4e, 0x4e, 0x4e, 0x24, 0x48, 0x28, 0x21,
    0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17,
    0x17, 0x17, 0x21, 0x25, 0x4b, 0x27, 0x20, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18,
    0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x20, 0x26, 0x4e, 0x00
};

static const BYTE ParseRuleLength[44] = {     // 70e60ba0
    1, 1, 1, 2, 0, 1, 2, 2, 3, 4, 0, 1, 3, 4, 4, 4, 5, 5, 5, 5, 5, 5,
    4, 6, 6, 5, 5, 5, 3, 3, 3, 3, 5, 5, 5, 5, 6, 6, 6, 6, 6, 0, 0, 0
};

static const BYTE ParseRuleLhs[44] = {     // 70e60bcc
     0,  4,  5,  5,  6,  6,  1,  1,  2,  2, 12, 12,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,
     2,  2,  2,  2,  2,  2,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  0,  0,  0
};


#define THAI_NONE           0x5d    // ThaiFromUnicode of a character that is not Thai
#define THAI_CLUSTER_CLASSES 9

#define PARSE_TOKEN_ERROR   0x03    // the token of the transitions of error recovery
#define PARSE_TOKEN_END     0x27    // the token of the end of the string
#define PARSE_ACTION_SKIP   9       // ParseSkip: the action error recovery stops at

#define PARSE_STACK         32

#define PARSE_STOPPED       1       // THAI_PARSER.Status
#define PARSE_FAILED        2
#define PARSE_OVERFLOW      4




/////   ThaiFromUnicode
//
//      The table of the binary (70e5b010: two levels, pages of 256 WORDs) maps U+0E00 to U+0E5B
//      to 0 to 0x5b (TIS-620 less 0xa0) and every other character to THAI_NONE.

static inline WORD ThaiFromUnicode(WCHAR ch)
{
    return (ch >= 0x0e00 && ch <= 0x0e5b) ? (WORD)(ch - 0x0e00) : (WORD)THAI_NONE;
}


static inline BOOL IsThaiLeadingVowel(BYTE c)      // sara e, ae, o, ai maimuan, ai maimalai
{
    return c >= 0xe0 && c <= 0xe4;
}

static inline BOOL IsThaiConsonant(BYTE c)
{
    return c >= 0xa1 && c <= 0xce;
}

static inline BOOL ThaiTypeIsOdd(BYTE c)
{
    return (ThaiCharacterTypes[c] & 1) != 0;
}




/////   The syllable parser (70dce93d and the functions of its tables)
//
//      An LR parser of the grammar of Thai syllables, run on the TIS-620 text from a position to
//      its end (the 0 that ends it). The reductions of rules 6 and 7 set Result to the length
//      of the syllable (negative for one ParseSyllable checks). Default reductions remember the
//      state before them (SavedToken, SavedSp, SavedState and the Trail), so that an error can
//      return to it.


struct THAI_PARSER {                    // 0x250 bytes in the binary
    INT         Token;                  // 000 the token of the lookahead
    INT         Lhs;                    // 004 the non-terminal of the last reduction
    INT         Reserved1[3];
    INT         Line;                   // 014
    INT         Column;                 // 018 one more than the characters consumed
    INT         Sp;                     // 01c
    INT         State;                  // 020
    INT         Reserved2;
    INT         SavedToken;             // 028 -1: none
    INT         SavedSp;                // 02c
    INT         SavedState;             // 030
    INT         States[PARSE_STACK + 1];    // 034 (32 in the binary, whose 33rd entry, written
    INT         Values[PARSE_STACK + 1];    // 0b4  on a full stack before the parse stops, is
    INT         Columns[PARSE_STACK + 1];   // 138  the next array's first)
    INT         Trail[PARSE_STACK];     // 1b8 states from 1 up, stack positions from 31 down
    INT         TrailDepth;             // 238
    const BYTE *TokenStart;             // 23c
    const BYTE *Cursor;                 // 240
    INT         Reserved3;              // 244
    BYTE        Status;                 // 249
    INT         Result;                 // 24c
    INT         Param;                  // (a global in the binary, 70e85044) ParseNext of the transition
};

typedef INT (*PARSE_ACTION)(THAI_PARSER *parser);


//  70dcdea2: the characters from TokenStart to Cursor consumed

static VOID ParseConsume(THAI_PARSER *parser)
{
    INT count = (INT)(parser->Cursor - parser->TokenStart);

    while (count-- > 0)
    {
        BYTE c = *parser->TokenStart++;

        if (c == '\t')
        {
            parser->Column = parser->Column - (parser->Column - 1) % 8 + 8;
        }
        else if (c == '\n')
        {
            parser->Line++;
            parser->Column = 1;
        }
        else if (c != '\f' && c != '\r')
        {
            parser->Column++;
        }
    }
}


static inline VOID ParseRead(THAI_PARSER *parser)
{
    parser->Token = ParseTokenClasses[*parser->Cursor++];
}


static inline VOID ParseSave(THAI_PARSER *parser)
{
    if (parser->SavedToken == -1)
    {
        parser->SavedToken = parser->Token;
        parser->SavedSp    = parser->Sp;
        parser->SavedState = parser->State;
    }
}


static inline VOID ParseForget(THAI_PARSER *parser)
{
    parser->TrailDepth = 0;
    parser->SavedToken = -1;
}


//  70dcdf04: the state and the top of the stack kept before a default reduction or shift

static VOID ParsePushTrail(THAI_PARSER *parser)
{
    INT depth = ++parser->TrailDepth;
    INT keep  = PARSE_STACK - depth;

    if (keep <= parser->Sp)
    {
        parser->Status = PARSE_OVERFLOW;
        return;
    }
    parser->Trail[depth]  = parser->State;
    parser->Trail[keep]   = parser->Sp;
    parser->Values[keep]  = parser->Values[parser->Sp];
    parser->States[keep]  = parser->States[parser->Sp];
    parser->Columns[keep] = parser->Columns[parser->Sp];
}


//  70dcdf64: back to the state before the default reductions

static VOID ParseRestore(THAI_PARSER *parser)
{
    if (parser->SavedToken == -1)
    {
        return;
    }
    while (parser->TrailDepth != 0)
    {
        INT depth = parser->TrailDepth;
        INT keep  = PARSE_STACK - depth;

        parser->State = parser->Trail[depth];
        parser->TrailDepth = depth - 1;
        parser->Sp = parser->Trail[keep];
        parser->Values[parser->Sp]  = parser->Values[keep];
        parser->States[parser->Sp]  = parser->States[keep];
        parser->Columns[parser->Sp] = parser->Columns[keep];
    }
    parser->Token      = parser->SavedToken;
    parser->SavedToken = -1;
    parser->Sp         = parser->SavedSp;
    parser->State      = parser->SavedState;
}


//  70dcdfe4: the result of a reduction (Param is its rule)

static VOID ParseSetResult(THAI_PARSER *parser)
{
    //  (the binary reads on into ParseTokenClasses for the rules from 8, none of which is 1 or 2)
    INT kind = parser->Param < (INT)sizeof(ParseRuleResults) ? ParseRuleResults[parser->Param] : 0;

    if (kind == 1)
    {
        parser->Result = parser->Columns[parser->Sp + 1];
    }
    else if (kind == 2)
    {
        parser->Result = -parser->Columns[parser->Sp + 1];
    }
    parser->Cursor = parser->TokenStart;
}


//  A reduction of Param's rule: pop symbols off the stack

static inline VOID ParsePop(THAI_PARSER *parser, INT count)
{
    parser->Sp -= count;
    parser->State = parser->States[parser->Sp];
}


//  The first transition of the state for the error token (or its default)

static inline UINT ParseErrorTransition(INT state)
{
    UINT t = ParseBase[state];

    while (ParseClass[t] != PARSE_TOKEN_ERROR && ParseClass[t] != 0)
    {
        t++;
    }
    return t;
}


static VOID ParseRecover(THAI_PARSER *parser);


/////   The functions of the gotos (70e60c08; 70e60bf8 is a second copy of it)


//  70dce78b

static INT ParseHalt(THAI_PARSER *parser)
{
    parser->Status = PARSE_STOPPED;
    return 0;
}


//  70dce32f: the non-terminal shifted, to state Param

static INT ParseGotoShift(THAI_PARSER *parser)
{
    parser->Sp++;
    parser->State = parser->Param;
    return 0;
}


//  70dce1ea: the rule Param reduced on the goto, a syllable's end

static INT ParseGotoReduceResult(THAI_PARSER *parser)
{
    INT rule = parser->Param;
    INT pop  = ParseRuleLength[rule] - 1;

    if (pop != 0)
    {
        ParsePop(parser, pop);
    }
    ParseForget(parser);
    parser->Lhs = ParseRuleLhs[rule];
    ParseSetResult(parser);
    return parser->Status == 0;
}


//  70dce235: the rule Param reduced on the goto

static INT ParseGotoReduce(THAI_PARSER *parser)
{
    INT rule = parser->Param;
    INT pop  = ParseRuleLength[rule] - 1;

    if (pop != 0)
    {
        ParsePop(parser, pop);
    }
    parser->Lhs = ParseRuleLhs[rule];
    return 1;
}


static const PARSE_ACTION ParseGotoActions[4] = {
    ParseHalt,                  // 0
    ParseGotoShift,             // 1
    ParseGotoReduceResult,      // 2
    ParseGotoReduce             // 3
};


//  The gotos of the non-terminal Lhs, in a row while their functions ask for more

static VOID ParseGotos(THAI_PARSER *parser)
{
    while (parser->Status == 0)
    {
        UINT lo = ParseDefault[parser->State] + 1;
        UINT hi = ParseBase[parser->State + 1] - 1;

        do
        {
            UINT mid = (lo + hi) >> 1;

            if (ParseClass[mid] < (BYTE)parser->Lhs)
            {
                lo = mid + 1;
            }
            else
            {
                hi = mid;
            }
        } while (lo < hi);

        parser->Param = ParseNext[lo];
        if (!ParseGotoActions[ParseAction[lo]](parser))
        {
            break;
        }
    }
}




/////   The functions of the token transitions (70e60c18)


//  70dce363

static INT ParseAccept(THAI_PARSER *parser)
{
    ParseConsume(parser);
    parser->Status = PARSE_STOPPED;
    return 0;
}


//  70dce266: the token shifted, to state Param

static INT ParseShift(THAI_PARSER *parser)
{
    INT sp = parser->Sp;

    ParseForget(parser);
    if (sp >= PARSE_STACK)
    {
        parser->Status = PARSE_OVERFLOW;
    }
    parser->Values[sp] = *parser->TokenStart;
    parser->Columns[parser->Sp] = parser->Column;
    parser->States[parser->Sp] = parser->State;
    parser->Sp++;
    parser->State = parser->Param;
    ParseConsume(parser);
    return 0;
}


//  70dce452: the token shifted and the rule Param reduced, a syllable's end

static INT ParseShiftReduceResult(THAI_PARSER *parser)
{
    INT rule = parser->Param;
    INT pop  = ParseRuleLength[rule] - 1;

    ParseForget(parser);
    parser->Values[parser->Sp] = *parser->TokenStart;
    if (pop != 0)
    {
        ParsePop(parser, pop);
    }
    else
    {
        parser->Columns[parser->Sp] = parser->Column;
    }
    parser->States[parser->Sp] = parser->State;
    ParseConsume(parser);
    parser->Lhs = ParseRuleLhs[rule];
    ParseSetResult(parser);
    ParseGotos(parser);
    return 0;
}


//  70dce378: the token shifted and the rule Param reduced

static INT ParseShiftReduce(THAI_PARSER *parser)
{
    INT rule = parser->Param;
    INT pop  = ParseRuleLength[rule] - 1;

    parser->Lhs = ParseRuleLhs[rule];
    ParseForget(parser);
    parser->Values[parser->Sp] = *parser->TokenStart;
    if (pop != 0)
    {
        ParsePop(parser, pop);
    }
    else
    {
        parser->Columns[parser->Sp] = parser->Column;
    }
    parser->States[parser->Sp] = parser->State;
    ParseConsume(parser);
    ParseGotos(parser);
    return 0;
}


//  70dce57e: the rule Param reduced by default, a syllable's end

static INT ParseReduceResult(THAI_PARSER *parser)
{
    INT rule   = parser->Param;
    INT length = ParseRuleLength[rule];

    ParseSave(parser);
    if (length != 0)
    {
        ParsePop(parser, length);
    }
    else
    {
        ParsePushTrail(parser);
        parser->Columns[parser->Sp] = parser->Column;
        parser->States[parser->Sp] = parser->State;
    }
    parser->Cursor = parser->TokenStart;
    parser->Lhs = ParseRuleLhs[rule];
    ParseSetResult(parser);
    ParseGotos(parser);
    return parser->Status == 0;
}


//  70dce661: the rule Param reduced by default

static INT ParseReduce(THAI_PARSER *parser)
{
    INT rule   = parser->Param;
    INT length = ParseRuleLength[rule];

    parser->Lhs = ParseRuleLhs[rule];
    ParseSave(parser);
    if (length != 0)
    {
        ParsePop(parser, length);
    }
    else
    {
        ParsePushTrail(parser);
        parser->Values[parser->Sp] = 0;     // (a global of the binary that nothing writes)
        parser->Columns[parser->Sp] = parser->Column;
        parser->States[parser->Sp] = parser->State;
    }
    parser->Cursor = parser->TokenStart;
    ParseGotos(parser);
    return parser->Status == 0;
}


//  70dce344

static INT ParseStop(THAI_PARSER *parser)
{
    parser->Sp--;
    parser->Cursor = parser->TokenStart;
    parser->Status = PARSE_STOPPED;
    return 0;
}


//  70dce52c: no transition for the token

static INT ParseError(THAI_PARSER *parser)
{
    if (ParseClass[ParseErrorTransition(parser->State)] == 0)
    {
        ParseRestore(parser);
    }
    parser->Cursor = parser->TokenStart;
    ParseRecover(parser);
    return parser->Status == 0;
}


//  70dce2c0: a shift to state Param by default, the token kept

static INT ParseShiftDefault(THAI_PARSER *parser)
{
    ParseSave(parser);
    ParsePushTrail(parser);
    parser->Values[parser->Sp] = 0;         // (a global of the binary that nothing writes)
    parser->Columns[parser->Sp] = parser->Column;
    parser->States[parser->Sp] = parser->State;
    parser->Sp++;
    parser->State = parser->Param;
    parser->Cursor = parser->TokenStart;
    return parser->Status == 0;
}


//  70dce12d: the tokens equal to this one skipped

static INT ParseSkip(THAI_PARSER *parser)
{
    INT token;

    ParseForget(parser);
    token = parser->Token;
    do
    {
        ParseConsume(parser);
        ParseRead(parser);
    } while (parser->Token == token);
    parser->Cursor = parser->TokenStart;
    return 1;
}


//  70dce174: the tokens equal to this one skipped, each a syllable's end

static INT ParseSkipResult(THAI_PARSER *parser)
{
    INT token;

    ParseForget(parser);
    token = parser->Token;
    do
    {
        parser->Values[parser->Sp] = *parser->TokenStart;
        parser->Sp--;
        ParseConsume(parser);
        ParseSetResult(parser);
        if (parser->Status != 0)
        {
            return 0;
        }
        parser->Sp++;
        ParseRead(parser);
    } while (parser->Token == token);
    parser->Cursor = parser->TokenStart;
    return 1;
}


static const PARSE_ACTION ParseTokenActions[12] = {
    ParseAccept,                // 0
    ParseShift,                 // 1
    ParseShiftReduceResult,     // 2
    ParseShiftReduce,           // 3
    ParseReduceResult,          // 4
    ParseReduce,                // 5
    ParseStop,                  // 6
    ParseError,                 // 7
    ParseShiftDefault,          // 8
    ParseSkip,                  // 9
    ParseSkipResult,            // 10
    ParseError                  // 11
};




/////   The functions of error recovery (70e60c48)


//  70dce753: the error token shifted, to state Param

static INT ParseShiftError(THAI_PARSER *parser)
{
    INT sp = parser->Sp;

    if (sp >= PARSE_STACK)
    {
        parser->Status = PARSE_OVERFLOW;
    }
    parser->Columns[sp] = parser->Column;
    parser->States[parser->Sp] = parser->State;
    parser->Sp++;
    parser->State = parser->Param;
    return 0;
}


//  70dce84a: the error token shifted and the rule Param reduced, a syllable's end

static INT ParseReduceErrorResult(THAI_PARSER *parser)
{
    INT rule = parser->Param;
    INT pop  = ParseRuleLength[rule] - 1;

    if (pop != 0)
    {
        ParsePop(parser, pop);
    }
    else
    {
        parser->Columns[parser->Sp] = parser->Column;
    }
    parser->States[parser->Sp] = parser->State;
    parser->Lhs = ParseRuleLhs[rule];
    ParseSetResult(parser);
    ParseGotos(parser);
    return 0;
}


//  70dce79b: the error token shifted and the rule Param reduced

static INT ParseReduceError(THAI_PARSER *parser)
{
    INT rule = parser->Param;
    INT pop  = ParseRuleLength[rule] - 1;

    parser->Lhs = ParseRuleLhs[rule];
    if (pop != 0)
    {
        ParsePop(parser, pop);
    }
    else
    {
        parser->Columns[parser->Sp] = parser->Column;
    }
    parser->States[parser->Sp] = parser->State;
    ParseGotos(parser);
    return 0;
}


static const PARSE_ACTION ParseRecoverActions[4] = {
    ParseHalt,                  // 0
    ParseShiftError,            // 1
    ParseReduceErrorResult,     // 2
    ParseReduceError            // 3
};


//  70dce022: error recovery. The stack is popped to a state with a transition for the error
//  token, which is taken; then input is skipped up to a token that state has a transition for.

static VOID ParseRecover(THAI_PARSER *parser)
{
    INT  sp = parser->Sp;
    UINT t;

    if (parser->Status != 0)
    {
        return;
    }
    for (;;)
    {
        t = ParseErrorTransition(parser->State);
        if (ParseClass[t] != 0)
        {
            break;
        }
        if (parser->Sp == 0)
        {
            parser->Sp = sp;
            parser->State = parser->States[sp];
            parser->Status = PARSE_FAILED;
            return;
        }
        parser->Sp--;
        parser->State = parser->States[parser->Sp];
    }

    parser->Param = ParseNext[t];
    ParseRecoverActions[ParseAction[t]](parser);

    for (;;)
    {
        t = ParseBase[parser->State];
        while (ParseClass[t] != (BYTE)parser->Token && ParseClass[t] != 0)
        {
            t++;
        }
        if (ParseClass[t] != 0 && ParseAction[t] != PARSE_ACTION_SKIP)
        {
            break;
        }
        if (parser->Token == PARSE_TOKEN_END)
        {
            parser->Status = PARSE_FAILED;
            return;
        }
        parser->Cursor = parser->TokenStart + 1;
        ParseConsume(parser);
        ParseRead(parser);
    }
    parser->Cursor = parser->TokenStart;
}


//  70dce900

static VOID ParseReset(THAI_PARSER *parser)
{
    parser->Cursor     = parser->TokenStart;
    parser->SavedToken = -1;
    parser->Reserved3  = 0;
    parser->Sp         = 0;
    parser->State      = 0;
    parser->States[0]  = 0;
    parser->Status     = 0;
    parser->Line       = 1;
    parser->Column     = 1;
    parser->TrailDepth = 0;
}


//  70dce93d

static VOID ParseRun(THAI_PARSER *parser)
{
    ParseReset(parser);
    parser->Status = 0;
    do
    {
        INT  state = parser->State;
        UINT t = ParseBase[state];

        if (ParseClass[t] != 0)
        {
            UINT lo = t;
            UINT hi = ParseDefault[state] - 1;

            ParseRead(parser);
            do
            {
                UINT mid = (lo + hi) >> 1;

                if (ParseClass[mid] > (BYTE)parser->Token)
                {
                    lo = mid + 1;
                }
                else
                {
                    hi = mid;
                }
            } while (lo < hi);

            t = (ParseClass[lo] == (BYTE)parser->Token) ? lo : ParseDefault[state];
        }

        parser->Param = ParseNext[t];
        ParseTokenActions[ParseAction[t]](parser);
    } while (parser->Status == 0);
}


//  70dceb90: the length of the syllable at text, for what no word of the dictionary covers

static INT ThaiSyllableLength(const BYTE *text, const BYTE *end)
{
    THAI_PARSER parser;
    INT         i;
    INT         length;
    BYTE        c;

    //  A thanthakhat within the first 11 characters ends the syllable after it, with a
    //  consonant and a leading vowel that follow it.

    i = 0;
    if (end - text > 13)
    {
        for (i = 10; i != 0 && text[i] != 0xec; i--)
        {
        }
    }
    if (i != 0)
    {
        length = i + 2;
        c = text[i + 1];
        if (!IsThaiLeadingVowel(c) && IsThaiConsonant(c) && IsThaiLeadingVowel(text[i + 2]))
        {
            length++;
        }
        return length;
    }

    //  (the binary leaves the stack uninitialised)
    ZeroMemory(&parser, sizeof(parser));
    parser.Result = 0;
    parser.TokenStart = text;
    ParseRun(&parser);

    if (parser.Result >= 0)
    {
        return parser.Result;
    }

    //  A syllable to check: whether it may end after a consonant

    length = -parser.Result;
    c = text[length - 1];
    if (IsThaiLeadingVowel(c))
    {
        return length;
    }
    if (!IsThaiConsonant(c))
    {
        return 0;
    }
    c = text[length];
    if (!ThaiTypeIsOdd(c))
    {
        return length;
    }
    if (IsThaiLeadingVowel(c))
    {
        return length + 1;
    }
    return 0;
}




/////   The words at a position
//
//      THAI_WORDS: the lengths of the words that start at Position, longest first, ended by 0
//      (an exception's may be negative). THAI_BREAK_CONTEXT: the words at the position the
//      breaker is at (Nodes[0], kept from the previous call when Nodes[0].Lengths[0] is not 0),
//      those after each of them (Nodes[1] on) and Nodes[6], the words after those.


#define THAI_WORDS_MAX  8

struct THAI_WORDS {                     // 0x24 bytes
    const BYTE *Position;
    INT         Lengths[THAI_WORDS_MAX];
};

struct THAI_BREAK_CONTEXT {             // 0x148 bytes
    const BYTE *End;                    // 000 the end of the text
    const BYTE *Last;                   // 004 End - 2
    THAI_WORDS  Nodes[7];               // 008
    INT         Chosen[8];              // 104 the lengths FindThaiWords leaves, ended by 0
    INT         Exceptions[8];          // 124 of SIAMSPL at the position, ended by 0 (4 at most)
    INT         ExceptionBreak;         // 144 the break an entry with '|' forces
};


//  70dcdd70

static inline VOID ClearThaiWords(THAI_WORDS *words)
{
    for (INT i = 0; i < THAI_WORDS_MAX; i++)
    {
        words->Lengths[i] = 0;
    }
}


//  70dcde75: a length in front of the others (the last of 8 is lost)

static VOID InsertThaiWord(THAI_WORDS *words, INT length)
{
    INT i;

    for (i = 0; i < THAI_WORDS_MAX; i++)
    {
        INT old = words->Lengths[i];

        if (old == 0)
        {
            words->Lengths[i] = length;
            return;
        }
        words->Lengths[i] = length;
        length = old;
    }
}


//  70dce9de: the words of SIAMMAIN at the position

static VOID LookupThaiDictionary(THAI_BREAK_CONTEXT *context, THAI_WORDS *words)
{
    const BYTE *text = words->Position;
    UINT        key  = (text[0] << 8) + text[1];
    UINT        lo   = 1;
    UINT        hi   = SiamIndexCount;
    UINT        mid;
    const BYTE *base;
    const BYTE *record;
    const BYTE *recordEnd;
    WORD        hash;
    WORD        depth;
    BYTE        c;

    if (hi < 1)
    {
        return;
    }
    do
    {
        UINT k;

        mid = (lo + hi) >> 1;
        k = (SiamIndex[mid - 1].First << 8) + SiamIndex[mid - 1].Second;
        if (k < key)
        {
            lo = mid + 1;
        }
        else if (k > key)
        {
            hi = mid - 1;
        }
        else
        {
            break;
        }
    } while (hi >= lo);
    if (hi < lo)
    {
        return;
    }

    base      = (const BYTE *)SiamIndex;
    record    = base + SiamIndex[mid - 1].Offset;
    recordEnd = base + SiamIndex[mid].Offset;

    //  The text is hashed a part at a time (up to a character a word may end before), the
    //  records of each length looked up as it is reached.

    text++;
    c     = *text;
    hash  = 0xffff;
    depth = 1;

    while (record < recordEnd)
    {
        if (text >= context->End)
        {
            return;
        }
        while (c > 0x7f)
        {
            INT type = ThaiCharacterTypes[c];

            hash = (WORD)((c & 0x7f) * (hash + 1));
            depth++;
            c = *++text;
            if (type < 2)
            {
                continue;
            }
            if (c == 0 || text >= context->End)
            {
                break;
            }
            if (!ThaiTypeIsOdd(c))
            {
                continue;
            }
            if (text > context->End - 2)
            {
                break;
            }
            if (text[1] == 0xec)
            {
                continue;
            }
            if (text == context->End - 2 || text[2] != 0xec)
            {
                break;
            }
        }

        //  The record of this length

        while (record < recordEnd)
        {
            WORD length = *(const WORD *)record;

            if (depth == length)
            {
                record += 2;
                if (depth == 2)
                {
                    InsertThaiWord(words, 2);
                }
                else
                {
                    WORD count = *(const WORD *)record;

                    record += 2;
                    while (count > 0)
                    {
                        WORD h = *(const WORD *)record;

                        if (hash == h)
                        {
                            InsertThaiWord(words, depth);
                        }
                        if (hash <= h)
                        {
                            record += 2 * count;
                            break;
                        }
                        count--;
                        record += 2;
                    }
                }
                break;
            }
            if (depth < length)
            {
                break;
            }
            if ((BYTE)length == 2)
            {
                record += 2;
            }
            else
            {
                record += 2;
                record += 2 + 2 * *(const WORD *)record;
            }
        }

        if (c < 0x80 || text > context->End)
        {
            return;
        }
    }
}


//  70dcdd91: the exceptions of SIAMSPL at the position

static VOID LookupThaiExceptions(THAI_BREAK_CONTEXT *context, THAI_WORDS *words)
{
    const BYTE *start = words->Position;
    const BYTE *list;
    INT         n = 0;

    context->Exceptions[0] = 0;
    context->ExceptionBreak = 0;

    list = start[0] >= 0xca ? SiamExceptionsHigh : SiamExceptions;
    if (list == NULL)
    {
        context->Exceptions[n] = 0;
        return;
    }

    for (;;)
    {
        //  An entry

        const BYTE *text    = start;
        const BYTE *bar     = NULL;
        INT         matched = 0;
        INT         negated = 0;

        for (;;)
        {
            BYTE b = *list;

            if (b > 0x80)
            {
                if (b == *text)
                {
                    text++;
                    negated--;
                    matched++;
                    list++;
                    continue;
                }
                if (b > *text && text == start)
                {
                    break;          // (sorted: no more entries of this character)
                }

                //  Not this entry: the next

                while (*list > 0x80)
                {
                    list++;
                }
                if (*list == 0x03)
                {
                    break;
                }
                list++;
                goto NextEntry;
            }

            if (b == 0x03)
            {
                break;
            }

            INT length;

            if (b == '~')
            {
                length = negated;
            }
            else if (b == '|')
            {
                bar = text;
                list++;
                continue;
            }
            else if ((BYTE)(b | 0x80) != *text)
            {
                list++;
                continue;
            }
            else if (bar != NULL)
            {
                context->ExceptionBreak = (INT)(bar - start);
                return;
            }
            else
            {
                length = matched;
            }

            context->Exceptions[n++] = length;
            if (n >= 4)
            {
                break;
            }
            list++;
        }

        context->Exceptions[n] = 0;
        return;

    NextEntry:;
    }
}


//  70dcec59: the words at a position, of both dictionaries

static VOID FindThaiWordsAt(THAI_BREAK_CONTEXT *context, THAI_WORDS *words)
{
    BYTE c = *words->Position;

    if (c <= 0x9f || c == 0xe6 || c == 0xcf)    // not Thai, maiyamok, paiyannoi
    {
        words->Lengths[0] = 1;
        return;
    }

    LookupThaiDictionary(context, words);
    LookupThaiExceptions(context, words);

    if (context->ExceptionBreak != 0)
    {
        ClearThaiWords(words);
        words->Lengths[0] = context->ExceptionBreak;
        return;
    }

    //  The exceptions among the words, by length: one of a length there replaces it

    for (INT *e = context->Exceptions; *e != 0; e++)
    {
        INT length = *e;
        INT a = abs(length);
        INT k = 0;

        while (a != abs(words->Lengths[k]))
        {
            if (a > abs(words->Lengths[k]))
            {
                INT *q = &words->Lengths[k];
                INT  old;

                do
                {
                    old = *q;
                    *q++ = length;
                    length = old;
                } while (old != 0);
                goto Next;
            }
            k++;
        }
        words->Lengths[k] = length;
    Next:;
    }
}


//  70dced41: the words at text, and those of them followed by a word (followed by one more
//  when there are several), in context->Chosen. Returns their number.

static INT FindThaiWords(THAI_BREAK_CONTEXT *context, const BYTE *text)
{
    THAI_WORDS *first = &context->Nodes[0];
    THAI_WORDS *node;
    INT         found;
    INT         best = 0;
    INT         i;
    INT         j;
    INT         k;

    first->Position = text;
    if (first->Lengths[0] == 0)
    {
        ClearThaiWords(first);
        FindThaiWordsAt(context, first);
        if (first->Lengths[0] == 0)
        {
            goto NoneFollowed;
        }
    }

    //  The words after each

    found = 0;
    node  = first;
    i     = 0;
    do
    {
        INT         length = first->Lengths[i];
        const BYTE *next   = text;

        if (length >= 0)
        {
            next = text + length;
            if (*next == 0 || next >= context->End)
            {
                //  This one ends the text

                context->Chosen[0] = first->Lengths[i];
                context->Chosen[1] = 0;
                best = i;
                goto Chosen;
            }
        }
        node++;
        ClearThaiWords(node);
        node->Position = next;
        FindThaiWordsAt(context, node);
        if (node->Lengths[0] != 0)
        {
            found++;
            best = i;
        }
        i++;
    } while (first->Lengths[i] != 0);

    if (found == 0)
    {
        goto NoneFollowed;
    }
    if (found == 1)
    {
        context->Chosen[0] = first->Lengths[best];
        context->Chosen[1] = 0;
        goto Chosen;
    }

    //  Several: the first followed by two words

    {
        THAI_WORDS *probe = &context->Nodes[6];
        INT        *chosen;

        j = 0;
        k = 0;
        for (;;)
        {
            INT length = context->Nodes[1 + j].Lengths[k];

            if (length == 0)
            {
                if (k != 0 && --found == 0)
                {
                    goto NoneFollowed;
                }
                j++;
                k = 0;
                continue;
            }
            const BYTE *next = context->Nodes[1 + j].Position + abs(length);
            if (next >= context->End)
            {
                break;
            }
            probe->Position = next;
            ClearThaiWords(probe);
            FindThaiWordsAt(context, probe);
            if (probe->Lengths[0] != 0)
            {
                break;
            }
            k++;
        }

        context->Chosen[0] = first->Lengths[j];
        chosen = &context->Chosen[1];
        *chosen = 0;
        best = j;

        //  and the others of the same kind, but for those that end where the chosen one does

        j++;
        if (--found != 0)
        {
            k = 0;
            for (;;)
            {
                INT  length = context->Nodes[1 + j].Lengths[k];
                BOOL nextNode = TRUE;

                if (   length != 0
                    && abs(context->Chosen[0]) != abs(first->Lengths[j]) + abs(length))
                {
                    const BYTE *next = context->Nodes[1 + j].Position + abs(length);

                    nextNode = FALSE;
                    if (next < context->End)
                    {
                        probe->Position = next;
                        ClearThaiWords(probe);
                        FindThaiWordsAt(context, probe);
                        INT third = probe->Lengths[0];
                        if (third != 0)
                        {
                            nextNode = TRUE;
                            if (abs(context->Chosen[0])
                                != abs(first->Lengths[j]) + abs(third) + abs(length))
                            {
                                *chosen++ = first->Lengths[j];
                                *chosen = 0;
                            }
                        }
                    }
                }
                if (!nextNode)
                {
                    k++;
                    continue;
                }
                if (--found == 0)
                {
                    break;
                }
                j++;
                k = 0;
            }
        }
    }

Chosen:
    //  The words after the chosen one are those of the next call

    if (context->Chosen[0] > 0)
    {
        node = &context->Nodes[1 + best];
        first->Position = node->Position;
        for (i = 0; i < THAI_WORDS_MAX; i++)
        {
            first->Lengths[i] = node->Lengths[i];
        }
    }
    else
    {
        first->Lengths[0] = 0;
    }

    //  Without the negative lengths

    {
        INT kept = 0;

        if (context->Chosen[0] != 0)
        {
            INT read = 0;

            for (INT *p = context->Chosen; *p != 0; p++, read++)
            {
                if (*p >= 0)
                {
                    if (kept != read)
                    {
                        context->Chosen[kept] = *p;
                    }
                    kept++;
                }
            }
        }
        context->Chosen[kept] = 0;
        return kept;
    }

NoneFollowed:
    context->Chosen[0] = first->Lengths[0];
    context->Chosen[1] = 0;
    ClearThaiWords(first);
    return 0;
}




/////   The breaker


//  70dcf028: the lengths of the words of text (TIS-620, ended by 0) in wordLengths, ended by
//  0. What is not Thai goes with the word before it.

static VOID WINAPI ThaiWordBreak(BYTE *text, INT length, BYTE *wordLengths, INT maxWords)
{
    THAI_BREAK_CONTEXT  context;
    BOOL                afterUnknown = FALSE;   // the last was no word of the dictionaries
    BYTE               *out = wordLengths;
    const BYTE         *p = text;

    //  (the binary leaves the context uninitialised, but for the words at the position)
    ZeroMemory(&context, sizeof(context));

    *out = 0;
    if (--maxWords == 0)
    {
        return;
    }
    context.Nodes[0].Lengths[0] = 0;
    context.End  = text + length;
    context.Last = context.End - 2;

    while (p < context.End)
    {
        BYTE c = *p;
        INT  wordLength;

        if (c == 0)
        {
            break;
        }

        if (c <= 0x9f)                      // not Thai
        {
            afterUnknown = FALSE;
            p++;
            if (*out == 0xff)
            {
                *++out = 1;
                if (--maxWords == 0)
                {
                    break;
                }
            }
            else
            {
                (*out)++;
                context.Nodes[0].Lengths[0] = 0;
            }
            continue;
        }

        if (c == 0xcf)                      // paiyannoi, and the abbreviations la-lo, pho-no
        {
            if (p[1] == 0xc5 && p[2] == 0xcf)
            {
                p += 3;
                *out += 3;
            }
            else if (p[1] == 0xbe && p[2] == 0xb3 && p[3] == 0xcf)
            {
                p += 4;
                *out += 4;
            }
            else
            {
                p++;
                (*out)++;
            }
            goto NewWord;
        }

        if (p[1] <= 0xa0)                   // a Thai character alone
        {
            p++;
            (*out)++;
            goto NewWord;
        }

        {
            INT count = FindThaiWords(&context, p);

            if (count != 0)
            {
                if (afterUnknown)
                {
                    afterUnknown = FALSE;
                    if (*out >= 3)
                    {
                        *++out = 0;
                        if (--maxWords == 0)
                        {
                            break;
                        }
                    }
                }
                wordLength = context.Chosen[0];

                //  Two choices that end within 3 characters of each other: no break between

                if (count != 1)
                {
                    INT  previous = wordLength;
                    BOOL single = FALSE;

                    for (INT i = 1; i < count; i++)
                    {
                        if (previous - context.Chosen[i] >= 3)
                        {
                            if (i == 1)
                            {
                                single = TRUE;
                                break;
                            }
                        }
                        else
                        {
                            previous = context.Chosen[i];
                        }
                    }
                    if (!single)
                    {
                        p += wordLength;
                        *out += (BYTE)wordLength;
                        continue;
                    }
                }
            }
            else
            {
                wordLength = context.Chosen[0];
                if (wordLength == 0)
                {
                    wordLength = ThaiSyllableLength(p, context.End) - 1;
                    context.Chosen[0] = wordLength;
                    if (wordLength <= 1)
                    {
                        //  Unknown: up to a character a word may end before

                        afterUnknown = TRUE;
                        if (*p > 0xce)
                        {
                            p += 2;
                            *out += 2;
                        }
                        else
                        {
                            p++;
                            (*out)++;
                        }
                        while (p <= context.End && !ThaiTypeIsOdd(*p))
                        {
                            p++;
                            (*out)++;
                        }
                        continue;
                    }
                }
            }
        }

        //  The word, with the maiyamok and paiyannoi after it

        p += wordLength;
        *out += (BYTE)wordLength;
        while (*p == 0xe6 || *p == 0xcf)
        {
            context.Nodes[0].Lengths[0] = 0;
            p++;
            (*out)++;
        }
        if (p > context.End)
        {
            break;
        }
        if (*p <= 0x9f)
        {
            continue;
        }

    NewWord:
        *++out = 0;
        if (--maxWords == 0)
        {
            break;
        }
    }

    out[1] = 0;
}


//  70dc8209

static VOID WINAPI ThaiBreakInit(THAI_BREAK_BUFFERS *buffers, INT length)
{
    BYTE *block = NULL;

    UspAllocTemp(2 * length + 2, (void **)&block);
    if (block != NULL)
    {
        buffers->Block       = block;
        buffers->WordLengths = block;
        buffers->Text        = block + length + 1;
    }
}


//  70dc823e

static VOID WINAPI ThaiBreakTerm(THAI_BREAK_BUFFERS *buffers)
{
    if (buffers->Block != NULL)
    {
        GpFree(buffers->Block);
        buffers->Block       = NULL;
        buffers->WordLengths = NULL;
        buffers->Text        = NULL;
    }
}


//  70dc825e: the dictionaries, of the resources of gdiplus.dll

static VOID WINAPI LoadThaiBreaker(THAI_BREAKER *breaker)
{
    HMODULE            module = (HMODULE)DllInstance;
    HRSRC              resource;
    HGLOBAL            loaded;
    const SIAM_HEADER *header;

    if (breaker == NULL)
    {
        return;
    }

    resource = FindResourceA(module, "SIAMMAIN", "SIAMDB");
    if (resource == NULL || (loaded = LoadResource(module, resource)) == NULL)
    {
        return;
    }
    header = (const SIAM_HEADER *)LockResource(loaded);
    if (header == NULL || header->Magic != SIAM_MAGIC || header->Version != 0)
    {
        return;
    }
    SiamIndex      = (const SIAM_INDEX_ENTRY *)(header + 1);
    SiamIndexCount = header->Count;

    resource = FindResourceA(module, "SIAMSPL", "SIAMDB");
    if (resource == NULL || (loaded = LoadResource(module, resource)) == NULL)
    {
        return;
    }
    header = (const SIAM_HEADER *)LockResource(loaded);
    if (header == NULL || header->Magic != SIAM_MAGIC || header->Version != 1)
    {
        SiamExceptions = SiamNoExceptions;
        return;
    }
    SiamExceptions     = (const BYTE *)(header + 1);
    SiamExceptionsHigh = SiamExceptions + header->Count;

    breaker->Break = ThaiWordBreak;
    breaker->Init  = ThaiBreakInit;
    breaker->Term  = ThaiBreakTerm;
}




/////   ThaiBreak (70dbdf00)
//
//      ScriptBreak for Thai: character stops at the starts of the clusters (fInvalid where a
//      character cannot follow), white space, soft breaks before what follows white space, and
//      word stops and soft breaks at the words of the breaker.

HRESULT WINAPI ThaiBreak(
    const WCHAR             *string,
    INT                      length,
    const SCRIPT_ANALYSIS   *analysis,
    SCRIPT_LOGATTR          *breaks)
{
    THAI_BREAK_BUFFERS  buffers;
    BYTE               *text;
    INT                 state = 0;
    INT                 i;

    if (length == 0 || string == NULL || breaks == NULL)
    {
        return E_FAIL;
    }
    memset(breaks, 0, length * sizeof(SCRIPT_LOGATTR));

    if (ThaiBreakerState == -1)
    {
        memset(&ThaiBreaker, 0, sizeof(ThaiBreaker));
        LoadThaiBreaker(&ThaiBreaker);
        ThaiBreakerState = 1;
    }

    memset(&buffers, 0, sizeof(buffers));
    if (ThaiBreaker.Init != NULL)
    {
        ThaiBreaker.Init(&buffers, length);
        if (buffers.Block == NULL)
        {
            return E_FAIL;
        }
    }

    //  TIS-620, and the clusters

    text = buffers.Text;
    for (i = 0; i < length; i++)
    {
        WORD thai = ThaiFromUnicode(string[i]);
        WORD cls  = thai == THAI_NONE ? 0 : (ThaiCharacterClasses[thai] & 0x0f);
        BYTE next;

        if (cls >= 8)
        {
            cls = 8;
        }
        breaks[i].fCharStop = (cls == 0 || cls > 5);

        next = ThaiClusterStates[(WORD)(state + cls)];
        if ((next & 0xf0) == 0)
        {
            breaks[i].fInvalid = TRUE;
        }
        state = (next & 0x0f) * THAI_CLUSTER_CLASSES;

        if (text != NULL)
        {
            *text++ = thai == THAI_NONE ? ' ' : (BYTE)(thai + 0xa0);
        }
    }
    if (text != NULL)
    {
        *text = 0;
    }

    if (ThaiBreaker.Break != NULL)
    {
        ThaiBreaker.Break(buffers.Text, length, buffers.WordLengths, length);
    }

    //  White space

    for (i = 0; i < length; i++)
    {
        if (CharClassFlags[CharClassFromCh(string[i])] & CCF_WHITESPACE)
        {
            breaks[i].fWhiteSpace = TRUE;
            if (   i + 1 < length
                && !(CharClassFlags[CharClassFromCh(string[i + 1])] & CCF_WHITESPACE)
                && breaks[i + 1].fCharStop)
            {
                breaks[i + 1].fSoftBreak = TRUE;
            }
        }
    }

    //  The words

    if (buffers.WordLengths != NULL && buffers.WordLengths[0] > 0)
    {
        SCRIPT_LOGATTR *b = breaks;

        b->fSoftBreak = TRUE;
        b->fWordStop  = TRUE;
        for (const BYTE *w = buffers.WordLengths; *w > 0; w++)
        {
            b += *w;
            if (b >= breaks + length)
            {
                break;
            }
            b->fSoftBreak = TRUE;
            b->fWordStop  = TRUE;
        }
    }

    if (ThaiBreaker.Term != NULL)
    {
        ThaiBreaker.Term(&buffers);
    }
    return S_OK;
}
