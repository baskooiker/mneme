"""Boot the real firmware binary in an emulated STM32F405 and use it.

Needs the Python package unicorn. Checks that the firmware starts, keeps up with
the converters, pairs a CV with a gate, saves that, and finds it after a power
cycle. Peripherals are faked just far enough for that.

Usage: emulate.py build/mneme/mneme.elf build/mneme/mneme.bin [scenario...]
The scenarios run at the same time, in about a minute.
"""
import multiprocessing
import struct
import subprocess
import sys

from unicorn import UC_ARCH_ARM, UC_HOOK_MEM_WRITE, \
    UC_HOOK_MEM_UNMAPPED, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn.arm_const import UC_ARM_REG_FPEXC, UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_SP, UC_ARM_REG_XPSR, \
    UC_CPU_ARM_CORTEX_M4

FLASH, RAM, CCM = 0x08000000, 0x20000000, 0x10000000
GPIOA, GPIOB, GPIOC, GPIOD = (0x40020000 + 0x400 * i for i in range(4))
RETURN = 0x1FFF0000
STEP = 1500                     # samples per clock pulse, 320 BPM
INSTRUCTIONS_PER_SAMPLE = 3500  # 168 MHz / 32 kHz = 5250 cycles, at 1.5 each

# In the order of enum Button: the pin, and the green light
BUTTONS = {"1": (GPIOB, 11), "3": (GPIOB, 14), "5": (GPIOB, 15), "2": (GPIOC, 15),
           "4": (GPIOC, 13), "6": (GPIOB, 6), "centre": (GPIOD, 2)}
LIGHTS = {"1": (GPIOB, 10), "3": (GPIOB, 12), "5": (GPIOC, 6), "2": (GPIOB, 9),
          "4": (GPIOB, 7), "6": (GPIOB, 5), "centre": (GPIOB, 3)}
GATES = {"t1": (GPIOC, 11), "t2": (GPIOA, 11), "t3": (GPIOA, 12)}
# By what they control: DEJA VU, LENGTH, RATE, left BIAS, JITTER, SPREAD, right
# BIAS and STEPS, in the order of the converter
KNOBS = {"Y": 0, "length": 1, "t1": 2, "t2": 3, "t3": 4, "X1": 5, "X2": 6, "X3": 7}


def symbols(elf):
    out = subprocess.run(["arm-none-eabi-nm", "-C", elf], capture_output=True, text=True, check=True)
    return {line.split(" ", 2)[2]: int(line.split()[0], 16)
            for line in out.stdout.splitlines() if len(line.split()) > 2}


class Module:
    def __init__(self, elf, flash):
        self.sym = symbols(elf)
        self.flash = flash
        self.regs = {}
        self.odr = {g: 0 for g in (GPIOA, GPIOB, GPIOC, GPIOD)}
        self.knob = {k: 0.0 for k in KNOBS}
        self.knob["length"] = 1.0
        self.pressed = set()
        self.sample = 0
        self.erased = []
        self.programmed = 0
        self.busy = 0
        self.worst = 0
        self.overruns = 0
        self.clock_high = False
        self.clock_position = 0
        self.step_samples = STEP
        self.history = {name: [] for name in list(GATES) + ["Y", "X1", "X2", "X3"]}
        self.light_on = {k: 0 for k in LIGHTS}
        self.random = 12345

        uc = self.uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
        uc.mem_map(FLASH, 0x100000)
        uc.mem_map(RAM, 0x20000)
        uc.mem_map(CCM, 0x10000)
        uc.mem_map(0x1FFF0000, 0x10000)
        # Hooks on plain memory leave the emulator in a wrong state when they are
        # called from a conditional instruction, so the peripherals are callbacks.
        for base, size in ((0x40000000, 0x100000), (0x42000000, 0x2000000),
                           (0x50000000, 0x100000), (0xE0000000, 0x100000)):
            uc.mmio_map(base, size, self.read, base, self.write, base)
        uc.mem_write(FLASH, bytes(flash))
        uc.hook_add(UC_HOOK_MEM_WRITE, self.program, begin=FLASH, end=FLASH + 0xFFFFF)
        uc.hook_add(UC_HOOK_MEM_UNMAPPED, self.fault)
        stack, reset = struct.unpack("<II", flash[0x8000:0x8008])
        uc.reg_write(UC_ARM_REG_SP, stack)
        self.pc = reset | 1
        # The FPU is switched on by the startup code or by the C library stub.
        uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)

    def fault(self, uc, access, address, size, value, _):
        print(f"bad access to {address:#x} at {uc.reg_read(UC_ARM_REG_PC):#x}")
        return False

    def level(self, gpio, pin):
        for name in self.pressed:
            if BUTTONS[name] == (gpio, pin):
                return 0
        if (gpio, pin) == (GPIOC, 9):      # clock jack, inverted
            return 0 if self.clock_high else 1
        if (gpio, pin) == (GPIOA, 8):      # reset jack: nothing plugged in
            return 1 - (self.odr[GPIOC] >> 8 & 1)
        return 1

    def read(self, uc, offset, size, region):
        address = region + offset
        word = self.read_word(address & ~3)
        return word >> 8 * (address & 3) & (1 << 8 * size) - 1

    def read_word(self, address):
        base, offset = address & ~0x3FF, address & 0x3FF
        if base in self.odr and offset == 0x10:
            return sum(self.level(base, p) << p for p in range(16))
        if address == 0x40023800:          # RCC: every oscillator is ready
            return 0x0A020002 | self.regs.get(address, 0)
        if address == 0x40023808:
            v = self.regs.get(address, 0)
            return v & ~0xC | (v & 3) << 2
        if address == 0x40023C0C:          # flash is never busy
            return 0
        if address == 0x50060804:
            return 1
        if address == 0x50060808:
            self.random = (self.random * 1664525 + 1013904223) & 0xFFFFFFFF
            return self.random
        if address == 0xE0001004:
            return self.sample * 5250 & 0xFFFFFFFF
        return self.regs.get(address, 0)

    def write(self, uc, offset, size, value, region):
        address = region + offset
        if region == 0x42000000:           # one word per peripheral bit
            register, bit = 0x40000000 + offset // 128 * 4, offset % 128 // 4
            value = self.regs.get(register, 0) & ~(1 << bit) | (value & 1) << bit
            address, size = register, 4
        value &= (1 << 8 * size) - 1
        base, offset = address & ~0x3FF, address & 0x3FF
        if base in self.odr and offset in (0x18, 0x1A):
            if size == 4:
                self.odr[base] = (self.odr[base] | value & 0xFFFF) & ~(value >> 16)
            elif offset == 0x18:
                self.odr[base] |= value
            else:
                self.odr[base] &= ~value
            return
        word, shift = address & ~3, 8 * (address & 3)
        mask = (1 << 8 * size) - 1 << shift
        value = self.regs[word] = self.regs.get(word, 0) & ~mask | value << shift
        if word == 0x40023C10 and value & (1 << 16) and value & 2:
            sector = value >> 3 & 0xF
            sizes = [0x4000] * 4 + [0x10000] + [0x20000] * 7
            self.uc.mem_write(FLASH + sum(sizes[:sector]), b"\xff" * sizes[sector])
            self.erased.append(sector)
            self.regs[word] &= ~(1 << 16)

    def program(self, uc, access, address, size, value, _):
        old = int.from_bytes(uc.mem_read(address, size), "little")
        value &= (1 << 8 * size) - 1
        assert old & value == value, f"flash at {address:#x} was not erased"
        assert not 0x8000 <= address - FLASH < 0x40000, "firmware overwrites itself"
        self.programmed += size

    def interrupt(self, name):
        context = self.uc.context_save()
        sp = self.uc.reg_read(UC_ARM_REG_SP)
        self.uc.reg_write(UC_ARM_REG_SP, (sp - 0x100) & ~7)
        self.uc.reg_write(UC_ARM_REG_LR, RETURN | 1)
        self.uc.emu_start(self.sym[name] | 1, RETURN)
        self.uc.context_restore(context)

    def execute(self, count):
        self.uc.emu_start(self.pc, 0, count=count)
        self.pc = self.uc.reg_read(UC_ARM_REG_PC) | 1
        # The emulator cannot be interrupted between IT and its instructions.
        while self.uc.reg_read(UC_ARM_REG_XPSR) & 0x0600FC00:
            self.uc.emu_start(self.pc, 0, count=1)
            self.pc = self.uc.reg_read(UC_ARM_REG_PC) | 1

    def pending(self):
        """Whether a block is waiting to be computed."""
        io, render = struct.unpack("<2I", self.uc.mem_read(self.sym["io_buffer"] + 0xE4, 8))
        return io != render

    def boot(self):
        """Run until the converters are started."""
        for _ in range(4000):
            self.execute(20000)
            if self.regs.get(0x40026088, 0) & 1:       # DMA1 stream 5
                return
        raise RuntimeError(f"does not start, stuck at {self.pc:#x}")

    def run(self, seconds):
        for _ in range(int(seconds * 32000)):
            if self.sample % 5 == 0:
                adc = [int(self.knob[k] * 65535) for k in KNOBS] + [32768] * 8
                self.uc.mem_write(self.sym["adc"], struct.pack("<16H", *adc))
            self.clock_position = (self.clock_position + 1) % self.step_samples
            self.clock_high = self.clock_position < self.step_samples // 4
            half = self.sample & 1
            # DMA1 HISR: half transfer or transfer complete of stream 5
            self.regs[0x40026004] = 1 << (11 if half else 10)
            pending = self.pending()
            self.interrupt("DMA1_Stream5_IRQHandler")
            if self.sample % 5 == 4 and pending:
                self.overruns += 1
            if self.sample % 32 == 0:
                self.interrupt("SysTick_Handler")
                for k, (g, p) in LIGHTS.items():
                    self.light_on[k] = self.light_on[k] * 0.9 + 0.1 * (self.odr[g] >> p & 1)
            # Nothing happens between blocks, so that time is skipped.
            left = INSTRUCTIONS_PER_SAMPLE
            while left > 0 and self.pending():
                self.execute(500)
                self.busy += 500
                left -= 500
                if not self.pending():
                    self.worst = max(self.worst, self.busy)
                    self.busy = 0
                    self.execute(500)      # saves the settings if needed
            for name, (g, p) in GATES.items():
                self.history[name].append(self.odr[g] >> p & 1)
            words = self.dac_words(half)
            for j, name in enumerate(("Y", "X1", "X2", "X3")):
                code = (words[2 * j] & 0xFF) << 8 | words[2 * j + 1] >> 8
                self.history[name].append((code - 32768) / -6212.8)
            self.sample += 1

    def dac_words(self, half):
        base = self.dac_buffer = getattr(self, "dac_buffer", None) or self.find_dac_buffer()
        return struct.unpack("<8H", self.uc.mem_read(base + half * 16, 16))

    def find_dac_buffer(self):
        return self.regs[0x40026094]          # DMA1 stream 5 memory address

    def turn(self, knob, to, seconds=0.2):
        start = self.knob[knob]
        n = 20
        for i in range(1, n + 1):
            self.knob[knob] = start + (to - start) * i / n
            self.run(seconds / n)

    def press(self, *names):
        self.pressed = set(names)
        self.run(0.03)

    def lit(self):
        return {k for k, v in self.light_on.items() if v > 0.6}


def changes(module, name, start):
    h = module.history[name]
    return [i for i in range(start, len(h)) if abs(h[i] - h[i - 1]) > 1e-9]


def rises(module, name, start):
    h = module.history[name]
    return [i for i in range(start, len(h)) if h[i] and not h[i - 1]]


def check(what, ok):
    print(("ok      " if ok else "FAILED  ") + what)
    if not ok:
        check.failed = True


check.failed = False


def new_module(**knobs):
    elf, binary = sys.argv[1:3]
    flash = bytearray(b"\xff" * 0x100000)
    code = open(binary, "rb").read()
    flash[0x8000:0x8000 + len(code)] = code
    return start(Module(elf, flash), knobs)


def power_cycle(m, **knobs):
    return start(Module(sys.argv[1], bytearray(m.uc.mem_read(FLASH, 0x100000))), knobs)


def start(m, knobs):
    m.knob.update(knobs)
    m.boot()
    m.run(0.55)
    return m


def leads(m, start):
    """How long before a hit of t2 every change of X1 comes, in samples."""
    moved, up = changes(m, "X1", start), rises(m, "t2", start)
    return len(moved), sorted({min((u - c for u in up if u >= c), default=99) for c in moved})


def pairing():
    m = new_module(t2=0.6, X1=0.4)
    begin = m.sample
    m.run(0.4)
    check(f"t2 plays ({len(rises(m, 't2', begin))} hits), X1 follows its knob "
          f"({m.history['X1'][-1]:.2f} V)",
          len(rises(m, "t2", begin)) > 1 and abs(m.history["X1"][-1] - 2.0) < 0.03)
    m.press("3")
    m.turn("t2", 0.7, 0.06)
    m.run(0.03)
    check(f"pairing mode, t2 selected: lights {sorted(m.lit())}", m.lit() == {"3"})
    m.turn("X1", 0.6, 0.06)
    m.run(0.03)
    check(f"X1 paired: lights {sorted(m.lit())}", m.lit() == {"3", "2"})
    m.press()
    begin, before, m.erased = m.sample, settings(m), []
    m.turn("X1", 0.9, 0.5)
    count, lead = leads(m, begin)
    check(f"X1 moved {count} times, always {lead} samples before t2 rises",
          count >= 2 and lead == [2])
    m.run(0.7)
    check("settings saved by themselves, without erasing the flash",
          settings(m) != before and not m.erased)
    report(m)

    n = power_cycle(m, t2=0.6, X1=0.4)
    begin = n.sample
    n.turn("X1", 0.8, 0.5)
    count, lead = leads(n, begin)
    check(f"after a power cycle X1 still waits for t2 ({count} moves, {lead} samples)",
          count >= 2 and lead == [2])


def takes():
    m = new_module(X1=0.2)
    m.press("1")
    m.turn("X1", 0.9, 0.15)
    m.turn("X1", 0.2, 0.15)
    m.press()
    m.run(0.1)
    m.press("3", "4")
    m.run(1.03)
    m.press()
    check("takes saved in the last sector", 11 in m.erased)

    n = power_cycle(m, X1=0.2)
    begin = n.sample
    n.run(0.45)
    swing = max(n.history["X1"][begin:]) - min(n.history["X1"][begin:])
    check(f"after a power cycle the take plays: X1 moves over {swing:.2f} V", swing > 2.0)


def stress():
    """Everything that costs time, on top of each other."""
    m = new_module(t1=1.0, t2=0.5, t3=0.5, Y=0.5, X1=0.5, X2=0.5, X3=0.5)
    m.step_samples = 150               # a new scene, every 8 bars, each 0.6 s
    begin = m.sample
    m.press("4")
    for knob in ("t1", "t2", "t3"):
        m.turn(knob, 0.9, 0.05)
    m.press()
    m.press("1")
    m.press("1", "centre")
    m.press()
    for i in range(3):
        m.press("centre")
        m.press("1")
        for knob in ("Y", "X1", "X2", "X3", "t1", "t2", "t3"):
            m.turn(knob, 0.9 if i % 2 else 0.1, 0.03)
        m.press()
    m.run(0.3)
    check(f"{(m.sample - begin) // (128 * m.step_samples)} new scenes came by",
          m.sample - begin >= 2 * 128 * m.step_samples)
    report(m)


def tempo(change=False):
    """A take repeats in sync with the clock, also when the clock changes."""
    m = new_module(X1=0.1)
    m.step_samples = 600               # 800 BPM, to keep the emulation short
    m.run(0.1)
    m.press("1")
    m.turn("X1", 0.9, 0.29)            # about 31 of the 32 steps of 8 beats
    m.turn("X1", 0.1, 0.29)
    m.press()
    released = m.sample
    if change:
        m.step_samples = 900
    m.run(1.9 if change else 1.3)
    h = m.history["X1"]
    rising = [i for i in range(released, len(h)) if h[i - 1] < 2.5 <= h[i]]
    periods = sorted({b - a for a, b in zip(rising, rising[1:])})
    expected = 32 * m.step_samples
    check(f"an 8 beat take, with a 16th every {m.step_samples} samples, repeats every "
          f"{periods} samples, expected {expected}",
          len(periods) > 0 and all(abs(p - expected) <= 0.01 * expected for p in periods))
    quiet = max(abs(h[i] - h[i - 1]) for i in range(released + 3, released + 9000))
    check(f"no jump after the button is let go (largest step {quiet:.2f} V)",
          quiet < 0.6 and len(rising) >= 2)
    report(m)


def tempo_change():
    tempo(True)


def overdub():
    """Button 2 writes the knob into a take that plays; its length stays."""
    m = new_module(X1=0.1)
    m.step_samples = 600
    loop = 32 * m.step_samples
    m.run(0.1)
    m.press("1")
    m.turn("X1", 0.9, 0.29)            # 8 beats: up to 4.5 V and down to 0.5 V
    m.turn("X1", 0.1, 0.29)
    m.press()
    m.run(0.45)
    begin = m.sample
    m.press("2")
    m.turn("X1", 0.5, 0.05)            # 2.5 V
    m.run(0.02)
    lit = "2" in m.lit()
    m.run(0.08)
    let_go = m.sample - begin      # the button is let go here
    m.press()
    end = m.sample
    m.run(1.3)
    h = m.history["X1"]
    check("the light of button 2 is on while a knob is written", lit and "2" not in m.lit())
    again = max(abs(h[i] - h[i + loop]) for i in range(end + 600, end + 600 + loop))
    check(f"after the overdub the take still repeats every {loop} samples "
          f"(largest difference {again:.2f} V)", again < 0.1)
    inside, outside, level = 0.0, 0.0, []
    for s in range(end + loop, end + 2 * loop):
        where = (s - begin) % loop     # place in the loop, from the press on
        old = h[begin - loop + where]
        if 4200 < where < let_go - 160:
            inside = max(inside, abs(h[s] - old))
            level.append(h[s])
        elif end - begin + 1600 < where < loop - 640:
            outside = max(outside, abs(h[s] - old))
    check(f"the part that was overdubbed is {min(level):.2f} to {max(level):.2f} V "
          f"(up to {inside:.2f} V from what it was); the rest moved {outside:.2f} V",
          abs(min(level) - 2.5) < 0.15 and abs(max(level) - 2.5) < 0.15
          and inside > 0.5 and outside < 0.15)
    quiet = max(abs(h[i] - h[i - 1]) for i in range(begin, end + 9000))
    check(f"no jump while overdubbing or after (largest step {quiet:.2f} V)", quiet < 0.1)

    # The centre button, held, with the knob of the channel: the take is gone.
    m.press("centre")
    m.turn("X1", 0.7, 0.05)
    m.press()
    m.run(0.1)
    cleared = m.sample
    m.run(0.65)                        # more than once around what was the loop
    after = h[cleared:m.sample]
    check(f"cleared with the centre button: X1 stays at its knob, "
          f"{min(after):.2f} to {max(after):.2f} V", abs(min(after) - 3.5) < 0.1
          and abs(max(after) - 3.5) < 0.1)
    report(m)


def settings(m):
    return bytes(m.uc.mem_read(FLASH + 0x4000, 0x4000))


def report(m):
    check(f"no block was late; the longest took at most {m.worst} of "
          f"{5 * INSTRUCTIONS_PER_SAMPLE} instructions",
          m.overruns == 0 and m.worst < 5 * INSTRUCTIONS_PER_SAMPLE)


def run(name):
    globals()[name]()
    return check.failed


if __name__ == "__main__":
    with multiprocessing.Pool(6) as pool:
        sys.exit(any(pool.map(run, sys.argv[3:] or [
            "pairing", "takes", "stress", "tempo", "tempo_change", "overdub"])))
