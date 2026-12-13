#pragma once
#include "roms.h"
namespace u110 {
inline std::vector<RomSpec> catalog() { return {
{"firmware","roland_u110_pgm_(15179960).bin",65536,"b9e60aaf39ccaf5032855ca00344561830f332b1b1fca3fc986743cd31c0409a"},
{"wave0","roland_t110_u110_u220_waverom0.bin",524288,"45b9985957fb2109759c2358dac41c9f451f2da48f0a0ccbe2f39c597d748617"},
{"wave1","roland_t110_u110_u220_waverom1.bin",524288,"c9511904c41823ce024629892be56bd9b2ffaf1c774a13521642add0e92b9762"},
{"wave2","roland_t110_u110_u220_waverom2.bin",524288,"b5fe5ab6844f9f5d2131bae77f4741aafc62386174a6aec8d1cf22433f4d5036"},
{"wave3","roland_t110_u110_u220_waverom3.bin",524288,"38863ca237af77ede27f26b6f8bb53c10477939d796c7306fd900ae124f60aa9"},
}; }
inline RomSpec firmware200() {
    return {"firmware-2.00","U110v200.BIN",65536,
            "6e38724cd66a86fc8116042e5ac1b373cd2a4360ac086cce05e70b645e8ace4e",true};
}
}
