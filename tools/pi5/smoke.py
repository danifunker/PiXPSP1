#!/usr/bin/env python3
"""Run ARM64 ARC through Pi 5 system page table allocation (Unicorn 2.1.4).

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
MASK = 0xFFFFFFFFF000


PCIE = 0x1000120000
RESCAL = 0x1000119500
RESET = 0x1001504330
USB = (0x1F00200000, 0x1F00300000)


class Host:
    """One full-speed boot HID. Consume guest TRBs, checking DMA addresses."""

    def __init__(self, boot, base):
        self.boot, self.base = boot, base
        self.report = bytes([1, 0, 0]) if base == USB[1] else bytes(8)
        self.running = False
        self.reports = self.events = 0
        self.rings = {}
        boot.cpu.mem_map(base, 65536)
        for offset, value in {
            0: 0x1100040,
            4: 0x01000110,
            8: 1 << 27,
            16: 5,
            20: 0x2000,
            24: 0x1000,
            0x44: 1,
            0x48: 1,
        }.items():
            boot.write(base + offset, value)
        boot.cpu.hook_add(
            uc.UC_HOOK_MEM_READ | uc.UC_HOOK_MEM_WRITE,
            self.mmio,
            begin=base,
            end=base + 65535,
        )

    def dma(self, addr):
        bus = self.boot.read(addr, 8)
        if not 0x1000000000 <= bus < 0x1000000000 + FRAME:
            raise RuntimeError(f"bad DMA pointer {bus:#x} at {addr:#x}")
        return bus & 0xFFFFFFF0

    def mmio(self, cpu, access, addr, size, value, data):
        offset = addr - self.base
        if access == uc.UC_MEM_READ:
            if offset == 0x40:
                self.boot.write(addr, int(self.running))
            elif offset == 0x440:
                self.boot.write(addr, 0x603)  # connected, enabled, powered
        elif offset == 0x40:
            self.running = bool(value & 1)
            self.boot.write(addr + 4, int(not self.running))
            if self.running:
                self.rings[0] = self.dma(self.base + 0x58)
                self.dcbaa = self.dma(self.base + 0x70)
                self.dma(self.dma(self.dcbaa))
                self.event = self.dma(self.dma(self.base + 0x1030))
                if self.dma(self.base + 0x1038) != self.event:
                    raise RuntimeError("unexpected event dequeue pointer")
        elif offset in (0x2000, 0x2004):
            self.doorbell(value)

    def doorbell(self, ep):
        read = self.boot.read
        for _ in range(5):
            trb = self.rings[ep]
            kind = (read(trb + 12) >> 10) & 63
            self.rings[ep] += 16
            if kind == 6:
                self.rings[ep] = self.dma(trb)
                continue
            if ep == 0:
                if kind in (11, 12, 13):  # address, configure, evaluate
                    context = self.dma(trb)
                    self.boot.write(self.dma(self.dcbaa + 8) + 12, 1)
                    for target in (1, 3):
                        if (
                            read(context + 4) & (1 << target)
                            and target not in self.rings
                        ):
                            self.rings[target] = self.dma(
                                context + 64 * (target + 1) + 8
                            )
                break
            if kind == 2:  # immediate setup packet
                descriptor = read(trb) >> 24
            elif kind == 3:
                buf = self.dma(trb)
                if descriptor == 1:
                    payload = bytes.fromhex("120100020000004034127856000100000001")
                else:
                    payload = bytes.fromhex("09021900010100803209040000010301") + bytes(
                        [2 if self.base == USB[1] else 1, 0, 7, 5, 0x81, 3, 8, 0, 10]
                    )
                self.boot.cpu.mem_write(buf, payload[: read(trb + 8) & 0xFFFF])
            elif kind == 4:
                break
            elif kind == 1:
                buf = self.dma(trb)
                self.reports += 1
                if self.reports > 1:
                    return  # leave the next read pending
                self.boot.cpu.mem_write(buf, self.report)
                break
            else:
                raise RuntimeError(f"unexpected TRB {kind}")
        else:
            raise RuntimeError("unterminated transfer")
        control = (1 << 24) | (ep << 16) | ((32 if ep else 33) << 10) | 1
        self.boot.cpu.mem_write(
            self.event + self.events * 16,
            struct.pack("<IIII", trb, 16, 1 << 24, control),
        )
        self.events += 1


class Boot:
    def __init__(self, firmware, disk, rp1, retain_frame=False):
        self.disk = disk
        self.capacity = disk.seek(0, 2) // (512 * 1024)
        self.ticks = self.irq = self.reads = self.words = self.blocks = 0
        self.loader_frame = None
        self.retain_frame = retain_frame
        self.width, self.height = (1920, 1080) if retain_frame else (800, 600)
        self.requested_size = None
        self.gic = False
        self.serial_line = ""
        self.timer_armed = False
        self.hal_returned = False
        self.tables_ready = False
        self.timer_ctl = 0
        self.deadline = None
        self.expired = False
        self.mem = mmap.mmap(-1, RAM_SIZE)
        self.ptr = ctypes.addressof(ctypes.c_ubyte.from_buffer(self.mem))
        m = self.cpu = uc.Uc(uc.UC_ARCH_ARM64, uc.UC_MODE_ARM)
        m.ctl_set_tlb_mode(uc.UC_TLB_VIRTUAL)
        # Mirror the direct map. Resolve NT's additional aliases on demand.
        for va in (0, 0xFFFFF80000000000):
            m.mem_map_ptr(va, RAM_SIZE, uc.UC_PROT_ALL, self.ptr)
        for base in (SD, MAILBOX & ~4095, UART):
            m.mem_map(base, 4096)
        m.mem_map(PCIE, 0x10000)
        m.mem_map(RESCAL & ~4095, 4096)
        m.mem_map(RESET & ~4095, 4096)
        self.write(RESCAL + 8, 1)
        m.hook_add(
            uc.UC_HOOK_MEM_READ,
            lambda *args: self.write(PCIE + 0x1104, 0),
            begin=PCIE + 0x1104,
            end=PCIE + 0x1104,
        )
        self.hosts = []
        if rp1:
            m.mem_map(0x1F00000000, 4096)
            self.write(0x1F00000000, 0x20001927)
            self.write(PCIE + 0x4068, 0xB0)
            self.write(PCIE + 0x8000, 0x00011DE4)
            self.write(PCIE + 0x8008, 0x02000000)
            self.hosts = [Host(self, base) for base in USB]
        # The firmware passes the DT address in X0. Reserving its range
        # changes the largest free run available to MmInitSystem.
        m.reg_write(arm.UC_ARM64_REG_X0, 0x2000000)
        m.mem_write(0x80000, firmware)
        self.write(UART + 0x18, 0x90)
        # Exercise a running firmware UART and the unprogrammed fallback.
        if rp1:
            self.write(UART + 0x24, 24)
            self.write(UART + 0x28, 0)
            self.write(UART + 0x2C, 0x70)
            self.write(UART + 0x30, 0x301)
        m.hook_add(
            uc.UC_HOOK_MEM_WRITE, self.mailbox, begin=MAILBOX + 32, end=MAILBOX + 32
        )
        m.hook_add(uc.UC_HOOK_MEM_WRITE, self.serial, begin=UART, end=UART)
        m.hook_add(
            uc.UC_HOOK_MEM_READ | uc.UC_HOOK_MEM_WRITE, self.sd, begin=SD, end=SD + 4095
        )
        m.hook_add(uc.UC_HOOK_INSN, self.syswrite, None, 1, 0, arm.UC_ARM64_INS_MSR)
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
        char = chr(value & 255)
        print(char, end="")
        if char == "\n":
            if self.serial_line.rstrip() == "Pi 5 HAL: virtual timer armed":
                self.timer_armed = True
            if self.serial_line.rstrip() == "Pi 5 NT: HAL returned":
                self.hal_returned = True
            if self.serial_line.startswith("Pi 5 MM: out of contiguous pages"):
                raise RuntimeError("bootstrap page allocation exhausted its free run")
            if self.serial_line.startswith("Pi 5 MM: system tables ready"):
                self.tables_ready = True
                cpu.emu_stop()
            self.serial_line = ""
        else:
            self.serial_line += char

    def syswrite(self, cpu, reg, cp, data):
        if (cp.op0, cp.op1, cp.crn, cp.crm) != (3, 3, 14, 3):
            return False
        if cp.op2 == 2:
            self.deadline = cpu.reg_read(reg)
        elif cp.op2 == 1:
            self.timer_ctl = cpu.reg_read(reg) & 3
        else:
            return False
        return True

    def sysreg(self, cpu, reg, cp, data):
        if (cp.op0, cp.op1, cp.crn, cp.crm) == (3, 3, 14, 3):
            if cp.op2 == 2 and self.deadline is not None:
                cpu.reg_write(reg, self.deadline)
            elif cp.op2 == 1:
                self.expired = (
                    self.timer_ctl == 1
                    and self.deadline is not None
                    and self.ticks >= self.deadline
                )
                cpu.reg_write(reg, self.timer_ctl | (4 if self.expired else 0))
            else:
                return False
        elif cp.crn == 14 and cp.crm == 0:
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
            0x40003: [self.width, self.height],
        }
        self.write(MAILBOX, value)
        base = value & 0x3FFFFFF0
        self.write(base + 4, 0x80000000)
        pos = base + 8
        while pos < base + self.read(base) and self.read(pos):
            tag, length = self.read(pos), self.read(pos + 4)
            if tag == 0x48003:
                self.width, self.height = self.read(pos + 12), self.read(pos + 16)
                self.requested_size = f"{self.width}x{self.height}"
                # On hardware the size tags can echo the request while the
                # allocation and scanline pitch still describe the boot mode.
                w, h = (1920, 1080) if self.retain_frame else (self.width, self.height)
                if FRAME + w * h * 4 > RAM_SIZE:
                    raise RuntimeError("framebuffer exceeds simulated memory")
                replies[0x40001] = [0xC0000000 | FRAME, w * h * 4]
                replies[0x40008] = [w * 4]
            elif tag == 0x48004 and (self.read(pos + 12), self.read(pos + 16)) != (
                self.width,
                self.height,
            ):
                raise RuntimeError("physical and virtual dimensions differ")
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
        for addr in (SD, UART, MAILBOX, PCIE, RESET, RESCAL, *USB):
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
        self.loader_frame = self.mem[FRAME : FRAME + self.width * self.height * 4]

    def translate(self, cpu, access, address, size, value, data):
        root = cpu.reg_read(arm.UC_ARM64_REG_TTBR1_EL1)
        va = address & ~4095
        pa, _ = self.walk(root, va, (39, 30, 21, 12))
        if pa < RAM_SIZE:
            cpu.mem_map_ptr(va, 4096, uc.UC_PROT_ALL, self.ptr + pa)
            return True
        if pa == UART:
            cpu.mem_map(va, 4096)
            cpu.hook_add(uc.UC_HOOK_MEM_WRITE, self.serial, begin=va, end=va)
            return True
        if pa == GICD and address - va == 4 and access == uc.UC_MEM_READ_UNMAPPED:
            self.gic = True
            cpu.mem_map(va, 4096)
            # Synthetic 320-line distributor. Only model the register
            # accesses needed to arm the clock. No IRQ is injected.
            self.write(va + 4, 9)
            self.distributor = va
            return True
        if pa == GICD + 4096:
            cpu.mem_map(va, 4096)
            return True
        raise RuntimeError(f"unexpected device {pa:#x} at {va:#x}")

    def run(self):
        self.cpu.emu_start(0x80000, RAM_SIZE, count=1500000000)
        if not (self.loader_frame and self.gic and self.timer_armed and self.reads):
            raise RuntimeError("did not reach the HAL timer checkpoint")
        if not (self.hal_returned and self.expired):
            raise RuntimeError("missing virtual timer expiry or HAL return")
        if not self.tables_ready:
            raise RuntimeError("system page table allocation did not complete")
        if not self.read(self.distributor + 0x100) & (1 << 27):
            raise RuntimeError("PPI 27 was not enabled")
        expected_divisor = (24, 0) if self.hosts else (5, 0)
        if (self.read(UART + 0x24), self.read(UART + 0x28)) != expected_divisor:
            raise RuntimeError("wrong UART10 divisor")
        if self.hosts:
            for reg, expected in {
                0x4034: 21,
                0x4038: 16,
                0x40B4: 1,
                0x4070: 7 << 20,
                0x4080: 31,
                0x4084: 31,
                0x8004: 0x406,
                0x8010: 0x410000,
                0x8014: 0,
                0x8018: 0x400000,
            }.items():
                if self.read(PCIE + reg) != expected:
                    raise RuntimeError(f"unexpected PCIe2 register {reg:#x}")
        for host in self.hosts:
            if host.running or host.reports < 2:
                raise RuntimeError(
                    f"USB {host.base:#x}: running={host.running}, queued={host.reports}"
                )
            print(f"USB {host.base:#x} consumed HID report and halted")
        print(
            f"Passed through {self.reads} SD read commands to system page table setup"
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("image", type=Path)
    parser.add_argument(
        "--frame",
        type=Path,
        help="save the loader screen at ExitBootServices as a new BMP",
    )
    parser.add_argument(
        "--rp1",
        action="store_true",
        help="simulate keyboard and mouse on separate RP1 hosts",
    )
    parser.add_argument(
        "--expect-size", help="expected ARC framebuffer request, e.g. 1280x1024"
    )
    parser.add_argument(
        "--retain-frame", action="store_true", help="keep the original 1080p pitch and allocation"
    )
    args = parser.parse_args()
    with args.image.open("rb") as stream:
        run = Boot(args.firmware.read_bytes(), stream, args.rp1, args.retain_frame)
        try:
            run.run()
            if args.expect_size and run.requested_size != args.expect_size:
                raise RuntimeError(
                    f"unexpected framebuffer request {run.requested_size}"
                )
        finally:
            if args.frame:
                pixels = (
                    run.loader_frame
                    or run.mem[FRAME : FRAME + run.width * run.height * 4]
                )
                header = struct.pack(
                    "<2sIHHIIiiHHIIIIII",
                    b"BM",
                    54 + len(pixels),
                    0,
                    0,
                    54,
                    40,
                    run.width,
                    -run.height,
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
