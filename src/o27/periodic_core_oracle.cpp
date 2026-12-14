#include "periodic_core_oracle.hpp"

#include "pango_graph.hpp"
#include "sha256.hpp"

#include <array>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace pango {
namespace {

constexpr std::array<char, 8> kMagic{'P', 'A', 'N', 'G', 'O', 'P', 'C', '2'};
constexpr std::array<const char*, 5> kArchitectureFiles{
    "SRB_Inst.json", "SRB_Port.json", "SRB_Arc.json",
    "SRB_Net.json", "SRB_Gap.json"};

void write_u32(std::ostream& output, std::uint32_t value) {
    std::array<char, 4> bytes{
        static_cast<char>(value), static_cast<char>(value >> 8U),
        static_cast<char>(value >> 16U), static_cast<char>(value >> 24U)};
    output.write(bytes.data(), bytes.size());
}

void write_u16(std::ostream& output, std::uint16_t value) {
    const std::array<char, 2> bytes{
        static_cast<char>(value), static_cast<char>(value >> 8U)};
    output.write(bytes.data(), bytes.size());
}

void write_u64(std::ostream& output, std::uint64_t value) {
    std::array<char, 8> bytes{};
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        bytes[index] = static_cast<char>(value >> (8U * index));
    }
    output.write(bytes.data(), bytes.size());
}

std::uint32_t read_u32(std::istream& input, const char* label) {
    std::array<unsigned char, 4> bytes{};
    input.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    if (!input) throw std::runtime_error(std::string("truncated ") + label);
    return static_cast<std::uint32_t>(bytes[0]) |
           (static_cast<std::uint32_t>(bytes[1]) << 8U) |
           (static_cast<std::uint32_t>(bytes[2]) << 16U) |
           (static_cast<std::uint32_t>(bytes[3]) << 24U);
}

std::uint16_t read_u16(std::istream& input, const char* label) {
    std::array<unsigned char, 2> bytes{};
    input.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    if (!input) throw std::runtime_error(std::string("truncated ") + label);
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(bytes[0]) |
        (static_cast<std::uint16_t>(bytes[1]) << 8U));
}

std::uint64_t read_u64(std::istream& input, const char* label) {
    std::array<unsigned char, 8> bytes{};
    input.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    if (!input) throw std::runtime_error(std::string("truncated ") + label);
    std::uint64_t value = 0;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        value |= static_cast<std::uint64_t>(bytes[index]) << (8U * index);
    }
    return value;
}

std::uint64_t expected_entries(std::size_t sources, std::size_t targets) {
    return static_cast<std::uint64_t>(sources) * targets * 4ULL *
           PeriodicCoreOracle::kXPeriod * PeriodicCoreOracle::kYPeriod;
}

} // namespace

PeriodicCoreOracle::PeriodicCoreOracle(
    const std::filesystem::path& path,
    const std::filesystem::path& arch_directory) {
    if (arch_directory.empty()) {
        throw std::runtime_error(
            "periodic core oracle requires an architecture directory");
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open periodic core oracle: " + path.string());
    }
    std::array<char, 8> magic{};
    input.read(magic.data(), magic.size());
    const std::uint32_t version = read_u32(input, "periodic oracle version");
    const std::uint32_t source_classes =
        read_u32(input, "periodic oracle source classes");
    const std::uint32_t target_classes =
        read_u32(input, "periodic oracle target classes");
    const std::uint32_t x_period = read_u32(input, "periodic oracle x period");
    const std::uint32_t y_period = read_u32(input, "periodic oracle y period");
    const std::uint32_t anchor_qx = read_u32(input, "periodic oracle x anchor");
    const std::uint32_t anchor_qy = read_u32(input, "periodic oracle y anchor");
    const std::uint64_t entry_count =
        read_u64(input, "periodic oracle entry count");
    const std::uint32_t entry_bytes =
        read_u32(input, "periodic oracle entry size");
    if (!input || magic != kMagic || version != 2U || x_period != kXPeriod ||
        y_period != kYPeriod || anchor_qx != kAnchorQx ||
        anchor_qy != kAnchorQy || entry_bytes != sizeof(std::uint32_t) ||
        source_classes == 0 || target_classes == 0 ||
        entry_count != expected_entries(source_classes, target_classes)) {
        throw std::runtime_error("invalid PANGOPC2 header: " + path.string());
    }
    for (const char* name : kArchitectureFiles) {
        Sha256Digest expected{};
        input.read(reinterpret_cast<char*>(expected.data()), expected.size());
        if (!input || sha256_file(arch_directory / name) != expected) {
            throw std::runtime_error(
                std::string("periodic oracle architecture hash mismatch: ") +
                name);
        }
    }
    source_classes_ = source_classes;
    target_classes_ = target_classes;
    source_slots_.resize(source_classes_);
    target_ports_.resize(target_classes_);
    for (std::uint16_t& slot : source_slots_) {
        slot = read_u16(input, "periodic oracle source mapping");
    }
    for (std::uint16_t& port : target_ports_) {
        port = read_u16(input, "periodic oracle target mapping");
    }
    Sha256Digest expected_payload{};
    input.read(reinterpret_cast<char*>(expected_payload.data()),
               expected_payload.size());
    if (!input) throw std::runtime_error("truncated periodic oracle hash");
    if (entry_count >
        std::numeric_limits<std::size_t>::max() / sizeof(std::uint32_t)) {
        throw std::runtime_error("periodic core oracle is too large");
    }
    entries_.resize(static_cast<std::size_t>(entry_count));
    input.read(reinterpret_cast<char*>(entries_.data()),
               static_cast<std::streamsize>(entries_.size() * sizeof(std::uint32_t)));
    if (!input) throw std::runtime_error("truncated periodic core oracle");
    if (sha256_bytes(entries_.data(),
                     entries_.size() * sizeof(std::uint32_t)) !=
        expected_payload) {
        throw std::runtime_error("periodic core oracle payload hash mismatch");
    }
    payload_sha256_ = expected_payload;
    char trailing = 0;
    if (input.read(&trailing, 1)) {
        throw std::runtime_error("periodic core oracle has trailing data");
    }
}

std::size_t PeriodicCoreOracle::index(std::size_t source_class,
                                      std::size_t target_class,
                                      int quadrant,
                                      int rx,
                                      int ry) const {
    return (((source_class * target_classes_ + target_class) * 4U +
             static_cast<std::size_t>(quadrant)) * kXPeriod +
            static_cast<std::size_t>(rx)) * kYPeriod +
           static_cast<std::size_t>(ry);
}

std::uint32_t PeriodicCoreOracle::predict(std::size_t source_class,
                                          std::size_t target_class,
                                          int dx,
                                          int dy) const {
    return predict(prepare(source_class, target_class, dx, dy));
}

PeriodicCoreOracle::PreparedLookup PeriodicCoreOracle::prepare(
    std::size_t source_class,
    std::size_t target_class,
    int dx,
    int dy) const {
    if (source_class >= source_classes_ || target_class >= target_classes_) {
        return {};
    }
    const std::uint32_t raw_x = static_cast<std::uint32_t>(dx);
    const std::uint32_t raw_y = static_cast<std::uint32_t>(dy);
    const std::uint32_t abs_x = dx < 0 ? 0U - raw_x : raw_x;
    const std::uint32_t abs_y = dy < 0 ? 0U - raw_y : raw_y;
    const int quadrant = (dx >= 0 ? 1 : 0) | (dy >= 0 ? 2 : 0);
    const std::size_t raw_index = index(
        source_class, target_class, quadrant,
        static_cast<int>(abs_x % kXPeriod),
        static_cast<int>(abs_y % kYPeriod));
    if (raw_index >= PreparedLookup::kInvalidIndex) return {};
    return {static_cast<std::uint32_t>(raw_index),
            static_cast<std::int16_t>(
                static_cast<std::int64_t>(abs_x / kXPeriod) - kAnchorQx),
            static_cast<std::int16_t>(
                static_cast<std::int64_t>(abs_y / kYPeriod) - kAnchorQy)};
}

std::uint32_t PeriodicCoreOracle::predict(
    const PreparedLookup& lookup) const {
    if (!lookup.valid() || lookup.entry_index >= entries_.size()) {
        return kInfiniteDelay;
    }
    const std::uint32_t packed = entries_[lookup.entry_index];
    const std::uint16_t anchor = static_cast<std::uint16_t>(packed);
    if (anchor == kFallbackAnchor) return kInfiniteDelay;
    const auto x_correction = static_cast<std::int8_t>(packed >> 16U);
    const auto y_correction = static_cast<std::int8_t>(packed >> 24U);
    const std::int64_t value = static_cast<std::int64_t>(anchor) +
        static_cast<std::int64_t>(lookup.x_periods_from_anchor) *
            (250 + static_cast<int>(x_correction)) +
        static_cast<std::int64_t>(lookup.y_periods_from_anchor) *
            (125 + static_cast<int>(y_correction));
    return value < 0 || value >= static_cast<std::int64_t>(kInfiniteDelay)
               ? kInfiniteDelay
               : static_cast<std::uint32_t>(value);
}

PeriodicCoreOracle::Prediction PeriodicCoreOracle::predict_with_payload(
    const PreparedLookup& lookup) const {
    Prediction result;
    if (!lookup.valid() || lookup.entry_index >= entries_.size()) {
        return result;
    }
    const std::uint32_t packed = entries_[lookup.entry_index];
    result.anchor = static_cast<std::uint16_t>(packed);
    if (result.anchor == kFallbackAnchor) return result;
    result.x_correction = static_cast<std::int8_t>(packed >> 16U);
    result.y_correction = static_cast<std::int8_t>(packed >> 24U);
    const std::int64_t value = static_cast<std::int64_t>(result.anchor) +
        static_cast<std::int64_t>(lookup.x_periods_from_anchor) *
            (250 + static_cast<int>(result.x_correction)) +
        static_cast<std::int64_t>(lookup.y_periods_from_anchor) *
            (125 + static_cast<int>(result.y_correction));
    if (value >= 0 && value < static_cast<std::int64_t>(kInfiniteDelay)) {
        result.delay = static_cast<std::uint32_t>(value);
    }
    return result;
}

void PeriodicCoreOracle::prefetch(std::size_t source_class,
                                  std::size_t target_class,
                                  int dx,
                                  int dy) const {
    prefetch(prepare(source_class, target_class, dx, dy));
}

void PeriodicCoreOracle::prefetch(const PreparedLookup& lookup) const {
    if (!lookup.valid() || lookup.entry_index >= entries_.size()) return;
#if defined(__GNUC__) || defined(__clang__)
    __builtin_prefetch(entries_.data() + lookup.entry_index, 0, 1);
#else
    (void)lookup;
#endif
}

std::size_t PeriodicCoreOracle::memory_bytes() const {
    return entries_.capacity() * sizeof(std::uint32_t) +
           (source_slots_.capacity() + target_ports_.capacity()) *
               sizeof(std::uint16_t);
}

std::uint16_t PeriodicCoreOracle::source_slot_for_class(
    std::size_t source_class) const {
    if (source_class >= source_slots_.size()) {
        throw std::out_of_range("periodic oracle source class out of range");
    }
    return source_slots_[source_class];
}

std::uint16_t PeriodicCoreOracle::target_port_for_class(
    std::size_t target_class) const {
    if (target_class >= target_ports_.size()) {
        throw std::out_of_range("periodic oracle target class out of range");
    }
    return target_ports_[target_class];
}

std::uint32_t PeriodicCoreOracle::pack_entry(std::uint16_t anchor,
                                             std::int8_t x_correction,
                                             std::int8_t y_correction) {
    return static_cast<std::uint32_t>(anchor) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(x_correction))
            << 16U) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(y_correction))
            << 24U);
}

void PeriodicCoreOracle::write(const std::filesystem::path& path,
                               const std::filesystem::path& arch_directory,
                               const std::vector<std::uint16_t>& source_slots,
                               const std::vector<std::uint16_t>& target_ports,
                               const std::vector<std::uint32_t>& entries) {
    const std::size_t source_classes = source_slots.size();
    const std::size_t target_classes = target_ports.size();
    const std::uint64_t count = expected_entries(source_classes, target_classes);
    if (entries.size() != count ||
        source_classes > std::numeric_limits<std::uint32_t>::max() ||
        target_classes > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("invalid periodic core oracle dimensions");
    }
    if (arch_directory.empty()) {
        throw std::runtime_error(
            "periodic core oracle writer requires architecture directory");
    }
    const std::filesystem::path temporary = path.string() + ".tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("cannot create periodic core oracle");
    output.write(kMagic.data(), kMagic.size());
    write_u32(output, 2U);
    write_u32(output, static_cast<std::uint32_t>(source_classes));
    write_u32(output, static_cast<std::uint32_t>(target_classes));
    write_u32(output, kXPeriod);
    write_u32(output, kYPeriod);
    write_u32(output, kAnchorQx);
    write_u32(output, kAnchorQy);
    write_u64(output, count);
    write_u32(output, sizeof(std::uint32_t));
    for (const char* name : kArchitectureFiles) {
        const Sha256Digest hash = sha256_file(arch_directory / name);
        output.write(reinterpret_cast<const char*>(hash.data()), hash.size());
    }
    for (const std::uint16_t slot : source_slots) write_u16(output, slot);
    for (const std::uint16_t port : target_ports) write_u16(output, port);
    const Sha256Digest payload_hash = sha256_bytes(
        entries.data(), entries.size() * sizeof(std::uint32_t));
    output.write(reinterpret_cast<const char*>(payload_hash.data()),
                 payload_hash.size());
    output.write(reinterpret_cast<const char*>(entries.data()),
                 static_cast<std::streamsize>(entries.size() * sizeof(std::uint32_t)));
    output.close();
    if (!output) throw std::runtime_error("failed writing periodic core oracle");
    std::filesystem::rename(temporary, path);
}

} // namespace pango
