//
// fwwarn.h: included ahead of every source of the ARM64 firmware, after the
// build's warning.h (build\make-arcfw64.sh).
//
// C4312, an unsigned 32-bit value made a pointer, is an error in the build of
// the tree. The firmware computes the addresses of the devices and of
// everything it places in ULONG, as the 32-bit one does; all of them are below
// 4 GB and extend with zeros.
//

#pragma warning(disable:4312)
