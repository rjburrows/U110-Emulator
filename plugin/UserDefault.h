#pragma once
#include "ProjectState.h"
#include "hash.h"

namespace u110::startup {
struct DefaultInfo {
    bool exists = false, valid = false, enabled = false;
    juce::int64 savedAt = 0;
    std::string fingerprint;
    juce::String problem;
    bool matches(const DefaultInfo& other) const {
        return exists == other.exists && fingerprint == other.fingerprint;
    }
};

// Mode and project bytes are covered by one digest. Invalid snapshots still
// have an identity so a stale confirmation cannot delete a newer repair.
class UserDefault {
    juce::File file;
    static constexpr int envelopeBytes = digestCharacters + 1;

  public:
    UserDefault(const juce::File& settings, const std::string& revision) {
        if (settings != juce::File{} && supportedFirmware(revision))
            file = settings.getSiblingFile("Defaults")
                       .getChildFile("U110-" + juce::String(revision) + ".defaultstate");
    }
    const juce::File& path() const { return file; }
    DefaultInfo read(const std::string& revision, ProjectState& sound) const {
        return inspect(file, revision, &sound);
    }
    DefaultInfo identity() const { return inspect(file, {}, nullptr); }

    static DefaultInfo inspect(const juce::File& source, const std::string& revision, ProjectState* sound) {
        DefaultInfo info;
        if (source == juce::File{} || !source.exists())
            return info;
        info.exists = true;
        const auto fail = [&](juce::String reason) {
            info.problem = std::move(reason);
            return info;
        };
        juce::FileInputStream stream(source);
        const auto length = source.getSize();
        info.fingerprint =
            std::to_string(length) + ":" + std::to_string(source.getLastModificationTime().toMilliseconds());
        if (!stream.openedOk())
            return fail("Cannot open default: " + stream.getStatus().getErrorMessage());
        if (length > projectStateLimit + envelopeBytes)
            return fail("Default exceeds the size limit.");
        if (length <= 0)
            return fail("Default file is empty.");
        Bytes bytes(static_cast<std::size_t>(length), 0);
        if (stream.read(bytes.data(), int(length)) != length || !stream.isExhausted() ||
            stream.getStatus().failed())
            return fail("Could not read the complete default.");
        info.fingerprint = sha256(bytes);
        if (!sound)
            return info;
        if (length <= envelopeBytes)
            return fail("Default file is truncated.");
        const std::string digest(bytes.end() - digestCharacters, bytes.end());
        bytes.resize(bytes.size() - digestCharacters);
        if (bytes.front() > 1 || sha256(bytes) != digest)
            return fail("Default checksum failed.");
        std::string error;
        ProjectState decoded;
        if (!decodeProjectState(bytes.data() + 1, int(bytes.size() - 1), decoded, error))
            return fail(juce::String(error));
        if (decoded.firmware != revision)
            return fail("Default firmware does not match " + juce::String(revision) + ".");
        if (!decoded.memory || decoded.savedAtMs <= 0 || !decoded.romFolder.empty())
            return fail("Default has invalid memory or metadata.");
        *sound = std::move(decoded);
        info.valid = true;
        info.enabled = bytes.front() == 1;
        info.savedAt = sound->savedAtMs;
        return info;
    }

    juce::String write(const ProjectState& sound, bool enable, DefaultInfo* result = nullptr) const {
        if (file == juce::File{})
            return "Unsupported firmware.";
        const auto folder = file.getParentDirectory().createDirectory();
        if (folder.failed())
            return "Cannot create the default folder: " + folder.getErrorMessage();
        juce::MemoryBlock state;
        encodeProjectState({}, sound.firmware, sound.volume, sound.memory.get(), state, sound.savedAtMs,
                           sound.cards);
        const auto* data = static_cast<const std::uint8_t*>(state.getData());
        Bytes bytes;
        bytes.reserve(state.getSize() + envelopeBytes);
        bytes.push_back(std::uint8_t(enable));
        bytes.insert(bytes.end(), data, data + state.getSize());
        const auto digest = sha256(bytes);
        bytes.insert(bytes.end(), digest.begin(), digest.end());
        juce::TemporaryFile temp(file);
        {
            juce::FileOutputStream out(temp.getFile());
            if (!out.openedOk() || !out.write(bytes.data(), bytes.size()))
                return "Cannot write the default: " + out.getStatus().getErrorMessage();
            out.flush();
            if (out.getStatus().failed())
                return "Cannot flush the default: " + out.getStatus().getErrorMessage();
        }
        ProjectState verified;
        auto info = inspect(temp.getFile(), sound.firmware, &verified);
        if (!info.valid || info.fingerprint != sha256(bytes))
            return "Default verification failed. " + info.problem;
        if (!temp.overwriteTargetFileWithTemporary())
            return "Could not replace the default. Check folder permissions and available disk space.";
        if (result)
            *result = std::move(info);
        return {};
    }
};
} // namespace u110::startup
