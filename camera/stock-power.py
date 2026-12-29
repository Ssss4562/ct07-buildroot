"""Trace CT07 stock ARM camera sequence offline from work/factory."""
from pathlib import Path
from subprocess import check_output
from itertools import groupby
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC

symbols = {}
for line in check_output(['nm', '-n', 'stock.elf'], text=True).splitlines():
    fields = line.split()
    if len(fields) == 3:
        symbols[int(fields[0], 16)] = fields[2]
start = 0xc049eee4
assert symbols[start] == 'kdCISModulePowerOn'
assert symbols[0xc049f878] == 'get_resolution'
kernel = Path('stock.Image').read_bytes()

def trace(slot, name, on):
    events = []
    def hook(u, addr, size, data):
        if start <= addr < 0xc049f878:
            return
        fn = symbols.get(addr, hex(addr))
        a, b, c = [u.reg_read(UC_ARM_REG_R0 + i) for i in range(3)]
        result = 0
        if fn == 'memcpy':
            assert c == 96
            u.mem_write(a, bytes(u.mem_read(b, c)))
            result = a
        elif fn == 'strcmp':
            result = int(u.mem_read(a,64).split(b'\0')[0] != u.mem_read(b,64).split(b'\0')[0])
        elif fn == 'mtkcam_gpio_set':
            events.append((fn, a, b, c))
        elif fn in ('_hwPowerOnCnt','_hwPowerDownCnt'):
            events.append((fn, a, b if on else None))
            result = 1
        elif fn == 'ISP_MCLK1_EN' or 'delay' in fn:
            events.append((fn,a))
        elif fn not in ('printk','__dynamic_pr_debug'):
            raise RuntimeError(fn)
        u.reg_write(UC_ARM_REG_R0, result)
        u.reg_write(UC_ARM_REG_PC, u.reg_read(UC_ARM_REG_LR))
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.mem_map(0xc0000000, 0x2000000)
    u.mem_write(0xc0008000, kernel)
    u.mem_map(0x10000, 0x20000)
    u.mem_write(0x11000, name.encode() + b'\0')
    u.mem_write(0x12000, b'kd_camera_hw\0')
    u.reg_write(UC_ARM_REG_SP, 0x2ff00)
    u.reg_write(UC_ARM_REG_LR, 0x10000)
    for i, val in enumerate([slot,0x11000,on,0x12000]):
        u.reg_write(UC_ARM_REG_R0 + i, val)
    u.hook_add(UC_HOOK_CODE, hook)
    u.emu_start(start, 0x10000, count=10000)
    assert u.reg_read(UC_ARM_REG_PC) == 0x10000 and u.reg_read(UC_ARM_REG_R0) == 0
    print(name, 'on' if on else 'off')
    for event, repeats in groupby(events):
        print(len(list(repeats)), *event)
for slot, name in enumerate(['sp0a09mipiraw','sp0a09smipiraw'], 1):
    for on in (1,0):
        trace(slot, name, on)
