#pragma once
#include <cstdint>
#include <optional>
#include <stdexcept>
namespace u110 {
// Service notes PDF pp.6,13,16: READ0..5 are separate grounded switches;
// READ6/7 are unused inputs. RA5/RA6 pull all eight inputs up to +5 V.
// SW SELECT0..3 is a separate A0/A1 decoder, not a button-row multiplexer.
struct PanelInputs {
    enum Button : unsigned { Part=0, Edit=1, Left=2, Right=3, Dec=4, Inc=5 };
    std::uint8_t pressed=0;
    std::uint64_t reads=0;
    void set(Button button,bool down) {
        if (unsigned(button)>5) throw std::out_of_range("Unknown panel button");
        const auto bit=std::uint8_t(1u<<unsigned(button));
        pressed=down?std::uint8_t(pressed|bit):std::uint8_t(pressed&~bit);
    }
    std::optional<std::uint8_t> read(std::uint16_t address) {
        if (address<0x1300 || address>0x13ff) return {};
        ++reads;
        return std::uint8_t(~(pressed&0x3f));
    }
};
}
