#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace u110 {
std::string sha256(const std::vector<std::uint8_t>& bytes);
}
