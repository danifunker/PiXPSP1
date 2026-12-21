#!/usr/bin/env python3
"""Run ARM64 ARC through the first Pi 5 HAL GIC access (Unicorn 2.1.4).

Supply arcfw64.bin and a full setup SD image with ARC auto-boot enabled.
The disk is opened read-only. This is a software integration check, with
synthetic registers, no actual interrupts and no MMU permission checks.
"""

import argparse
import ctypes
import mmap
import struct
from pathlib import Path

import unicorn as uc
from unicorn import arm64_const as arm

UART = 0x107D001000
MAILBOX = 0x107C013880
SD = 0x1000FFF000
GICD = 0x107FFF9000
RAM_SIZE = 0x21000000
FRAME = 0x20000000
STRIDE = 800 * 4
MASK = 0xFFFFFFFFF000


class Boot:
    def __init__(self, firmware, disk):
        self.disk = disk
        self.capacity = disk.seek(0, 2) // (512 * 1024)
        self.ticks = self.irq = self.reads = self.words = self.blocks = 0
        self.loader_frame = None
        self.gic = False
        self.mem = mmap.mmap(-1, RAM_SIZE)
        self.ptr = ctypes.addressof(ctypes.c_ubyte.from_buffer(self.mem))
        m = self.cpu = uc.Uc(uc.UC_ARCH_ARM64, uc.UC_MODE_ARM)
        m.ctl_set_tlb_mode(uc.UC_TLB_VIRTUAL)
        # Mirror the direct map. Resolve NT's additional aliases on demand.
        for va in (0, 0xFFFFF80000000000):
            m.mem_map_ptr(va, RAM_SIZE, uc.UC_PROT_ALL, self.ptr)
        for base in (SD, MAILBOX & ~4095, UART):
            m.mem_map(base, 4096)
        m.mem_write(0x80000, firmware)
        self.write(UART + 0x18, 0x90)
        m.hook_add(
            uc.UC_HOOK_MEM_WRITE, self.mailbox, begin=MAILBOX + 32, end=MAILBOX + 32
        )
        m.hook_add(uc.UC_HOOK_MEM_WRITE, self.serial, begin=UART, end=UART)
        m.hook_add(
            uc.UC_HOOK_MEM_READ | uc.UC_HOOK_MEM_WRITE, self.sd, begin=SD, end=SD + 4095
        )
        m.hook_add(uc.UC_HOOK_INSN, self.sysreg, None, 1, 0, arm.UC_ARM64_INS_MRS)
        m.hook_add(uc.UC_HOOK_MEM_INVALID, self.translate)
        self.hook = m.hook_add(
            uc.UC_HOOK_BLOCK, self.loader, begin=0x1000000, end=FRAME
        )

    def read(self, address, size=4):
        return int.from_bytes(self.cpu.mem_read(address, size), "little")

    def write(self, address, value):
        self.cpu.mem_write(address, struct.pack("<I", value))

    def serial(self, cpu, access, address, size, value, data):
        print(chr(value & 255), end="")

    def sysreg(self, cpu, reg, cp, data):
        if cp.crn == 14:
            cpu.reg_write(reg, 54000000 if cp.op2 == 0 else self.ticks)
            self.ticks += 1000
        elif (cp.crn, cp.crm, cp.op0, cp.op1, cp.op2) == (0, 0, 3, 0, 0):
            cpu.reg_write(reg, 0x414FD0B1)
        else:
            return False
        return True

    def mailbox(self, cpu, access, address, size, value, data):
        replies = {
            1: [1234],
            0x10002: [0xC04170],
            0x10005: [0, FRAME],
            0x40003: [800, 600],
            0x40001: [0xC0000000 | FRAME, STRIDE * 600],
            0x40008: [STRIDE],
        }
        self.write(MAILBOX, value)
        base = value & 0x3FFFFFF0
        self.write(base + 4, 0x80000000)
        pos = base + 8
        while pos < base + self.read(base) and self.read(pos):
            tag, length = self.read(pos), self.read(pos + 4)
            self.write(pos + 8, length | 0x80000000)
            for i, word in enumerate(replies.get(tag, [])):
                self.write(pos + 12 + i * 4, word)
            pos += 12 + length

    def sd(self, cpu, access, address, size, value, data):
        offset = address - SD
        if access == uc.UC_MEM_READ:
            if offset == 0x2C:  # reset complete, clock stable
                self.write(address, (self.read(address) & 0xFFFFFF) | 2)
            elif offset == 0x30:
                self.write(address, self.irq)
            elif offset == 0x20:
                self.write(address, struct.unpack("<I", self.disk.read(4))[0])
                self.words += 1
                if self.words == 128:
                    self.words = 0
                    self.blocks -= 1
                    self.irq |= 32 if self.blocks else 2
            return
        if offset == 0x30:
            self.irq &= ~value
        if offset != 12:
            return
        cmd = value >> 24
        self.irq |= 1
        self.write(SD + 16, {8: 0x1AA, 41: 0xC0FF8000, 3: 0x10000}.get(cmd, 0))
        if cmd == 9:  # high capacity CSD
            self.write(SD + 20, (self.capacity - 1) << 8)
            self.write(SD + 28, 1 << 22)
        elif cmd == 7:
            self.irq |= 2
        elif cmd in (17, 18):
            self.reads += 1
            self.disk.seek(self.read(SD + 8) * 512)
            self.blocks = self.read(SD + 4) >> 16
            self.irq |= 32
        elif cmd in (24, 25):
            raise RuntimeError("unexpected write during setup loader test")

    def walk(self, table, va, shifts):
        for shift in shifts:
            desc = self.read((table & MASK) + ((va >> shift) & 511) * 8, 8)
            if not desc & 1:
                raise RuntimeError(f"invalid descriptor for {va:#x} at shift {shift}")
            if shift == 12 or not desc & 2:
                return (desc & MASK) + (va & ((1 << shift) - 1)), desc
            table = desc

    def loader(self, cpu, pc, size, data):
        root = cpu.reg_read(arm.UC_ARM64_REG_TTBR0_EL1)
        for addr in (SD, UART, MAILBOX):
            pa, desc = self.walk(root, addr, (30, 21, 12))
            if pa != addr or (desc & 28) != 4 or not desc & (1 << 53):
                raise RuntimeError(f"bad firmware device mapping for {addr:#x}")
        if any(self.mem[:0x80000]):
            raise RuntimeError("ARC wrote into the trusted firmware reservation")
        if self.read(SD + 0x444) & 3 != 2:
            raise RuntimeError("SD pin selection missing")
        print(f"Loader entry {pc:#x}")
        # X1 is EFI_SYSTEM_TABLE*. Resolve ExitBootServices through the
        # 64-bit EFI ABI so the test survives firmware layout changes.
        services = self.read(cpu.reg_read(arm.UC_ARM64_REG_X1) + 96, 8)
        handoff = self.read(services + 24 + 26 * 8, 8)
        cpu.hook_del(self.hook)
        cpu.hook_add(uc.UC_HOOK_CODE, self.exit_boot, begin=handoff, end=handoff)

    def exit_boot(self, cpu, pc, size, data):
        print("Loader called ExitBootServices")
        self.loader_frame = self.mem[FRAME : FRAME + STRIDE * 600]

    def translate(self, cpu, access, address, size, value, data):
        root = cpu.reg_read(arm.UC_ARM64_REG_TTBR1_EL1)
        va = address & ~4095
        pa, _ = self.walk(root, va, (39, 30, 21, 12))
        if pa < RAM_SIZE:
            cpu.mem_map_ptr(va, 4096, uc.UC_PROT_ALL, self.ptr + pa)
            return True
        if pa == GICD and address - va == 4 and access == uc.UC_MEM_READ_UNMAPPED:
            self.gic = True
            cpu.mem_map(va, 4096)
            cpu.emu_stop()
            return True
        raise RuntimeError(f"unexpected device {pa:#x} at {va:#x}")

    def run(self):
        self.cpu.emu_start(0x80000, RAM_SIZE, count=1500000000)
        if not (self.loader_frame and self.gic and self.reads):
            raise RuntimeError("did not reach the BCM2712 GIC distributor")
        print(f"Passed through {self.reads} SD read commands to HAL GICD_TYPER")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("image", type=Path)
    parser.add_argument(
        "--frame",
        type=Path,
        help="save the loader screen at ExitBootServices as a new BMP",
    )
    args = parser.parse_args()
    with args.image.open("rb") as stream:
        run = Boot(args.firmware.read_bytes(), stream)
        try:
            run.run()
        finally:
            if args.frame:
                pixels = run.loader_frame or run.mem[FRAME : FRAME + STRIDE * 600]
                header = struct.pack(
                    "<2sIHHIIiiHHIIIIII",
                    b"BM",
                    54 + len(pixels),
                    0,
                    0,
                    54,
                    40,
                    800,
                    -600,
                    1,
                    32,
                    0,
                    len(pixels),
                    0,
                    0,
                    0,
                    0,
                )
                with args.frame.open("xb") as output:
                    output.write(header + pixels)
