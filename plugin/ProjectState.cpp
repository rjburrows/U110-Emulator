#include "ProjectState.h"
#include "hash.h"
#include <algorithm>
#include <cmath>

namespace u110 {
namespace {
constexpr auto tag = "U110LoaderState";
constexpr auto chipSize = std::tuple_size_v<BootMemory::Chip>;
constexpr auto memorySize = 2 * chipSize;

// One immutable contract per historical writer. Migrate directly to ProjectState,
// independent of the defaults chosen for a newly created instrument.
enum class Field { absent, optional, required };
struct StateSchema {
    bool volume, engine, ram;
    Field firmware, timestamp;
    bool cards;
};
constexpr StateSchema schemas[] = {
    {false, false, false, Field::absent,   Field::absent,   false}, // 1
    {true,  false, false, Field::absent,   Field::absent,   false}, // 2
    {true,  true,  false, Field::absent,   Field::absent,   false}, // 3
    {true,  true,  true,  Field::absent,   Field::absent,   false}, // 4
    {true,  true,  true,  Field::required, Field::absent,   false}, // 5
    {true,  true,  true,  Field::optional, Field::required, false}, // 6
    {true,  true,  true,  Field::optional, Field::optional, true},  // 7
};
static_assert(std::size(schemas) == latestStateSchema, "Define the new state migration");

bool accepts(Field rule, bool present) {
    return rule == Field::optional || present == (rule == Field::required);
}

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
    const auto rawSchema = xml->getStringAttribute("schema");
    const int schema = rawSchema.getIntValue();
    if (schema < 1 || schema > latestStateSchema || rawSchema != juce::String(schema)) {
        error = schema > latestStateSchema ? "This state requires a newer U-110 Emulator."
                                           : "Cannot restore an unsupported loader state.";
        return false;
    }
    const auto& format = schemas[schema - 1];
    const auto firmware = xml->getStringAttribute("firmwareVersion");
    const bool timestamped = xml->hasAttribute("savedAtMs");
    const bool hasFirmware = xml->hasAttribute("firmwareVersion");
    const int attributes = 2 + format.volume + format.engine + 2 * format.ram + timestamped + hasFirmware;
    if (xml->getNumAttributes() != attributes || !xml->hasAttribute("romFolder") ||
        xml->hasAttribute("volume") != format.volume || xml->hasAttribute("engine") != format.engine ||
        xml->hasAttribute("patchRam") != format.ram || xml->hasAttribute("patchSha256") != format.ram ||
        !accepts(format.firmware, hasFirmware) || !accepts(format.timestamp, timestamped) ||
        (!format.cards && xml->getNumChildElements() != 0)) {
        error = "Saved state fields do not match the declared format.";
        return false;
    }
    if (hasFirmware && !supportedFirmware(firmware.toStdString())) {
        error = "Saved state requires unsupported firmware.";
        return false;
    }
    if (format.engine) {
        const auto engine = xml->getStringAttribute("engine");
        if (engine != "piano" && engine != "native") {
            error = "Cannot restore unsupported playback engine.";
            return false;
        }
    }
    const double volume = format.volume ? xml->getDoubleAttribute("volume", -1) : 0.75;
    if (!std::isfinite(volume) || volume < 0 || volume > 1) {
        error = "Cannot restore invalid volume.";
        return false;
    }
    ProjectState decoded;
    if (format.ram && !readPatchRam(*xml, decoded.memory, error))
        return false;
    decoded.romFolder = xml->getStringAttribute("romFolder").toStdString();
    if (hasFirmware)
        decoded.firmware = firmware.toStdString();
    if (format.cards && !readCards(*xml, decoded.cards)) {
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
        schema = 7;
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
