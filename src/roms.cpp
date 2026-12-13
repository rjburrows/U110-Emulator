#include "roms.h"
#include "hash.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>
#if defined(__unix__) || defined(__APPLE__)
#include <sys/stat.h>
#endif

namespace u110 {
Bytes readBounded(const std::filesystem::path& path, std::size_t limit) {
    if (limit > 0x80000) throw std::runtime_error("ROM read limit exceeds 512 KiB");
    if (!std::filesystem::is_regular_file(path)) throw std::runtime_error("Not a regular file: " + path.string());
    if (std::filesystem::file_size(path)>limit) throw std::runtime_error("ROM exceeds size limit: " + path.string());
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read ROM: " + path.string());
    Bytes bytes(limit+1);
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (in.bad()) throw std::runtime_error("ROM read failed: " + path.string());
    bytes.resize(static_cast<std::size_t>(in.gcount()));
    if (bytes.size()>limit) throw std::runtime_error("ROM grew beyond size limit: " + path.string());
    return bytes;
}
void validateRom(const RomSpec& spec, const Bytes& bytes) {
    if (bytes.size()!=spec.size) throw std::runtime_error("Wrong size for " + spec.id + ": expected " + std::to_string(spec.size) + ", got " + std::to_string(bytes.size()));
    if (sha256(bytes)!=spec.sha256) throw std::runtime_error("SHA-256 mismatch for " + spec.id);
}
std::vector<RomCandidate> scanRomCandidates(const std::filesystem::path& dir) {
    if (!std::filesystem::is_directory(dir)) throw std::runtime_error("ROM directory does not exist: " + dir.string());
    std::vector<RomCandidate> candidates;
    for (const auto& entry:std::filesystem::directory_iterator(dir)) {
        auto extension=entry.path().extension().string();
        std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return char(std::tolower(c));});
        if((extension!=".bin" && extension!=".rom") || !entry.is_regular_file())continue;
        if(candidates.size()>=128)throw std::runtime_error("Too many ROM candidates (maximum 128)");
        RomCandidate candidate{entry.path(),entry.file_size(),entry.last_write_time()};
#if defined(__unix__) || defined(__APPLE__)
        struct stat info{};
        if(::stat(candidate.path.c_str(),&info)!=0)
            throw std::runtime_error("Cannot inspect ROM: "+candidate.path.string());
        candidate.device=info.st_dev;
        candidate.inode=info.st_ino;
#if defined(__APPLE__)
        candidate.changedSeconds=info.st_ctimespec.tv_sec;
        candidate.changedNanoseconds=info.st_ctimespec.tv_nsec;
#else
        candidate.changedSeconds=info.st_ctim.tv_sec;
        candidate.changedNanoseconds=info.st_ctim.tv_nsec;
#endif
#endif
        candidates.push_back(std::move(candidate));
    }
    std::sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){return a.path<b.path;});
    return candidates;
}
std::vector<RomImage> findRomImages(const std::filesystem::path& dir,const std::vector<RomSpec>& specs) {
    return findRomImages(scanRomCandidates(dir),specs);
}
std::vector<RomImage> findRomImages(const std::vector<RomCandidate>& candidates,const std::vector<RomSpec>& specs) {
    std::vector<RomImage> images;
    for(const auto& candidate:candidates) {
        const auto& path=candidate.path;
        const auto filename=path.filename();
        for(const auto& spec:specs)
            if(filename==spec.filename && candidate.size!=spec.size)
                throw std::runtime_error("Wrong size for "+spec.id+": expected "+std::to_string(spec.size)+", got "+std::to_string(candidate.size));
        if(std::none_of(specs.begin(),specs.end(),[&](const auto& spec){return candidate.size==spec.size;}))continue;
        auto bytes=readBounded(path,0x80000);
        const auto digest=sha256(bytes);
        for (const auto& spec:specs) {
            if (filename==spec.filename) {
                if (bytes.size()!=spec.size) throw std::runtime_error("Wrong size for " + spec.id + ": expected " + std::to_string(spec.size) + ", got " + std::to_string(bytes.size()));
                if (digest!=spec.sha256) throw std::runtime_error("SHA-256 mismatch for " + spec.id);
            }
            if (bytes.size()==spec.size && digest==spec.sha256) {
                if (std::any_of(images.begin(),images.end(),[&](const auto& r){return r.spec.id==spec.id;})) {
                    if(spec.allowAliases) break;
                    throw std::runtime_error("Duplicate ROM for " + spec.id);
                }
                images.push_back({spec,path,std::move(bytes)});
                break;
            }
        }
    }
    return images;
}
std::vector<RomImage> loadRoms(const std::filesystem::path& dir, const std::vector<RomSpec>& specs) {
    auto images=findRomImages(dir,specs);
    std::vector<RomImage> ordered;
    for (const auto& spec:specs) {
        auto found=std::find_if(images.begin(),images.end(),[&](const auto& r){return r.spec.id==spec.id;});
        if (found==images.end()) throw std::runtime_error("Missing required ROM " + spec.id + " (expected " + spec.filename + "; renamed files must match its SHA-256)");
        ordered.push_back(std::move(*found));
    }
    return ordered;
}
Bytes assembleWaves(const std::vector<Bytes>& internal) {
    if (internal.size()!=4) throw std::runtime_error("Four internal wave ROMs required");
    Bytes mapped(0x400000,0xff); // card-slot bytes are placeholders, NOT card presence/read semantics
    for (unsigned i=0;i<4;++i) {
        if (internal[i].size()!=0x80000) throw std::runtime_error("Internal wave ROM must be 512 KiB");
        std::copy(internal[i].begin(),internal[i].end(),mapped.begin()+i*0x100000);
    }
    return mapped;
}
}
