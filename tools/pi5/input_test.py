#!/usr/bin/env python3
"""Run ARM64 bcmusb.sys with mock NT services and RP1 keyboard/mouse.

The mock implements the ARM64 NT 5.1 layouts used by this tree. Exercise
DriverEntry, host initialization and the actual polling thread up through
the class input queues. No scheduling, PnP or class callbacks are simulated.
"""

import argparse
import struct
from pathlib import Path

import pefile
import unicorn as uc
from smoke import USB, Boot, Host
from unicorn import arm64_const as arm


class PortTest(Boot):
    def __init__(self, driver, failed):
        self.cpu = cpu = uc.Uc(uc.UC_ARCH_ARM64, uc.UC_MODE_ARM)
        self.failed = failed
        self.ticks = self.polls = 0
        self.thread = None
        self.queues = []
        self.pool = 0x100000
        base = driver.OPTIONAL_HEADER.ImageBase
        self.entry = base + driver.OPTIONAL_HEADER.AddressOfEntryPoint
        cpu.mem_map(base, driver.OPTIONAL_HEADER.SizeOfImage)
        cpu.mem_write(base, driver.get_memory_mapped_image())
        cpu.mem_map(0x10000, 0x1000000)
        self.hosts = [Host(self, addr) for addr in USB]
        self.hosts[0].report = bytes([0, 0, 4, 0, 0, 0, 0, 0])  # A
        self.hosts[1].report = bytes([1, 7, 253])  # left click, +7 X, -3 Y
        if failed is not None:
            self.write(USB[failed], 0)

        # Synthetic DRIVER_OBJECT.DriverExtension, DEVICE_OBJECT.DeviceExtension
        # and DMA_ADAPTER.DmaOperations with common buffer allocation.
        self.pointer(0x20030, 0x21000)
        self.pointer(0x24040, 0x25000)
        self.pointer(0x30008, 0x31000)
        self.pointer(0x31010, 0x18000)
        self.pointer(0x31018, 0x18004)
        self.imports = {0x18000: "AllocateCommonBuffer", 0x18004: "FreeCommonBuffer"}
        for lib in driver.DIRECTORY_ENTRY_IMPORT:
            for imp in lib.imports:
                addr = 0x10000 + 4 * len(self.imports)
                self.imports[addr] = imp.name.decode()
                self.pointer(imp.address, addr)
        cpu.mem_write(0x10000, bytes.fromhex("c0035fd6") * 0x3000)  # RET
        cpu.hook_add(uc.UC_HOOK_CODE, self.service, begin=0x10000, end=0x18004)

    def pointer(self, addr, value):
        self.cpu.mem_write(addr, struct.pack("<Q", value))

    def service(self, cpu, pc, size, data):
        name = self.imports[pc]
        args = [cpu.reg_read(arm.UC_ARM64_REG_X0 + i) for i in range(8)]
        x, y, z = args[:3]
        result = 0
        if name == "IoQueryDeviceDescription":
            # Invoke the driver's callout with two CM memory descriptors.
            self.pointer(0x32008, 0x33000)
            self.write(0x33008, 32)
            self.write(0x3300C, 56)
            self.write(0x3302C, 2)
            for i, addr in enumerate(USB):
                cpu.mem_write(0x33030 + 20 * i, struct.pack("<IQII", 3, addr, 65536, 0))
            for index, value in enumerate([args[7], 0, 0, 0, 0, 22, 0, 0x32000]):
                cpu.reg_write(arm.UC_ARM64_REG_X0 + index, value)
            cpu.reg_write(arm.UC_ARM64_REG_PC, args[6])
            return
        if name == "IoCreateDevice":
            self.pointer(args[6], 0x24000)
        elif name == "KeInitializeDpc":
            self.queues.append(z)
            self.write(z + 16, 1)  # enable the class queue
        elif name == "HalGetAdapter":
            result = 0x30000
        elif name == "MmMapIoSpace":
            result = x
        elif name in ("ExAllocatePoolWithTag", "AllocateCommonBuffer"):
            if name == "AllocateCommonBuffer":
                self.pointer(z, self.pool)
            result = self.pool
            self.pool += (y + 4095) & ~4095
        elif name == "RtlZeroMemory":
            cpu.mem_write(x, bytes(y))
        elif name == "memset":
            cpu.mem_write(x, bytes([y & 255]) * z)
            result = x
        elif name in ("RtlMoveMemory", "RtlCopyMemory"):
            cpu.mem_write(x, bytes(cpu.mem_read(y, z)))
        elif name == "KeQueryPerformanceCounter":
            if x:
                self.pointer(x, 1000000)
            self.ticks += 100
            result = self.ticks
        elif name == "PsCreateSystemThread":
            self.thread = args[5:7]
        elif name == "KeDelayExecutionThread" and self.thread:
            self.polls += 1
            if self.polls == 6:
                cpu.emu_stop()
        # Other imports (locks, registration, delays) return zero.
        cpu.reg_write(arm.UC_ARM64_REG_X0, result)

    def call(self, fn, arg, second=0):
        cpu = self.cpu
        cpu.reg_write(arm.UC_ARM64_REG_SP, 0xFF0000)
        cpu.reg_write(arm.UC_ARM64_REG_X0, arg)
        cpu.reg_write(arm.UC_ARM64_REG_X1, second)
        cpu.reg_write(arm.UC_ARM64_REG_LR, 0x1F000)
        cpu.reg_write(arm.UC_ARM64_REG_TPIDR_EL1, 0x80000)
        cpu.emu_start(fn, 0x1F000, count=3000000)

    def run(self):
        self.call(self.entry, 0x20000, 0x22000)
        if not self.thread or len(self.queues) != 2:
            raise RuntimeError("driver did not create the input queues and poll thread")
        self.call(*self.thread)
        for i, queue in enumerate(self.queues):
            count = self.read(queue + 136)
            if count != int(self.failed != i) or self.polls != 6:
                raise RuntimeError(
                    f"USB{i} queued {count} records in {self.polls} polls"
                )
            if count:
                record = self.read(queue + 104, 8)
                offset, expected = [(2, 0x1E), (4, 1)][i]
                if self.read(record + offset, 2) != expected:
                    raise RuntimeError(f"unexpected input on USB{i}")
                if i == 1 and struct.unpack(
                    "<ii", self.cpu.mem_read(record + 12, 8)
                ) != (7, -3):
                    raise RuntimeError("unexpected pointer motion")
        print(f"Input queues passed (disabled host: {self.failed})")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    args = parser.parse_args()
    with pefile.PE(str(args.driver)) as driver:
        for failed in (None, 0, 1):
            PortTest(driver, failed).run()
