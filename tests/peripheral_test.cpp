#include "mcs96_quiet_step.h"
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Peripheral scheduling mismatch");
}

void prepare(Mcs96Cpu& cpu) {
    cpu.busRead8 = [](auto) { return Mcs96Cpu::u8(0xfd); }; // NOP
    cpu.reset();
    cpu.run(2);
}

void compare(unsigned mask, int due) {
    Mcs96Cpu fast, reference;
    for (auto* cpu : {&fast, &reference}) {
        prepare(*cpu);
        cpu->hso_active = Mcs96Cpu::u8(mask);
        const auto now = cpu->totalCycles();
        for (int slot = 0; slot < 8; ++slot) {
            cpu->hso_info[slot].command = 8;
            cpu->hso_info[slot].fire_at = slot == due ? now : now + 1000;
        }
        const bool expired = due >= 0 && (mask & (1u << due));
        require(u110::peripheralsQuiet(*cpu) == !expired);
    }
    // Both budgets finish exactly one NOP. Two ticks always takes the
    // original scheduling path. Compare the register effects at the boundary.
    require(fast.run(1) == reference.run(2));
    require(fast.pc() == reference.pc() && fast.totalCycles() == reference.totalCycles() &&
            fast.hso_active == reference.hso_active && fast.ios0 == reference.ios0 &&
            fast.ios1 == reference.ios1);
}
}

int main() {
    for (unsigned mask = 0; mask < 256; ++mask)
        for (int due = -1; due < 8; ++due)
            compare(mask, due);
    Mcs96Cpu cpu;
    prepare(cpu);
    const auto now = cpu.totalCycles();
    for (auto* timer : {&cpu.timer1_overflow_at, &cpu.serial_send_timer, &cpu.ad_done}) {
        const auto saved = *timer;
        *timer = now + 1;
        require(u110::peripheralsQuiet(cpu));
        *timer = now;
        require(!u110::peripheralsQuiet(cpu));
        *timer = now - 1;
        require(!u110::peripheralsQuiet(cpu));
        *timer = saved;
    }
    cpu.ios0 |= 0x80;
    require(!u110::peripheralsQuiet(cpu));
    cpu.run(1);
    require(cpu.hso_active == 1 && !(cpu.ios0 & 0x80));
    std::cout << "PASS: 2304 HSO cases, timer, UART, ADC and hold register\n";
}
