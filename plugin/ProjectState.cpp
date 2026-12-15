#include "ProjectState.h"
#include "hash.h"
#include <algorithm>
#include <cmath>

namespace u110 {
namespace {
constexpr auto tag = "U110LoaderState";
constexpr auto chipSize = std::tuple_size_v<BootMemory::Chip>;
constexpr auto memorySize = 2 * chipSize;

bool readPatchRam(const juce::XmlElement& xml, std::shared_ptr<const BatteryImage>& memory,
                  std::string& error) {
    const auto encoded = xml.getStringAttribute("patchRam");
    const auto hash = xml.getStringAttribute("patchSha256");
    if (encoded.isEmpty()) {
        if (hash.isEmpty())
            return true;
        error = "Cannot restore invalid patch RAM checksum.";
        return false;
    }
    juce::MemoryOutputStream decoded;
    if (encoded.length() > 24000 || hash.length() != digestCharacters ||
        !juce::Base64::convertFromBase64(decoded, encoded) || decoded.getDataSize() != memorySize) {
        error = "Cannot restore invalid patch RAM.";
        return false;
    }
    const auto* begin = static_cast<const std::uint8_t*>(decoded.getData());
    if (juce::String(sha256(Bytes(begin, begin + memorySize))) != hash) {
        error = "Cannot restore corrupted patch RAM.";
        return false;
    }
    auto patch = std::make_shared<BatteryImage>();
    std::copy_n(begin, chipSize, patch->backup.begin());
    std::copy_n(begin + chipSize, chipSize, patch->external.begin());
    memory = std::move(patch);
    return true;
}
bool readCards(const juce::XmlElement& xml, PcmCardSlots& cards) {
    if (xml.getNumChildElements() > int(cards.size()))
        return false;
    for (auto* child : xml.getChildIterator()) {
        const auto index = child->getStringAttribute("slot");
        const int slot = index.getIntValue();
        if (!child->hasTagName("PcmCard") || child->getNumAttributes() != 4 ||
            child->getNumChildElements() != 0 || slot < 1 || slot > int(cards.size()) ||
            index != juce::String(slot))
            return false;
        auto& card = cards[std::size_t(slot - 1)];
        if (!card.path.empty())
            return false;
        card.path = child->getStringAttribute("path").toStdString();
        card.sha256 = child->getStringAttribute("sha256").toStdString();
        const auto number = child->getStringAttribute("number");
        card.number = unsigned(number.getIntValue());
        if (!validPcmCardPath(card.path) || pcmCardLibrary(card.number).empty() ||
            number != juce::String(card.number) || card.sha256.size() != digestCharacters ||
            card.sha256.find_first_not_of("0123456789abcdef") != std::string::npos)
            return false;
    }
    return true;
}
} // namespace

bool decodeProjectState(const void* data, int size, ProjectState& state, std::string& error) {
    if (!data || size <= 0 || size > projectStateLimit) {
        error = "Cannot restore an invalid loader state.";
        return false;
    }
    const auto xml = juce::AudioProcessor::getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName(tag)) {
        error = "Cannot restore an unsupported loader state.";
        return false;
    }
    constexpr std::array attributeCounts{0, 2, 3, 4, 6, 7};
    const auto rawSchema = xml->getStringAttribute("schema");
    const int schema = rawSchema.getIntValue();
    const auto firmware = xml->getStringAttribute("firmwareVersion");
    const bool hasCards = schema == 7;
    const bool timestamped = schema == 6 || (hasCards && xml->hasAttribute("savedAtMs"));
    const bool hasFirmware = xml->hasAttribute("firmwareVersion");
    if (schema < 1 || schema > latestStateSchema || rawSchema != juce::String(schema) ||
        xml->getNumAttributes() != ((schema >= 6) ? 6 + int(timestamped) + int(hasFirmware)
                                                  : attributeCounts[std::size_t(schema)]) ||
        !xml->hasAttribute("romFolder") || (!hasCards && xml->getNumChildElements() != 0) ||
        ((schema == 5 || (schema >= 6 && hasFirmware)) && !supportedFirmware(firmware.toStdString()))) {
        error = "Cannot restore an unsupported loader state.";
        return false;
    }
    if (schema >= 3) {
        const auto engine = xml->getStringAttribute("engine");
        if (engine != "piano" && engine != "native") {
            error = "Cannot restore unsupported playback engine.";
            return false;
        }
    }
    const double volume = schema == 1 ? 0.75 : xml->getDoubleAttribute("volume", -1);
    if (!std::isfinite(volume) || volume < 0 || volume > 1) {
        error = "Cannot restore invalid volume.";
        return false;
    }
    ProjectState decoded;
    if (schema >= 4 && !readPatchRam(*xml, decoded.memory, error))
        return false;
    decoded.romFolder = xml->getStringAttribute("romFolder").toStdString();
    if (schema >= 5)
        decoded.firmware = firmware.toStdString();
    if (hasCards && !readCards(*xml, decoded.cards)) {
        error = "Cannot restore invalid PCM card slots.";
        return false;
    }
    if (timestamped) {
        const auto saved = xml->getStringAttribute("savedAtMs");
        decoded.savedAtMs = saved.getLargeIntValue();
        if (decoded.savedAtMs <= 0 || saved != juce::String(juce::int64(decoded.savedAtMs))) {
            error = "Cannot restore invalid state timestamp.";
            return false;
        }
    }
    decoded.volume = float(volume);
    state = std::move(decoded);
    return true;
}

void encodeProjectState(const std::string& romFolder, const std::string& firmware, float volume,
                        const BatteryImage* memory, juce::MemoryBlock& destination, std::int64_t savedAtMs,
                        const PcmCardSlots& cards) {
    juce::XmlElement xml(tag);
    const bool hasCards =
        std::any_of(cards.begin(), cards.end(), [](const auto& card) { return !card.path.empty(); });
    // Save the oldest schema that represents every populated field.
    int schema = 4;
    if (!firmware.empty())
        schema = 5;
    if (savedAtMs > 0)
        schema = 6;
    if (hasCards)
        schema = latestStateSchema;
    xml.setAttribute("schema", schema);
    for (unsigned slot = 0; slot < cards.size(); ++slot) {
        const auto& card = cards[slot];
        if (card.path.empty())
            continue;
        auto* child = xml.createNewChildElement("PcmCard");
        child->setAttribute("slot", int(slot + 1));
        child->setAttribute("number", int(card.number));
        child->setAttribute("path", juce::String::fromUTF8(card.path.c_str()));
        child->setAttribute("sha256", juce::String(card.sha256));
    }
    if (savedAtMs > 0)
        xml.setAttribute("savedAtMs", juce::String(juce::int64(savedAtMs)));
    if (!firmware.empty())
        xml.setAttribute("firmwareVersion", juce::String(firmware));
    xml.setAttribute("volume", double(volume));
    xml.setAttribute("romFolder", juce::String::fromUTF8(romFolder.c_str()));
    xml.setAttribute("engine", "native");

    Bytes bytes;
    if (memory) {
        bytes.reserve(memorySize);
        bytes.insert(bytes.end(), memory->backup.begin(), memory->backup.end());
        bytes.insert(bytes.end(), memory->external.begin(), memory->external.end());
    }
    xml.setAttribute("patchRam",
                     bytes.empty() ? juce::String{} : juce::Base64::toBase64(bytes.data(), bytes.size()));
    xml.setAttribute("patchSha256", bytes.empty() ? juce::String{} : juce::String(sha256(bytes)));
    juce::AudioProcessor::copyXmlToBinary(xml, destination);
}
} // namespace u110
