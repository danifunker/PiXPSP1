//
// fwwarn.h: included ahead of every source of the ARM64 firmware, after the
// build's warning.h (build\make-arcfw64.sh).
//
// C4312, an unsigned 32-bit value made a pointer, is an error in the build of
// the tree. Low ARC addresses extend with zeros. Pi 5 MMIO uses
// pointer-sized addresses. The system block address is selected before
// any ARC call, including calls from the shared boot library.
//

extern unsigned __int64 FwArcBlock;

#pragma warning(disable:4312)
