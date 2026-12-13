#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace u110 {
using Bytes = std::vector<std::uint8_t>;
struct RomSpec { std::string id, filename; std::size_t size; std::string sha256; bool allowAliases=false; };
struct RomImage { RomSpec spec; std::filesystem::path path; Bytes bytes; };
Bytes readBounded(const std::filesystem::path&, std::size_t limit);
void validateRom(const RomSpec&, const Bytes&);
struct RomCandidate {
    std::filesystem::path path;
    std::uintmax_t size;
    std::filesystem::file_time_type modified;
    std::uintmax_t device=0,inode=0;
    std::int64_t changedSeconds=0,changedNanoseconds=0;
    bool operator==(const RomCandidate& other) const {
        return path==other.path && size==other.size && modified==other.modified &&
            device==other.device && inode==other.inode && changedSeconds==other.changedSeconds &&
            changedNanoseconds==other.changedNanoseconds;
    }
};
std::vector<RomCandidate> scanRomCandidates(const std::filesystem::path&);
std::vector<RomImage> findRomImages(const std::vector<RomCandidate>&,const std::vector<RomSpec>&);
std::vector<RomImage> findRomImages(const std::filesystem::path&, const std::vector<RomSpec>&);
std::vector<RomImage> loadRoms(const std::filesystem::path&, const std::vector<RomSpec>&);
Bytes assembleWaves(const std::vector<Bytes>& internal);
}
