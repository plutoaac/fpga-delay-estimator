#include "traditional_profile.hpp"

#include "pango_graph.hpp"
#include "sha256.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <dlfcn.h>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace pango {
namespace {

constexpr std::uint16_t kInf16 = std::numeric_limits<std::uint16_t>::max();

std::uint32_t read_u32(std::istream& input, const char* field) {
    std::uint32_t value = 0;
    input.read(reinterpret_cast<char*>(&value), sizeof(value));
    if (!input) throw std::runtime_error(std::string("cannot read ") + field);
    return value;
}

struct AxisBounds {
    int lower;
    int upper;
    double upper_weight;
    int upper_numerator;
    int denominator;
};

struct AxisPlan {
    int lower = 0;
    int upper = 0;
    double upper_weight = 0.0;
    int upper_numerator = 0;
    int denominator = 1;
    std::int16_t lower_index = -1;
    std::int16_t upper_index = -1;
};

class ZstdDecompressor {
  public:
    explicit ZstdDecompressor(const std::filesystem::path& profile_path) {
        std::vector<std::filesystem::path> candidates;
        if (const char* environment = std::getenv("PANGO_ZSTD_LIBRARY");
            environment != nullptr) {
            candidates.emplace_back(environment);
        }
        candidates.push_back(
            profile_path.parent_path().parent_path() / "lib" / "libzstd.so.1");
        candidates.push_back(profile_path.parent_path() / "libzstd.so.1");
        candidates.emplace_back("libzstd.so.1");
        candidates.emplace_back("libzstd.so");
        for (const auto& candidate : candidates) {
            handle_ = dlopen(candidate.string().c_str(), RTLD_NOW | RTLD_LOCAL);
            if (handle_ != nullptr) break;
        }
        if (handle_ == nullptr) {
            throw std::runtime_error(
                "PANGOTR5 requires bundled or system libzstd.so.1");
        }
        decompress = symbol<Decompress>("ZSTD_decompress");
        is_error = symbol<IsError>("ZSTD_isError");
        error_name = symbol<ErrorName>("ZSTD_getErrorName");
    }

    ~ZstdDecompressor() {
        if (handle_ != nullptr) dlclose(handle_);
    }
    ZstdDecompressor(const ZstdDecompressor&) = delete;
    ZstdDecompressor& operator=(const ZstdDecompressor&) = delete;

    using Decompress = std::size_t (*)(void*, std::size_t,
                                       const void*, std::size_t);
    using IsError = unsigned (*)(std::size_t);
    using ErrorName = const char* (*)(std::size_t);

    Decompress decompress = nullptr;
    IsError is_error = nullptr;
    ErrorName error_name = nullptr;

  private:
    template <typename Function>
    Function symbol(const char* name) {
        static_assert(std::is_pointer_v<Function>);
        void* address = dlsym(handle_, name);
        if (address == nullptr) {
            throw std::runtime_error(std::string("missing zstd symbol ") + name);
        }
        Function function = nullptr;
        static_assert(sizeof(function) == sizeof(address));
        std::memcpy(&function, &address, sizeof(function));
        return function;
    }

    void* handle_ = nullptr;
};

AxisBounds compressed_bounds(int delta, int maximum, int far_step) {
    const int absolute = std::abs(delta);
    const int step = absolute < 24 ? 1
                    : absolute < 48 ? 2
                    : absolute < 96 ? 4
                                    : far_step;
    const int lower_absolute = (absolute / step) * step;
    const int upper_absolute = std::min(maximum, lower_absolute + step);
    const int denominator = upper_absolute == lower_absolute
                                ? 1
                                : upper_absolute - lower_absolute;
    const int numerator = upper_absolute == lower_absolute
                              ? 0
                              : absolute - lower_absolute;
    const double weight = static_cast<double>(numerator) / denominator;
    const int sign = delta < 0 ? -1 : 1;
    return {sign * lower_absolute, sign * upper_absolute, weight,
            numerator, denominator};
}

} // namespace

struct TraditionalProfile::Impl {
    struct Arrival {
        std::uint16_t slot;
        std::uint16_t delay;
    };

    struct ArrivalGroup {
        std::array<Arrival, 64> values{};
        std::uint8_t count = 0;
    };

    struct QuantizedFrame {
        std::uint32_t tile_width = 0;
        std::uint32_t tile_height = 0;
        std::uint32_t tiles_x = 0;
        std::uint32_t tiles_y = 0;
        std::vector<std::uint16_t> bases;
        std::vector<std::uint8_t> steps;
        std::vector<std::uint8_t> codes;
        std::vector<std::uint32_t> escape_entries;
        std::vector<std::uint16_t> escape_values;
    };

    template <typename T>
    static T consume(const std::vector<std::uint8_t>& bytes,
                     std::size_t& cursor,
                     const char* label) {
        static_assert(std::is_trivially_copyable_v<T>);
        if (cursor > bytes.size() || sizeof(T) > bytes.size() - cursor) {
            throw std::runtime_error(std::string("truncated quantized frame ") + label);
        }
        T value{};
        std::memcpy(&value, bytes.data() + cursor, sizeof(T));
        cursor += sizeof(T);
        return value;
    }

    template <typename T>
    static std::vector<T> consume_vector(const std::vector<std::uint8_t>& bytes,
                                         std::size_t& cursor,
                                         std::size_t count,
                                         const char* label) {
        static_assert(std::is_trivially_copyable_v<T>);
        if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            throw std::runtime_error(std::string("quantized frame size overflow: ") + label);
        }
        const std::size_t size = count * sizeof(T);
        if (cursor > bytes.size() || size > bytes.size() - cursor) {
            throw std::runtime_error(std::string("truncated quantized frame ") + label);
        }
        std::vector<T> values(count);
        if (size != 0) std::memcpy(values.data(), bytes.data() + cursor, size);
        cursor += size;
        return values;
    }

    QuantizedFrame parse_quantized_frame(const std::vector<std::uint8_t>& bytes) const {
        std::size_t cursor = 0;
        QuantizedFrame frame;
        frame.tile_width = consume<std::uint32_t>(bytes, cursor, "tile width");
        frame.tile_height = consume<std::uint32_t>(bytes, cursor, "tile height");
        frame.tiles_x = consume<std::uint32_t>(bytes, cursor, "tiles x");
        frame.tiles_y = consume<std::uint32_t>(bytes, cursor, "tiles y");
        const std::uint32_t base_count =
            consume<std::uint32_t>(bytes, cursor, "base count");
        const std::uint32_t code_count =
            consume<std::uint32_t>(bytes, cursor, "code count");
        const std::uint32_t escape_count =
            consume<std::uint32_t>(bytes, cursor, "escape count");
        if (frame.tile_width == 0 || frame.tile_height == 0) {
            throw std::runtime_error("quantized frame has zero tile size");
        }
        const std::size_t expected_tiles_x =
            (x_axis.size() + frame.tile_width - 1U) / frame.tile_width;
        const std::size_t expected_tiles_y =
            (y_axis.size() + frame.tile_height - 1U) / frame.tile_height;
        const std::size_t expected_bases = slots * expected_tiles_x * expected_tiles_y;
        if (frame.tiles_x != expected_tiles_x || frame.tiles_y != expected_tiles_y ||
            base_count != expected_bases || code_count != entries_per_source) {
            throw std::runtime_error("quantized frame geometry mismatch");
        }
        frame.bases = consume_vector<std::uint16_t>(
            bytes, cursor, base_count, "bases");
        frame.steps = consume_vector<std::uint8_t>(
            bytes, cursor, base_count, "steps");
        frame.codes = consume_vector<std::uint8_t>(
            bytes, cursor, code_count, "codes");
        frame.escape_entries.reserve(escape_count);
        frame.escape_values.reserve(escape_count);
        for (std::uint32_t index = 0; index < escape_count; ++index) {
            const std::uint32_t entry =
                consume<std::uint32_t>(bytes, cursor, "escape entry");
            const std::uint16_t value =
                consume<std::uint16_t>(bytes, cursor, "escape value");
            if (entry >= entries_per_source ||
                (!frame.escape_entries.empty() &&
                 entry <= frame.escape_entries.back())) {
                throw std::runtime_error("invalid quantized escape ordering");
            }
            frame.escape_entries.push_back(entry);
            frame.escape_values.push_back(value);
        }
        if (cursor != bytes.size()) {
            throw std::runtime_error("unexpected trailing quantized frame data");
        }
        return frame;
    }

    Impl(const std::filesystem::path& path,
         const Architecture& architecture,
         const std::filesystem::path& arch_directory)
        : arch(architecture) {
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            throw std::runtime_error("cannot open traditional profile index: " +
                                     path.string());
        }
        std::array<char, 8> magic{};
        input.read(magic.data(), magic.size());
        const std::string_view magic_view(magic.data(), magic.size());
        if (magic_view == "PANGOTR1" || magic_view == "PANGOTR2" ||
            magic_view == "PANGOTR3" || magic_view == "PANGOTR4") {
            throw std::runtime_error(
                "traditional profile is a superseded format or uses incompatible "
                "line-gap semantics; rebuild as PANGOTR5");
        }
        const bool hashed = magic_view == "PANGOTR5";
        const bool compressed = hashed;
        if (!compressed) {
            throw std::runtime_error("invalid traditional profile magic");
        }
        const std::uint32_t version = read_u32(input, "profile version");
        const std::uint32_t width = read_u32(input, "profile width");
        const std::uint32_t height = read_u32(input, "profile height");
        slots = read_u32(input, "profile state slots");
        far_step = static_cast<int>(read_u32(input, "profile far step"));
        const std::uint32_t x_count = read_u32(input, "profile x count");
        const std::uint32_t y_count = read_u32(input, "profile y count");
        sources = read_u32(input, "profile source count");
        origins = read_u32(input, "profile origin count");
        encoding = read_u32(input, "profile encoding");
        if (version != 5U ||
            width != arch.width() || height != arch.height() ||
            slots != arch.search_state_port_count() || far_step <= 0 ||
            x_count == 0 || y_count == 0 || sources == 0 || encoding > 2U) {
            throw std::runtime_error(
                "traditional profile is incompatible with architecture");
        }
        x_axis.resize(x_count);
        y_axis.resize(y_count);
        auto read_axis = [&](std::vector<int>& axis, const char* name) {
            for (int& value : axis) {
                std::int16_t compact = 0;
                input.read(reinterpret_cast<char*>(&compact), sizeof(compact));
                if (!input) {
                    throw std::runtime_error(std::string("cannot read ") + name);
                }
                value = compact;
            }
            if (!std::is_sorted(axis.begin(), axis.end()) ||
                std::adjacent_find(axis.begin(), axis.end()) != axis.end()) {
                throw std::runtime_error(std::string(name) +
                                         " must be strictly sorted");
            }
        };
        read_axis(x_axis, "profile x axis");
        read_axis(y_axis, "profile y axis");
        if (hashed) {
            if (arch_directory.empty()) {
                throw std::runtime_error(
                    "PANGOTR5 requires the architecture directory for hash validation");
            }
            constexpr std::array<const char*, 5> kArchitectureFiles{
                "SRB_Inst.json", "SRB_Port.json", "SRB_Arc.json",
                "SRB_Net.json", "SRB_Gap.json"};
            for (const char* name : kArchitectureFiles) {
                Sha256Digest expected{};
                input.read(reinterpret_cast<char*>(expected.data()),
                           static_cast<std::streamsize>(expected.size()));
                if (!input) {
                    throw std::runtime_error(
                        "truncated PANGOTR5 architecture hash block");
                }
                const Sha256Digest actual = sha256_file(arch_directory / name);
                if (actual != expected) {
                    throw std::runtime_error(
                        std::string("PANGOTR5 architecture hash mismatch: ") + name);
                }
            }
        }
        x_lookup.assign(2 * width - 1, -1);
        y_lookup.assign(2 * height - 1, -1);
        for (std::size_t index = 0; index < x_axis.size(); ++index) {
            const int shifted = x_axis[index] + static_cast<int>(width) - 1;
            if (shifted < 0 || shifted >= static_cast<int>(x_lookup.size())) {
                throw std::runtime_error("profile x-axis sample is out of range");
            }
            x_lookup[shifted] = static_cast<std::int16_t>(index);
        }
        for (std::size_t index = 0; index < y_axis.size(); ++index) {
            const int shifted = y_axis[index] + static_cast<int>(height) - 1;
            if (shifted < 0 || shifted >= static_cast<int>(y_lookup.size())) {
                throw std::runtime_error("profile y-axis sample is out of range");
            }
            y_lookup[shifted] = static_cast<std::int16_t>(index);
        }

        auto build_axis_plans = [&](int maximum,
                                    const std::vector<std::int16_t>& lookup,
                                    std::vector<AxisPlan>& plans) {
            plans.resize(static_cast<std::size_t>(2 * maximum + 1));
            for (int delta = -maximum; delta <= maximum; ++delta) {
                const AxisBounds bounds =
                    compressed_bounds(delta, maximum, far_step);
                AxisPlan plan;
                plan.lower = bounds.lower;
                plan.upper = bounds.upper;
                plan.upper_weight = bounds.upper_weight;
                plan.upper_numerator = bounds.upper_numerator;
                plan.denominator = bounds.denominator;
                const int lower_position = bounds.lower + maximum;
                const int upper_position = bounds.upper + maximum;
                if (lower_position >= 0 &&
                    lower_position < static_cast<int>(lookup.size())) {
                    plan.lower_index = lookup[static_cast<std::size_t>(
                        lower_position)];
                }
                if (upper_position >= 0 &&
                    upper_position < static_cast<int>(lookup.size())) {
                    plan.upper_index = lookup[static_cast<std::size_t>(
                        upper_position)];
                }
                plans[static_cast<std::size_t>(delta + maximum)] = plan;
            }
        };
        build_axis_plans(static_cast<int>(width) - 1, x_lookup, x_plans);
        build_axis_plans(static_cast<int>(height) - 1, y_lookup, y_plans);

        storage_slots=slots;
        e16_active=(encoding==0U && slots==208U);
        if(e16_active) {
            std::array<bool,208> incoming{};
            for(std::uint16_t p=0;p<arch.port_count();++p) {
                auto state=arch.search_state_index(arch.node_from(0,p));
                if(state==kInvalidNode) continue;
                incoming[state%slots]=!arch.reverse_arcs_from(p).empty() || arch.reverse_net_to(p)!=nullptr;
            }
            for(std::size_t slot=0;slot<slots;++slot)
                if(incoming[slot]!=(slot<160U)) throw std::runtime_error("E16 routing-state partition mismatch");
            storage_slots=160;
            auto zero=[](const std::vector<int>& a){auto p=std::find(a.begin(),a.end(),0);if(p==a.end())throw std::runtime_error("E16 missing origin");return std::size_t(p-a.begin());};
            origin_x=zero(x_axis);origin_y=zero(y_axis);
            auto isolated=[](const std::vector<AxisPlan>& plans,std::size_t zero_index){
                const int maximum=int(plans.size()/2);
                for(int d=-maximum;d<=maximum;++d) {
                    const auto& p=plans[d+maximum];
                    if(d!=0 && ((p.lower_index==int(zero_index) && p.denominator-p.upper_numerator>0) ||
                                 (p.upper_index==int(zero_index) && p.upper_numerator>0)))
                        throw std::runtime_error("E16 origin can influence nonzero displacement");
                }
            };
            isolated(x_plans,origin_x);isolated(y_plans,origin_y);
            origin_values.assign(sources*slots,kInf16);
            frame_ports.resize(sources);
        }
        const std::size_t disk_entries_per_source=x_axis.size()*y_axis.size()*slots;
        entries_per_source = x_axis.size() * y_axis.size() * storage_slots;
        source_by_port.assign(arch.port_count(), -1);
        if (encoding == 0U || encoding == 2U) {
            values.resize(static_cast<std::size_t>(sources) * entries_per_source);
        } else {
            quantized_frames.reserve(sources);
        }
        const std::size_t raw_bytes =
            disk_entries_per_source * sizeof(std::uint16_t);
        std::unique_ptr<ZstdDecompressor> zstd;
        std::vector<std::uint8_t> compressed_frame;
        std::vector<std::uint16_t> delta_state_major;
        if (compressed) {
            zstd = std::make_unique<ZstdDecompressor>(path);
            if (encoding == 0U) delta_state_major.resize(disk_entries_per_source);
        }
        if (encoding == 2U) {
            load_sharded_frames(input, *zstd);
        }
        for (std::size_t source = 0; source < (encoding == 2U ? 0U : sources); ++source) {
            const std::uint32_t port = read_u32(input, "profile source port");
            if (port >= source_by_port.size() || source_by_port[port] >= 0) {
                throw std::runtime_error("invalid traditional profile port mapping");
            }
            source_by_port[port] = static_cast<std::int16_t>(source);
            if(e16_active) frame_ports[source]=port;
            const std::uint32_t frame_size =
                read_u32(input, "compressed source frame size");
            if (frame_size == 0) {
                throw std::runtime_error("empty compressed source frame");
            }
            Sha256Digest expected_frame_hash{};
            if (hashed) {
                input.read(reinterpret_cast<char*>(expected_frame_hash.data()),
                           static_cast<std::streamsize>(expected_frame_hash.size()));
                if (!input) {
                    throw std::runtime_error(
                        "truncated PANGOTR5 source frame hash");
                }
            }
            compressed_frame.resize(frame_size);
            input.read(reinterpret_cast<char*>(compressed_frame.data()),
                       static_cast<std::streamsize>(compressed_frame.size()));
            if (!input) {
                throw std::runtime_error("truncated compressed source frame");
            }
            if (hashed &&
                sha256_bytes(compressed_frame.data(), compressed_frame.size()) !=
                    expected_frame_hash) {
                throw std::runtime_error(
                    "PANGOTR5 source frame hash mismatch for port " +
                    std::to_string(port));
            }
            if (encoding == 1U) {
                const std::uint32_t decoded_size =
                    read_u32(input, "quantized source decoded size");
                if (decoded_size == 0U) {
                    throw std::runtime_error("empty decoded quantized source frame");
                }
                std::vector<std::uint8_t> decoded_bytes(decoded_size);
                const std::size_t decoded = zstd->decompress(
                    decoded_bytes.data(), decoded_bytes.size(),
                    compressed_frame.data(), compressed_frame.size());
                if (zstd->is_error(decoded)) {
                    throw std::runtime_error(
                        std::string("zstd decompression failed: ") +
                        zstd->error_name(decoded));
                }
                if (decoded != decoded_bytes.size()) {
                    throw std::runtime_error(
                        "quantized source frame has unexpected decoded size");
                }
                quantized_frames.push_back(parse_quantized_frame(decoded_bytes));
                continue;
            }
            std::uint16_t* destination =
                values.data() + source * entries_per_source;
            const std::size_t decoded = zstd->decompress(
                delta_state_major.data(), raw_bytes,
                compressed_frame.data(), compressed_frame.size());
            if (zstd->is_error(decoded)) {
                throw std::runtime_error(
                    std::string("zstd decompression failed: ") +
                    zstd->error_name(decoded));
            }
            if (decoded != raw_bytes) {
                throw std::runtime_error(
                    "compressed source frame has unexpected decoded size");
            }
            restore_delta_source(delta_state_major.data(), destination);
        }
        if (input.peek() != std::char_traits<char>::eof()) {
            throw std::runtime_error("unexpected trailing traditional profile data");
        }

        if(e16_active && cold_origin_zeros!=34U) throw std::runtime_error("E16 origin exception count mismatch");
        for (std::size_t port = 0; port < source_by_port.size(); ++port) {
            if (source_by_port[port] >= 0) {
                stored_source_port_list.push_back(static_cast<std::uint16_t>(port));
            }
        }

        // A source port that begins with a Net is translated to a persistent
        // search state before the core Profile is queried.  Frames are therefore
        // reusable by every source port with the same normalized state.  The
        // real source coordinate and initial Net delay are still handled below
        // for each individual request.
        std::vector<std::int16_t> frame_by_normalized_slot(slots, -1);
        for (std::size_t port = 0; port < source_by_port.size(); ++port) {
            if (source_by_port[port] < 0) continue;
            const std::int16_t slot =
                normalized_source_slot(static_cast<std::uint16_t>(port));
            if (slot < 0) {
                throw std::runtime_error(
                    "profile source cannot be normalized to a persistent state");
            }
            if (frame_by_normalized_slot[static_cast<std::size_t>(slot)] >= 0) {
                throw std::runtime_error(
                    "multiple profile frames map to one normalized source state");
            }
            frame_by_normalized_slot[static_cast<std::size_t>(slot)] =
                source_by_port[port];
        }
        for (std::size_t port = 0; port < source_by_port.size(); ++port) {
            if (source_by_port[port] >= 0) continue;
            const std::int16_t slot =
                normalized_source_slot(static_cast<std::uint16_t>(port));
            if (slot < 0) continue;
            const std::int16_t frame =
                frame_by_normalized_slot[static_cast<std::size_t>(slot)];
            if (frame >= 0) source_by_port[port] = frame;
        }

        arrival_groups.resize(arch.port_count());
        for (std::uint16_t port = 0; port < arch.port_count(); ++port) {
            ArrivalGroup& group = arrival_groups[port];
            const std::uint32_t state =
                arch.search_state_index(arch.node_from(0, port));
            if (state != kInvalidNode) {
                group.values[group.count++] = {
                    static_cast<std::uint16_t>(state % slots), 0};
            } else {
                for (const Arc& arc : arch.reverse_arcs_from(port)) {
                    const std::uint32_t predecessor = arch.search_state_index(
                        arch.node_from(0, arc.target_port));
                    if (predecessor == kInvalidNode) continue;
                    group.values[group.count++] = {
                        static_cast<std::uint16_t>(predecessor % slots),
                        arc.delay};
                }
            }
            if (group.count > group.values.size()) {
                throw std::runtime_error(
                    "traditional profile target has more than 64 arrivals");
            }
        }
        if(e16_active) {
            origin_arrival_groups=arrival_groups;
            for(auto& group:arrival_groups) {
                const auto original=group;
                group.count=0;
                for(std::size_t i=0;i<original.count;++i)
                    if(original.values[i].slot<160U) group.values[group.count++]=original.values[i];
            }
        }
    }

    void restore_delta_source(const std::uint16_t* encoded,
                              std::uint16_t* destination) {
        constexpr std::size_t kSlotBlock = 32;
        std::array<std::uint16_t, kSlotBlock> previous{};
        for (std::size_t slot_base = 0; slot_base < storage_slots;
             slot_base += kSlotBlock) {
            const std::size_t slot_end =
                std::min(storage_slots, slot_base + kSlotBlock);
            for (std::size_t y = 0; y < y_axis.size(); ++y) {
                previous.fill(0);
                for (std::size_t x = 0; x < x_axis.size(); ++x) {
                    std::uint16_t* output =
                        destination + (y * x_axis.size() + x) * storage_slots + slot_base;
                    for (std::size_t slot = slot_base; slot < slot_end; ++slot) {
                        const std::uint16_t value = encoded[
                            (slot * y_axis.size() + y) * x_axis.size() + x];
                        const std::size_t local = slot - slot_base;
                        const std::uint16_t current =
                            x == 0 ? value
                                   : static_cast<std::uint16_t>(previous[local] + value);
                        output[local] = current;
                        previous[local] = current;
                    }
                }
            }
        }
        if(e16_active) {
            const auto frame=std::size_t(destination-values.data())/entries_per_source;
            auto* origin=origin_values.data()+frame*slots;
            const auto* hot_origin=destination+(origin_y*x_axis.size()+origin_x)*storage_slots;
            std::copy_n(hot_origin,storage_slots,origin);
            const auto source_slot=normalized_source_slot(frame_ports[frame]);
            for(std::size_t slot=160;slot<slots;++slot)for(std::size_t y=0;y<y_axis.size();++y) {
                std::uint16_t previous=0;
                for(std::size_t x=0;x<x_axis.size();++x) {
                    auto v=encoded[(slot*y_axis.size()+y)*x_axis.size()+x];
                    auto value=x==0?v:std::uint16_t(previous+v);previous=value;
                    const bool at_origin=x==origin_x&&y==origin_y;
                    if(at_origin)origin[slot]=value;
                    if(value!=kInf16) {
                        if(!at_origin || value!=0 || int(slot)!=source_slot)throw std::runtime_error("E16 non-origin source-only value");
                        ++cold_origin_zeros;
                    }
                }
            }
        }
    }

    void load_sharded_frames(std::istream& input, ZstdDecompressor& zstd) {
        std::vector<std::uint32_t> ports(sources);
        for (std::uint32_t& port : ports) {
            port = read_u32(input, "sharded profile source port");
            if (port >= source_by_port.size() || source_by_port[port] >= 0) {
                throw std::runtime_error("invalid sharded profile port mapping");
            }
            source_by_port[port] = static_cast<std::int16_t>(&port - ports.data());
        }
        const std::uint32_t chunk_count = read_u32(input, "profile chunk count");
        if (chunk_count == 0U || chunk_count > sources) {
            throw std::runtime_error("invalid profile chunk count");
        }
        std::size_t source_cursor = 0;
        std::vector<std::uint8_t> compressed;
        for (std::uint32_t chunk = 0; chunk < chunk_count; ++chunk) {
            const std::uint32_t chunk_sources =
                read_u32(input, "profile chunk source count");
            const std::uint32_t compressed_size =
                read_u32(input, "profile chunk compressed size");
            const std::uint32_t decoded_size =
                read_u32(input, "profile chunk decoded size");
            if (chunk_sources == 0U || source_cursor + chunk_sources > sources ||
                compressed_size == 0U ||
                decoded_size != chunk_sources * entries_per_source *
                                    sizeof(std::uint16_t)) {
                throw std::runtime_error("invalid profile chunk geometry");
            }
            Sha256Digest expected{};
            input.read(reinterpret_cast<char*>(expected.data()), expected.size());
            if (!input) throw std::runtime_error("truncated profile chunk hash");
            compressed.resize(compressed_size);
            input.read(reinterpret_cast<char*>(compressed.data()), compressed.size());
            if (!input) throw std::runtime_error("truncated profile chunk");
            if (sha256_bytes(compressed.data(), compressed.size()) != expected) {
                throw std::runtime_error("PANGOTR5 profile chunk hash mismatch");
            }
            std::vector<std::uint16_t> decoded(
                static_cast<std::size_t>(chunk_sources) * entries_per_source);
            const std::size_t restored = zstd.decompress(
                decoded.data(), decoded_size, compressed.data(), compressed.size());
            if (zstd.is_error(restored)) {
                throw std::runtime_error(std::string("zstd decompression failed: ") +
                                         zstd.error_name(restored));
            }
            if (restored != decoded_size) {
                throw std::runtime_error("profile chunk decoded size mismatch");
            }
            for (std::size_t local = 0; local < chunk_sources; ++local) {
                restore_delta_source(
                    decoded.data() + local * entries_per_source,
                    values.data() + (source_cursor + local) * entries_per_source);
            }
            source_cursor += chunk_sources;
        }
        if (source_cursor != sources) {
            throw std::runtime_error("profile chunks do not cover all sources");
        }
    }

    std::int16_t frame_for(std::uint16_t port) const {
        if (port >= source_by_port.size()) return -1;
        return source_by_port[port];
    }

    std::int16_t normalized_source_slot(std::uint16_t port) const {
        const std::uint32_t direct =
            arch.search_state_index(arch.node_from(0, port));
        if (direct != kInvalidNode) {
            return static_cast<std::int16_t>(direct % slots);
        }
        const NetRule* rule = arch.net_from(port);
        if (rule == nullptr) return -1;
        const std::uint32_t normalized =
            arch.search_state_index(arch.node_from(0, rule->target_port));
        return normalized == kInvalidNode
                   ? -1
                   : static_cast<std::int16_t>(normalized % slots);
    }

    ProfilePredictionDiagnostics predict_origin(const PreparedQuery& q,std::size_t frame) const {
        const auto& arrivals=origin_arrival_groups[q.target_port];
        const auto* row=origin_values.data()+frame*slots;
        std::uint32_t best=kInfiniteDelay;std::uint8_t complete=0;
        for(std::size_t i=0;i<arrivals.count;++i) {
            const auto& a=arrivals.values[i];const auto v=row[a.slot];
            if(v==kInf16)continue;
            ++complete;best=std::min(best,std::uint32_t(v)+a.delay);
        }
        if(best==kInfiniteDelay)return {};
        return {std::uint32_t(std::uint64_t(best)+q.initial_delay+q.line_delay),0,1,complete};
    }

    std::uint16_t value_at(std::size_t frame,
                           std::size_t x,
                           std::size_t y,
                           std::size_t slot) const {
        const std::size_t entry = (y * x_axis.size() + x) * storage_slots + slot;
        if (encoding == 0U || encoding == 2U) {
            return values[frame * entries_per_source + entry];
        }
        const QuantizedFrame& packed = quantized_frames.at(frame);
        const std::uint8_t code = packed.codes[entry];
        if (code == 255U) return kInf16;
        if (code == 254U) {
            const auto iter = std::lower_bound(
                packed.escape_entries.begin(), packed.escape_entries.end(),
                static_cast<std::uint32_t>(entry));
            if (iter == packed.escape_entries.end() || *iter != entry) {
                throw std::runtime_error("quantized escape entry is missing");
            }
            return packed.escape_values[static_cast<std::size_t>(
                iter - packed.escape_entries.begin())];
        }
        const std::size_t tile_x = x / packed.tile_width;
        const std::size_t tile_y = y / packed.tile_height;
        const std::size_t tile =
            (slot * packed.tiles_y + tile_y) * packed.tiles_x + tile_x;
        const std::uint32_t value =
            static_cast<std::uint32_t>(packed.bases[tile]) +
            static_cast<std::uint32_t>(code) * (1U << packed.steps[tile]);
        return static_cast<std::uint16_t>(
            std::min<std::uint32_t>(value, kInf16 - 1U));
    }

    std::uint32_t predict_delay(const PreparedQuery& query) const {
        if (query.source == query.target) return 0;
        if (!query.source_net_reachable) return kInfiniteDelay;
        const std::int16_t source_frame = frame_for(query.source_port);
        if (source_frame < 0) return kInfiniteDelay;
        if(e16_active && query.dx==0 && query.dy==0) return predict_origin(query,source_frame).delay;

        const AxisPlan& bx = x_plans[static_cast<std::size_t>(
            query.dx + static_cast<int>(arch.width()) - 1)];
        const AxisPlan& by = y_plans[static_cast<std::size_t>(
            query.dy + static_cast<int>(arch.height()) - 1)];
        const bool exact_binary_weights =
            bx.denominator > 0 && by.denominator > 0 &&
            ((bx.denominator & (bx.denominator - 1)) == 0) &&
            ((by.denominator & (by.denominator - 1)) == 0);

        // Production PANGOTR5 frames are exact uint16 surfaces.  This is the
        // same rational interpolation and arrival selection as predict(), but
        // it deliberately omits spread, corner-count and complete-arrival
        // bookkeeping.  Rare non-binary boundary cells and experimental
        // encodings keep using the historical diagnostic implementation.
        if ((encoding == 0U || encoding == 2U) && exact_binary_weights) {
            struct RawCorner {
                const std::uint16_t* row = nullptr;
                std::uint16_t weight = 0;
            };
            struct AccumulatedArrival {
                std::uint64_t numerator = 0;
                std::uint32_t used_weight = 0;
            };

            const std::array<int, 2> x_weight{
                bx.denominator - bx.upper_numerator, bx.upper_numerator};
            const std::array<int, 2> y_weight{
                by.denominator - by.upper_numerator, by.upper_numerator};
            const std::uint32_t full_weight = static_cast<std::uint32_t>(
                bx.denominator * by.denominator);
            const std::uint16_t* frame_values =
                values.data() + static_cast<std::size_t>(source_frame) *
                                    entries_per_source;
            std::array<RawCorner, 4> corners{};
            std::size_t active_corners = 0;
            for (std::size_t xi = 0; xi < 2; ++xi) {
                for (std::size_t yi = 0; yi < 2; ++yi) {
                    const int integer_weight = x_weight[xi] * y_weight[yi];
                    if (integer_weight == 0) continue;
                    const int x = xi == 0 ? bx.lower_index : bx.upper_index;
                    const int y = yi == 0 ? by.lower_index : by.upper_index;
                    if (x < 0 || y < 0) continue;
                    corners[active_corners++] = {
                        frame_values +
                            (static_cast<std::size_t>(y) * x_axis.size() +
                             static_cast<std::size_t>(x)) * storage_slots,
                        static_cast<std::uint16_t>(integer_weight)};
                }
            }

            auto accumulate = [&](const Arrival& arrival) {
                AccumulatedArrival result;
                for (std::size_t corner = 0; corner < active_corners; ++corner) {
                    const std::uint16_t value =
                        corners[corner].row[arrival.slot];
                    if (value == kInf16) continue;
                    result.numerator +=
                        static_cast<std::uint64_t>(corners[corner].weight) * value;
                    result.used_weight += corners[corner].weight;
                }
                return result;
            };
            auto finish = [&](std::uint64_t candidate_numerator,
                              std::uint32_t candidate_denominator) {
                const std::uint64_t total_numerator =
                    candidate_numerator +
                    (static_cast<std::uint64_t>(query.initial_delay) +
                     query.line_delay) *
                        candidate_denominator;
                return static_cast<std::uint32_t>(
                    (2U * total_numerator + candidate_denominator) /
                    (2U * candidate_denominator));
            };

            const ArrivalGroup& arrivals = arrival_groups[query.target_port];
            if (arrivals.count == 1U) {
                const Arrival& arrival = arrivals.values[0];
                std::uint64_t numerator = 0;
                std::uint32_t used_weight = 0;
                for (std::size_t corner = 0; corner < active_corners; ++corner) {
                    const std::uint16_t value =
                        corners[corner].row[arrival.slot];
                    if (value == kInf16) continue;
                    numerator += static_cast<std::uint64_t>(
                        corners[corner].weight) * value;
                    used_weight += corners[corner].weight;
                }
                if (used_weight == 0U) return kInfiniteDelay;
                return finish(
                    numerator +
                        static_cast<std::uint64_t>(arrival.delay) *
                            used_weight,
                    used_weight);
            }

            std::uint64_t best_numerator = 0;
            std::uint32_t best_denominator = 1;
            std::uint64_t partial_numerator = 0;
            std::uint32_t partial_denominator = 1;
            bool have_best = false;
            bool have_partial = false;
            for (std::size_t index = 0; index < arrivals.count; ++index) {
                const Arrival& arrival = arrivals.values[index];
                const AccumulatedArrival accumulated = accumulate(arrival);
                if (accumulated.used_weight == 0U) continue;
                const std::uint64_t candidate_numerator =
                    accumulated.numerator +
                    static_cast<std::uint64_t>(arrival.delay) *
                        accumulated.used_weight;
                if (accumulated.used_weight == full_weight) {
                    if (!have_best ||
                        candidate_numerator * best_denominator <
                            best_numerator * accumulated.used_weight) {
                        have_best = true;
                        best_numerator = candidate_numerator;
                        best_denominator = accumulated.used_weight;
                    }
                } else if (!have_partial ||
                           candidate_numerator * partial_denominator <
                               partial_numerator * accumulated.used_weight) {
                    have_partial = true;
                    partial_numerator = candidate_numerator;
                    partial_denominator = accumulated.used_weight;
                }
            }
            if (have_best) return finish(best_numerator, best_denominator);
            if (have_partial) {
                return finish(partial_numerator, partial_denominator);
            }
            return kInfiniteDelay;
        }

        return predict(query).delay;
    }

    ProfilePredictionDiagnostics predict(const PreparedQuery& query) const {
        if (query.source == query.target) return {0, 0, 4, 1};
        if (!query.source_net_reachable) return {};
        const std::uint16_t source_port = query.source_port;
        const std::int16_t source_frame = frame_for(source_port);
        if (source_frame < 0) return {};
        if(e16_active && query.dx==0 && query.dy==0) return predict_origin(query,source_frame);
        const int dx_value = query.dx;
        const int dy_value = query.dy;
        const AxisPlan& bx = x_plans[static_cast<std::size_t>(
            dx_value + static_cast<int>(arch.width()) - 1)];
        const AxisPlan& by = y_plans[static_cast<std::size_t>(
            dy_value + static_cast<int>(arch.height()) - 1)];
        const std::array<int, 2> dx{bx.lower, bx.upper};
        const std::array<int, 2> dy{by.lower, by.upper};
        const std::array<double, 2> wx{1.0 - bx.upper_weight, bx.upper_weight};
        const std::array<double, 2> wy{1.0 - by.upper_weight, by.upper_weight};

        const std::uint16_t target_port = query.target_port;
        const ArrivalGroup& arrival_group = arrival_groups[target_port];
        const Arrival* arrivals = arrival_group.values.data();
        const std::size_t arrival_count = arrival_group.count;

        // The production PANGOTR5 encodings keep exact uint16 values in
        // [source][y][x][slot] order.  All interpolation steps are powers of
        // two (1/2/4/far_step=8), so the four bilinear weights have a small
        // common integer denominator.  Accumulating those integer numerators
        // is mathematically identical to the old double pipeline, while
        // avoiding five 64-entry scratch arrays and their per-query clears.
        // Keep the original path below for experimental quantized frames and
        // for non-power-of-two compatible profiles.
        // The final partial interval at an array boundary can be shorter than
        // far_step (for this architecture it can have denominator 5 or 7).
        // Keep the legacy double arithmetic for those rare non-binary cells so
        // the historical byte-for-byte rounding contract is preserved.
        const bool exact_binary_weights =
            bx.denominator > 0 && by.denominator > 0 &&
            ((bx.denominator & (bx.denominator - 1)) == 0) &&
            ((by.denominator & (by.denominator - 1)) == 0);
        if ((encoding == 0U || encoding == 2U) && exact_binary_weights) {
            struct RawCorner {
                const std::uint16_t* row = nullptr;
                std::uint16_t weight = 0;
            };
            struct AccumulatedArrival {
                std::uint64_t numerator = 0;
                std::uint32_t used_weight = 0;
                std::uint16_t minimum = kInf16;
                std::uint16_t maximum = 0;
                std::uint8_t corners = 0;
            };

            const std::array<int, 2> x_weight{
                bx.denominator - bx.upper_numerator, bx.upper_numerator};
            const std::array<int, 2> y_weight{
                by.denominator - by.upper_numerator, by.upper_numerator};
            const std::uint32_t full_weight = static_cast<std::uint32_t>(
                bx.denominator * by.denominator);
            const std::uint16_t* frame_values =
                values.data() + static_cast<std::size_t>(source_frame) *
                                    entries_per_source;
            std::array<RawCorner, 4> corners{};
            std::size_t active_corners = 0;
            for (std::size_t xi = 0; xi < 2; ++xi) {
                for (std::size_t yi = 0; yi < 2; ++yi) {
                    const int integer_weight = x_weight[xi] * y_weight[yi];
                    if (integer_weight == 0) continue;
                    const int x = xi == 0 ? bx.lower_index : bx.upper_index;
                    const int y = yi == 0 ? by.lower_index : by.upper_index;
                    if (x < 0 || y < 0) continue;
                    corners[active_corners++] = {
                        frame_values +
                            (static_cast<std::size_t>(y) * x_axis.size() +
                             static_cast<std::size_t>(x)) * storage_slots,
                        static_cast<std::uint16_t>(integer_weight)};
                }
            }

            auto accumulate = [&](const Arrival& arrival) {
                AccumulatedArrival result;
                for (std::size_t corner = 0; corner < active_corners; ++corner) {
                    const std::uint16_t value =
                        corners[corner].row[arrival.slot];
                    if (value == kInf16) continue;
                    result.numerator +=
                        static_cast<std::uint64_t>(corners[corner].weight) * value;
                    result.used_weight += corners[corner].weight;
                    result.minimum = std::min(result.minimum, value);
                    result.maximum = std::max(result.maximum, value);
                    ++result.corners;
                }
                return result;
            };
            auto finish = [&](std::uint64_t candidate_numerator,
                              std::uint32_t candidate_denominator,
                              std::uint16_t minimum,
                              std::uint16_t maximum,
                              std::uint8_t valid_corners,
                              std::uint8_t complete_arrivals) {
                const std::uint64_t total_numerator =
                    candidate_numerator +
                    (static_cast<std::uint64_t>(query.initial_delay) +
                     query.line_delay) *
                        candidate_denominator;
                // All delays are non-negative.  This is llround() expressed
                // exactly for a rational numerator/denominator.
                const std::uint64_t rounded =
                    (2U * total_numerator + candidate_denominator) /
                    (2U * candidate_denominator);
                const std::uint16_t spread = minimum == kInf16
                                                 ? 0
                                                 : static_cast<std::uint16_t>(
                                                       maximum - minimum);
                return ProfilePredictionDiagnostics{
                    static_cast<std::uint32_t>(rounded), spread,
                    valid_corners, complete_arrivals};
            };

            if (arrival_count == 1U) {
                const AccumulatedArrival accumulated = accumulate(arrivals[0]);
                if (accumulated.used_weight == 0U) return {};
                const std::uint64_t candidate_numerator =
                    accumulated.numerator +
                    static_cast<std::uint64_t>(arrivals[0].delay) *
                        accumulated.used_weight;
                return finish(candidate_numerator, accumulated.used_weight,
                              accumulated.minimum, accumulated.maximum,
                              accumulated.corners,
                              accumulated.used_weight == full_weight ? 1U : 0U);
            }

            std::uint64_t best_numerator = 0;
            std::uint32_t best_denominator = 1;
            std::uint64_t partial_numerator = 0;
            std::uint32_t partial_denominator = 1;
            std::uint16_t best_minimum = kInf16;
            std::uint16_t best_maximum = 0;
            std::uint16_t partial_minimum = kInf16;
            std::uint16_t partial_maximum = 0;
            std::uint8_t best_corners = 0;
            std::uint8_t partial_corners = 0;
            std::uint8_t complete_arrivals = 0;
            bool have_best = false;
            bool have_partial = false;
            for (std::size_t arrival_index = 0;
                 arrival_index < arrival_count; ++arrival_index) {
                const Arrival& arrival = arrivals[arrival_index];
                const AccumulatedArrival accumulated = accumulate(arrival);
                if (accumulated.used_weight == 0U) continue;
                const std::uint64_t candidate_numerator =
                    accumulated.numerator +
                    static_cast<std::uint64_t>(arrival.delay) *
                        accumulated.used_weight;
                if (accumulated.used_weight == full_weight) {
                    ++complete_arrivals;
                    if (!have_best ||
                        candidate_numerator * best_denominator <
                            best_numerator * accumulated.used_weight) {
                        have_best = true;
                        best_numerator = candidate_numerator;
                        best_denominator = accumulated.used_weight;
                        best_minimum = accumulated.minimum;
                        best_maximum = accumulated.maximum;
                        best_corners = accumulated.corners;
                    }
                } else if (!have_partial ||
                           candidate_numerator * partial_denominator <
                               partial_numerator * accumulated.used_weight) {
                    have_partial = true;
                    partial_numerator = candidate_numerator;
                    partial_denominator = accumulated.used_weight;
                    partial_minimum = accumulated.minimum;
                    partial_maximum = accumulated.maximum;
                    partial_corners = accumulated.corners;
                }
            }
            if (have_best) {
                return finish(best_numerator, best_denominator,
                              best_minimum, best_maximum, best_corners,
                              complete_arrivals);
            }
            if (have_partial) {
                return finish(partial_numerator, partial_denominator,
                              partial_minimum, partial_maximum,
                              partial_corners, 0U);
            }
            return {};
        }

        std::array<double, 64> sums{};
        std::array<double, 64> used_weights{};
        std::array<std::uint16_t, 64> minimum_values{};
        std::array<std::uint16_t, 64> maximum_values{};
        std::array<std::uint8_t, 64> corner_counts{};
        minimum_values.fill(kInf16);
        for (std::size_t xi = 0; xi < 2; ++xi) {
            for (std::size_t yi = 0; yi < 2; ++yi) {
                const double weight = wx[xi] * wy[yi];
                if (weight == 0.0) continue;
                const int shifted_x =
                    dx[xi] + static_cast<int>(arch.width()) - 1;
                const int shifted_y =
                    dy[yi] + static_cast<int>(arch.height()) - 1;
                if (shifted_x < 0 || shifted_y < 0 ||
                    shifted_x >= static_cast<int>(x_lookup.size()) ||
                    shifted_y >= static_cast<int>(y_lookup.size())) continue;
                const int x = x_lookup[shifted_x];
                const int y = y_lookup[shifted_y];
                if (x < 0 || y < 0) continue;
                for (std::size_t arrival = 0;
                 arrival < arrival_count; ++arrival) {
                    const std::uint16_t value =
                        value_at(static_cast<std::size_t>(source_frame),
                                 static_cast<std::size_t>(x),
                                 static_cast<std::size_t>(y),
                                 arrivals[arrival].slot);
                    if (value == kInf16) continue;
                    sums[arrival] += weight * value;
                    used_weights[arrival] += weight;
                    minimum_values[arrival] = std::min(minimum_values[arrival], value);
                    maximum_values[arrival] = std::max(maximum_values[arrival], value);
                    if (corner_counts[arrival] !=
                        std::numeric_limits<std::uint8_t>::max()) {
                        ++corner_counts[arrival];
                    }
                }
            }
        }
        double best = std::numeric_limits<double>::infinity();
        double partial_best = std::numeric_limits<double>::infinity();
        std::size_t best_arrival = arrival_count;
        std::size_t partial_best_arrival = arrival_count;
        std::uint8_t complete_arrivals = 0;
        for (std::size_t arrival = 0; arrival < arrival_count; ++arrival) {
            if (used_weights[arrival] >= 0.999999) {
                ++complete_arrivals;
                const double candidate = sums[arrival] / used_weights[arrival] +
                                         arrivals[arrival].delay;
                if (candidate < best) {
                    best = candidate;
                    best_arrival = arrival;
                }
            } else if (used_weights[arrival] > 0.0) {
                const double candidate = sums[arrival] / used_weights[arrival] +
                                         arrivals[arrival].delay;
                if (candidate < partial_best) {
                    partial_best = candidate;
                    partial_best_arrival = arrival;
                }
            }
        }
        if (!std::isfinite(best)) {
            best = partial_best;
            best_arrival = partial_best_arrival;
        }
        if (!std::isfinite(best) || best_arrival == arrival_count) return {};
        const std::uint32_t delay = static_cast<std::uint32_t>(std::llround(
            std::max(0.0, best + query.initial_delay + query.line_delay)));
        const std::uint16_t spread = minimum_values[best_arrival] == kInf16
                                         ? 0
                                         : static_cast<std::uint16_t>(
                                               maximum_values[best_arrival] -
                                               minimum_values[best_arrival]);
        return {delay, spread, corner_counts[best_arrival], complete_arrivals};
    }

    ProfilePredictionDiagnostics predict(std::uint32_t source,
                                         std::uint32_t target) const {
        PreparedQuery query;
        query.source = source;
        query.target = target;
        query.source_port = arch.port_from_node(source);
        query.target_port = arch.port_from_node(target);
        std::tie(query.source_x, query.source_y) = arch.coordinates(source);
        std::tie(query.target_x, query.target_y) = arch.coordinates(target);
        if (arch.search_state_index(source) == kInvalidNode) {
            const std::size_t cell = arch.cell_from_node(source);
            const NetRule* rule = arch.net_from(query.source_port);
            if (rule == nullptr) return {};
            const std::uint32_t destination =
                arch.net_destination(cell, rule->slot);
            if (destination == kInvalidNode) return {};
            std::tie(query.source_x, query.source_y) = arch.coordinates(destination);
            query.initial_delay = arch.net_delay(cell, rule->slot);
        }
        query.dx = query.target_x - query.source_x;
        query.dy = query.target_y - query.source_y;
        query.line_delay = arch.line_crossing_delay(
            query.source_x, query.source_y,
            query.target_x, query.target_y);
        return predict(query);
    }

    std::size_t memory_bytes() const {
        std::size_t quantized_bytes = 0;
        for (const QuantizedFrame& frame : quantized_frames) {
            quantized_bytes += frame.bases.capacity() * sizeof(std::uint16_t) +
                               frame.steps.capacity() * sizeof(std::uint8_t) +
                               frame.codes.capacity() * sizeof(std::uint8_t) +
                               frame.escape_entries.capacity() * sizeof(std::uint32_t) +
                               frame.escape_values.capacity() * sizeof(std::uint16_t);
        }
        return (origin_values.capacity()+frame_ports.capacity())*sizeof(std::uint16_t) +
               origin_arrival_groups.capacity()*sizeof(ArrivalGroup) +
               values.capacity() * sizeof(std::uint16_t) + quantized_bytes +
               source_by_port.capacity() * sizeof(std::int16_t) +
               stored_source_port_list.capacity() * sizeof(std::uint16_t) +
               (x_axis.capacity() + y_axis.capacity()) * sizeof(int) +
               (x_lookup.capacity() + y_lookup.capacity()) *
                   sizeof(std::int16_t) +
               (x_plans.capacity() + y_plans.capacity()) * sizeof(AxisPlan);
    }

    const Architecture& arch;
    std::size_t slots = 0;
    std::size_t storage_slots = 0,origin_x=0,origin_y=0;
    bool e16_active=false;
    std::uint32_t cold_origin_zeros=0;
    std::vector<std::uint16_t> origin_values,frame_ports;
    std::vector<ArrivalGroup> origin_arrival_groups;
    int far_step = 8;
    std::size_t sources = 0;
    std::size_t origins = 0;
    std::uint32_t encoding = 0;
    std::size_t entries_per_source = 0;
    std::vector<int> x_axis;
    std::vector<int> y_axis;
    std::vector<std::int16_t> x_lookup;
    std::vector<std::int16_t> y_lookup;
    std::vector<AxisPlan> x_plans;
    std::vector<AxisPlan> y_plans;
    std::vector<std::int16_t> source_by_port;
    std::vector<std::uint16_t> stored_source_port_list;
    std::vector<std::uint16_t> values;
    std::vector<QuantizedFrame> quantized_frames;
    std::vector<ArrivalGroup> arrival_groups;
};

TraditionalProfile::TraditionalProfile(const std::filesystem::path& path,
                                       const Architecture& architecture,
                                       const std::filesystem::path& arch_directory)
    : impl_(std::make_unique<Impl>(path, architecture, arch_directory)) {}

TraditionalProfile::~TraditionalProfile() = default;
TraditionalProfile::TraditionalProfile(TraditionalProfile&&) noexcept = default;
TraditionalProfile& TraditionalProfile::operator=(TraditionalProfile&&) noexcept = default;

std::uint32_t TraditionalProfile::predict(std::uint32_t source,
                                           std::uint32_t target) const {
    return impl_->predict(source, target).delay;
}

ProfilePredictionDiagnostics TraditionalProfile::predict_diagnostics(
    std::uint32_t source, std::uint32_t target) const {
    return impl_->predict(source, target);
}

std::uint32_t TraditionalProfile::predict_delay(
    const PreparedQuery& query) const {
    return impl_->predict_delay(query);
}

ProfilePredictionDiagnostics TraditionalProfile::predict_diagnostics(
    const PreparedQuery& query) const {
    return impl_->predict(query);
}

std::size_t TraditionalProfile::memory_bytes() const {
    return impl_->memory_bytes();
}

std::size_t TraditionalProfile::source_count() const {
    return impl_->sources;
}

std::size_t TraditionalProfile::origin_count() const {
    return impl_->origins;
}

std::vector<std::uint16_t> TraditionalProfile::source_ports() const {
    std::vector<std::uint16_t> result;
    result.reserve(impl_->sources);
    for (std::size_t port = 0; port < impl_->source_by_port.size(); ++port) {
        if (impl_->source_by_port[port] >= 0) {
            result.push_back(static_cast<std::uint16_t>(port));
        }
    }
    return result;
}

std::vector<std::uint16_t> TraditionalProfile::stored_source_ports() const {
    return impl_->stored_source_port_list;
}

} // namespace pango
