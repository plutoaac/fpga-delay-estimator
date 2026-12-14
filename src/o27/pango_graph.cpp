#include "pango_graph.hpp"
#ifdef P40_PACKED_PORT_KEYS
#include "p40_port_key.hpp"
#endif

#include "minijson.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <charconv>
#include <chrono>
#include <cstring>
#include <functional>
#include <limits>
#include <queue>
#include <stdexcept>
#include <tuple>
#include <unordered_map>

namespace pango {
namespace {

template <typename T>
T checked_integer(const minijson::Value& value, const std::string& field) {
    const auto number = value.as_integer();
    if (number < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
        number > static_cast<std::int64_t>(std::numeric_limits<T>::max())) {
        throw std::runtime_error("integer out of range for field " + field);
    }
    return static_cast<T>(number);
}

std::uint16_t require_port(const std::unordered_map<std::string, std::uint16_t>& ids,
                           const std::string& name,
                           const std::string& context) {
    const auto iter = ids.find(name);
    if (iter == ids.end()) {
        throw std::runtime_error("unknown port " + name + " in " + context);
    }
    return iter->second;
}

bool crosses_boundary(int first, int second, int site) {
    // Final official semantics: Line.site=N names the coordinate immediately
    // to the left/below the gap.  For example site=3 lies between 3 and 4.
    return std::min(first, second) <= site && site < std::max(first, second);
}

bool segment_intersects_closed_interval(int first, int second, int lower, int upper) {
    return std::min(first, second) <= upper && std::max(first, second) >= lower;
}

std::string_view trim_view(std::string_view input) {
#ifdef P13_FAST_INPUT
    const auto is_trim = [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n';
    };
    if (!input.empty() && !is_trim(input.front()) && !is_trim(input.back())) {
        return input;
    }
#endif
    const auto first = input.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = input.find_last_not_of(" \t\r\n");
    return input.substr(first, last - first + 1);
}

// Monotone integer priority queue for non-negative uint32_t Dijkstra keys.
// Bucket 0 holds keys equal to the last pop; the other 32 buckets are selected
// by the most significant bit in key XOR last.
class RadixHeap32 {
  public:
    using Item = std::pair<std::uint32_t, std::uint32_t>;

    [[nodiscard]] bool empty() const { return size_ == 0; }

    void emplace(std::uint32_t key, std::uint32_t node) {
        assert(key >= last_);
        buckets_[bucket_index(key, last_)].emplace_back(key, node);
        ++size_;
    }

    [[nodiscard]] const Item& top() {
        pull_min_bucket();
        return buckets_[0].back();
    }

    void pop() {
        pull_min_bucket();
        buckets_[0].pop_back();
        --size_;
    }

  private:
    [[nodiscard]] static std::size_t bucket_index(std::uint32_t key,
                                                   std::uint32_t last) {
        const std::uint32_t differing = key ^ last;
        if (differing == 0) {
            return 0;
        }
#if defined(__GNUC__) || defined(__clang__)
        return static_cast<std::size_t>(32U - __builtin_clz(differing));
#else
        std::size_t result = 0;
        for (std::uint32_t value = differing; value != 0; value >>= 1U) {
            ++result;
        }
        return result;
#endif
    }

    void pull_min_bucket() {
        if (!buckets_[0].empty()) {
            return;
        }
        std::size_t source_bucket = 1;
        while (buckets_[source_bucket].empty()) {
            ++source_bucket;
        }
        const auto& source = buckets_[source_bucket];
        last_ = std::min_element(source.begin(), source.end(),
                                 [](const Item& left, const Item& right) {
                                     return left.first < right.first;
                                 })
                    ->first;
        for (const Item& item : source) {
            buckets_[bucket_index(item.first, last_)].push_back(item);
        }
        buckets_[source_bucket].clear();
    }

    std::array<std::vector<Item>, 33> buckets_;
    std::size_t size_ = 0;
    std::uint32_t last_ = 0;
};

#if defined(PANGO_EXACT_BINARY_HEAP)
using ExactQueue = std::priority_queue<
    std::pair<std::uint32_t, std::uint32_t>,
    std::vector<std::pair<std::uint32_t, std::uint32_t>>,
    std::greater<std::pair<std::uint32_t, std::uint32_t>>>;
#else
using ExactQueue = RadixHeap32;
#endif

int parse_nonnegative_int(std::string_view text, std::string_view endpoint) {
    int value = -1;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size() || value < 0) {
        throw std::runtime_error("invalid endpoint coordinate: " + std::string(endpoint));
    }
    return value;
}

std::uint64_t hash_port_name(std::string_view text) {
#ifdef P13_FAST_INPUT
    if (text.size() <= 8U) {
        // Exact in-bounds loads, including non-null-terminated string_views.
        // Hash collisions still go through the existing full-name comparison.
        std::uint64_t packed = 0;
        if (text.size() >= 4U) {
            std::uint32_t first = 0, last = 0;
            std::memcpy(&first, text.data(), 4);
            std::memcpy(&last, text.data() + text.size() - 4U, 4);
            packed = first | (static_cast<std::uint64_t>(last) <<
                              ((text.size() - 4U) * 8U));
        } else {
            for (std::size_t i = 0; i < text.size(); ++i) {
                packed |= static_cast<std::uint64_t>(
                    static_cast<unsigned char>(text[i])) << (i * 8U);
            }
        }
        packed ^= text.size() * 0x9e3779b97f4a7c15ULL;
        packed ^= packed >> 33U;
        packed *= 0xff51afd7ed558ccdULL;
        packed ^= packed >> 33U;
        return packed;
    }
#endif
    std::uint64_t hash = 1469598103934665603ULL;
    for (const unsigned char character : text) {
        hash ^= character;
        hash *= 1099511628211ULL;
    }
    return hash;
}

} // namespace

Architecture::Architecture(const std::filesystem::path& arch_directory,
                           bool precompute_exact_transitions) {
    load_instances(arch_directory / "SRB_Inst.json");
    load_ports(arch_directory / "SRB_Port.json");
    load_arcs(arch_directory / "SRB_Arc.json");
    load_nets(arch_directory / "SRB_Net.json");
    load_gaps(arch_directory / "SRB_Gap.json");

    std::size_t block_area = 0;
    for (const auto& block : block_gaps_) {
        block_area += static_cast<std::size_t>(block.right - block.left + 1) *
                      static_cast<std::size_t>(block.upper - block.lower + 1);
    }
    const std::size_t missing = width_ * height_ - instance_count_;
    if (missing != block_area) {
        throw std::runtime_error("instance holes do not match the declared block-gap area");
    }
    if (total_node_slots() >= static_cast<std::size_t>(kInvalidNode)) {
        throw std::runtime_error("expanded node identifiers do not fit in uint32_t");
    }
    if (total_search_state_slots() + 2 >=
        static_cast<std::size_t>(kInvalidNode)) {
        throw std::runtime_error("contracted search states do not fit in uint32_t");
    }
    if (precompute_exact_transitions) {
        precompute_nets();
    }
}

void Architecture::load_instances(const std::filesystem::path& path) {
    const auto document = minijson::parse_file(path.string());
    const auto& items = document.at("Inst").as_array();
    if (items.empty()) {
        throw std::runtime_error("SRB_Inst.json contains no instances");
    }

    std::vector<std::pair<int, int>> coordinates;
    coordinates.reserve(items.size());
    int max_x = -1;
    int max_y = -1;
    for (const auto& item : items) {
        const int x = checked_integer<int>(item.at("x"), "Inst.x");
        const int y = checked_integer<int>(item.at("y"), "Inst.y");
        if (x < 0 || y < 0) {
            throw std::runtime_error("negative instance coordinate");
        }
        coordinates.emplace_back(x, y);
        max_x = std::max(max_x, x);
        max_y = std::max(max_y, y);
    }

    width_ = static_cast<std::size_t>(max_x + 1);
    height_ = static_cast<std::size_t>(max_y + 1);
    exists_.assign(width_ * height_, 0);
    for (const auto& [x, y] : coordinates) {
        const std::size_t index = cell(static_cast<std::size_t>(x), static_cast<std::size_t>(y));
        if (exists_[index] != 0) {
            throw std::runtime_error("duplicate instance coordinate");
        }
        exists_[index] = 1;
    }
    instance_count_ = coordinates.size();
}

void Architecture::load_ports(const std::filesystem::path& path) {
    const auto document = minijson::parse_file(path.string());
    const auto& items = document.at("Port").as_array();
    if (items.size() > std::numeric_limits<std::uint16_t>::max()) {
        throw std::runtime_error("too many ports");
    }
    port_names_.reserve(items.size());
    port_ids_.reserve(items.size() * 2);
    for (const auto& item : items) {
        const std::string& name = item.at("Name").as_string();
        const auto id = static_cast<std::uint16_t>(port_names_.size());
        if (!port_ids_.emplace(name, id).second) {
            throw std::runtime_error("duplicate port name: " + name);
        }
        port_names_.push_back(name);
    }
    arcs_from_.resize(port_names_.size());
    reverse_arcs_from_.resize(port_names_.size());
    search_state_slot_by_port_.assign(port_names_.size(), -1);
    net_slot_by_port_.assign(port_names_.size(), -1);
    reverse_net_slot_by_port_.assign(port_names_.size(), -1);
    std::size_t table_size = 1;
    while (table_size < port_names_.size() * 2U) table_size <<= 1U;
#ifdef P40_PACKED_PORT_KEYS
    port_key_slots_.assign(table_size,PortKeySlot{});
    port_lookup_mask_=table_size-1U;
    for(std::uint16_t port=0;port<port_names_.size();++port) {
        const std::string_view name=port_names_[port];
        std::size_t index=static_cast<std::size_t>(hash_port_name(name)&port_lookup_mask_);
        while(port_key_slots_[index].id!=0xffffU)index=(index+1U)&port_lookup_mask_;
        auto& slot=port_key_slots_[index];slot.id=port;
        // High-byte length is 0..7 for short keys, never 0xff. Thus a long
        // name cannot accidentally match an empty/NUL-containing short name.
        slot.key=name.size()<=7U?p40::short_key(name):~std::uint64_t{0};
    }
#else
    port_lookup_ids_.assign(table_size, std::numeric_limits<std::uint16_t>::max());
    port_lookup_mask_ = table_size - 1U;
    for (std::uint16_t port = 0; port < port_names_.size(); ++port) {
        std::size_t index = static_cast<std::size_t>(
            hash_port_name(port_names_[port]) & port_lookup_mask_);
        while (port_lookup_ids_[index] != std::numeric_limits<std::uint16_t>::max()) {
            index = (index + 1U) & port_lookup_mask_;
        }
        port_lookup_ids_[index] = port;
    }
#endif
}

std::uint16_t Architecture::lookup_port(std::string_view name) const {
#ifdef P40_PACKED_PORT_KEYS
    constexpr std::uint16_t invalid=0xffffU;
    if(port_key_slots_.empty())return invalid;
    if(name.size()<=7U) {
        const auto packed=p40::packed_short_bytes(name);
        const auto key=packed|(static_cast<std::uint64_t>(name.size())<<56U);
        // Reuse the packed bytes for the existing P13 hash on little-endian
        // targets. Other builds retain their original hash/probe placement.
#if defined(P13_FAST_INPUT) && (!defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_BIG_ENDIAN__)
        std::size_t index=static_cast<std::size_t>(p40::hash_short_bytes(packed,name.size())&port_lookup_mask_);
#else
        std::size_t index=static_cast<std::size_t>(hash_port_name(name)&port_lookup_mask_);
#endif
        for(std::size_t probes=0;probes<port_key_slots_.size();++probes) {
            const auto& slot=port_key_slots_[index];
            if(slot.id==invalid)return invalid;
            if(slot.key==key)return slot.id;
            index=(index+1U)&port_lookup_mask_;
        }
    } else {
        std::size_t index=static_cast<std::size_t>(hash_port_name(name)&port_lookup_mask_);
        for(std::size_t probes=0;probes<port_key_slots_.size();++probes) {
            const auto& slot=port_key_slots_[index];
            if(slot.id==invalid)return invalid;
            if(port_names_[slot.id]==name)return slot.id;
            index=(index+1U)&port_lookup_mask_;
        }
    }
    return invalid;
#else
    if (port_lookup_ids_.empty()) return std::numeric_limits<std::uint16_t>::max();
    std::size_t index = static_cast<std::size_t>(hash_port_name(name) & port_lookup_mask_);
    for (std::size_t probes = 0; probes < port_lookup_ids_.size(); ++probes) {
        const std::uint16_t port = port_lookup_ids_[index];
        if (port == std::numeric_limits<std::uint16_t>::max()) return port;
        if (port_names_[port] == name) return port;
        index = (index + 1U) & port_lookup_mask_;
    }
    return std::numeric_limits<std::uint16_t>::max();
#endif
}

void Architecture::load_arcs(const std::filesystem::path& path) {
    const auto document = minijson::parse_file(path.string());
    const auto& items = document.at("Arcs").as_array();
    for (const auto& item : items) {
        const std::string& source_name = item.at("from").as_string();
        const std::string& target_name = item.at("to").as_string();
        const std::uint16_t source = require_port(port_ids_, source_name, "SRB_Arc.json");
        const std::uint16_t target = require_port(port_ids_, target_name, "SRB_Arc.json");
        const std::uint16_t delay = checked_integer<std::uint16_t>(item.at("delay"), "Arc.delay");
        arcs_from_[source].push_back({target, delay});
        reverse_arcs_from_[target].push_back({source, delay});
    }
    for (auto& edges : arcs_from_) {
        std::sort(edges.begin(), edges.end(), [](const Arc& left, const Arc& right) {
            return std::tie(left.target_port, left.delay) <
                   std::tie(right.target_port, right.delay);
        });
    }
    for (auto& edges : reverse_arcs_from_) {
        std::sort(edges.begin(), edges.end(), [](const Arc& left, const Arc& right) {
            return std::tie(left.target_port, left.delay) <
                   std::tie(right.target_port, right.delay);
        });
    }
}

void Architecture::load_nets(const std::filesystem::path& path) {
    const auto document = minijson::parse_file(path.string());
    const auto& items = document.at("Nets").as_array();
    if (items.size() > static_cast<std::size_t>(std::numeric_limits<std::int16_t>::max())) {
        throw std::runtime_error("too many net rules");
    }
    net_rules_.reserve(items.size());
    for (const auto& item : items) {
        const std::string& source_name = item.at("from").as_string();
        const std::string& target_name = item.at("to").as_string();
        const std::uint16_t source = require_port(port_ids_, source_name, "SRB_Net.json");
        if (net_slot_by_port_[source] >= 0) {
            throw std::runtime_error("multiple net rules for source port " + source_name);
        }
        NetRule rule;
        rule.source_port = source;
        rule.target_port = require_port(port_ids_, target_name, "SRB_Net.json");
        if (reverse_net_slot_by_port_[rule.target_port] >= 0) {
            throw std::runtime_error("multiple reverse net rules for target port " +
                                     target_name);
        }
        rule.delta_x = checked_integer<std::int16_t>(item.at("delta x"), "Net.delta x");
        rule.delta_y = checked_integer<std::int16_t>(item.at("delta y"), "Net.delta y");
        if ((rule.delta_x == 0) == (rule.delta_y == 0)) {
            throw std::runtime_error("net rule must move along exactly one axis");
        }
        rule.slot = static_cast<std::uint16_t>(net_rules_.size());
        net_slot_by_port_[source] = static_cast<std::int16_t>(rule.slot);
        reverse_net_slot_by_port_[rule.target_port] =
            static_cast<std::int16_t>(rule.slot);
        net_rules_.push_back(rule);
    }
    // Persistent vertices after Arc-output + Net contraction are Arc sources.
    // Include every Net target as a conservative fallback for other compatible
    // architectures where an input has no outgoing Arc.
    for (std::size_t port = 0; port < arcs_from_.size(); ++port) {
        if (!arcs_from_[port].empty() || reverse_net_slot_by_port_[port] >= 0) {
            if (search_state_port_count_ >=
                static_cast<std::uint16_t>(std::numeric_limits<std::int16_t>::max())) {
                throw std::runtime_error("too many contracted search-state ports");
            }
            search_state_slot_by_port_[port] =
                static_cast<std::int16_t>(search_state_port_count_++);
        }
    }
}

void Architecture::load_gaps(const std::filesystem::path& path) {
    const auto document = minijson::parse_file(path.string());
    const auto& gap = document.at("Gap");
    const auto& lines = gap.at("Line").as_array();
    const auto& blocks = gap.at("Block").as_array();

    line_gaps_.reserve(lines.size());
    vertical_line_sites_.assign(width_, 0);
    horizontal_line_sites_.assign(height_, 0);
    vertical_line_delay_by_site_.assign(width_, 0);
    horizontal_line_delay_by_site_.assign(height_, 0);
    vertical_line_count_by_site_.assign(width_, 0);
    horizontal_line_count_by_site_.assign(height_, 0);
    for (const auto& item : lines) {
        const std::string& direction = item.at("direction").as_string();
        if (direction != "vertical" && direction != "horizontal") {
            throw std::runtime_error("unknown line-gap direction: " + direction);
        }
        LineGap line;
        line.vertical = direction == "vertical";
        line.site = checked_integer<std::int16_t>(item.at("site"), "Line.site");
        line.delay = checked_integer<std::uint16_t>(item.at("delay"), "Line.delay");
        if (line.site < 0 ||
            (line.vertical && static_cast<std::size_t>(line.site) >= width_) ||
            (!line.vertical && static_cast<std::size_t>(line.site) >= height_)) {
            throw std::runtime_error("Line.site is outside the architecture");
        }
        if (line.vertical) {
            vertical_line_sites_[static_cast<std::size_t>(line.site)] = 1;
            vertical_line_delay_by_site_[static_cast<std::size_t>(line.site)] += line.delay;
            ++vertical_line_count_by_site_[static_cast<std::size_t>(line.site)];
        } else {
            horizontal_line_sites_[static_cast<std::size_t>(line.site)] = 1;
            horizontal_line_delay_by_site_[static_cast<std::size_t>(line.site)] += line.delay;
            ++horizontal_line_count_by_site_[static_cast<std::size_t>(line.site)];
        }
        line_gaps_.push_back(line);
    }

    vertical_line_delay_prefix_.assign(width_ + 1, 0);
    horizontal_line_delay_prefix_.assign(height_ + 1, 0);
    vertical_line_count_prefix_.assign(width_ + 1, 0);
    horizontal_line_count_prefix_.assign(height_ + 1, 0);
    for (std::size_t index = 0; index < width_; ++index) {
        vertical_line_delay_prefix_[index + 1] =
            vertical_line_delay_prefix_[index] + vertical_line_delay_by_site_[index];
        vertical_line_count_prefix_[index + 1] = static_cast<std::uint16_t>(
            vertical_line_count_prefix_[index] + vertical_line_count_by_site_[index]);
    }
    for (std::size_t index = 0; index < height_; ++index) {
        horizontal_line_delay_prefix_[index + 1] =
            horizontal_line_delay_prefix_[index] + horizontal_line_delay_by_site_[index];
        horizontal_line_count_prefix_[index + 1] = static_cast<std::uint16_t>(
            horizontal_line_count_prefix_[index] + horizontal_line_count_by_site_[index]);
    }

    block_gaps_.reserve(blocks.size());
    for (const auto& item : blocks) {
        BlockGap block;
        block.lower = checked_integer<std::int16_t>(item.at("lower"), "Block.lower");
        block.upper = checked_integer<std::int16_t>(item.at("upper"), "Block.upper");
        block.left = checked_integer<std::int16_t>(item.at("left"), "Block.left");
        block.right = checked_integer<std::int16_t>(item.at("right"), "Block.right");
        block.vertical_crossable = item.at("vertical crossable").as_bool();
        block.horizontal_crossable = item.at("horizontal crossable").as_bool();
        block.vertical_cross_delay = checked_integer<std::uint16_t>(
            item.at("vertical cross delay"), "Block.vertical cross delay");
        block.horizontal_cross_delay = checked_integer<std::uint16_t>(
            item.at("horizontal cross delay"), "Block.horizontal cross delay");
        if (block.lower > block.upper || block.left > block.right) {
            throw std::runtime_error("invalid block-gap rectangle");
        }
        block_gaps_.push_back(block);
    }
}

bool Architecture::supervised_line_semantics_safe(int x1,
                                                    int y1,
                                                    int x2,
                                                    int y2) const {
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    return true;
}

const BlockGap* Architecture::block_containing(int x, int y) const {
    for (const auto& block : block_gaps_) {
        if (block.left <= x && x <= block.right && block.lower <= y && y <= block.upper) {
            return &block;
        }
    }
    return nullptr;
}

std::uint32_t Architecture::crossing_delay(int x1, int y1, int x2, int y2) const {
    std::uint32_t delay = 0;
    for (const auto& line : line_gaps_) {
        const bool crossed =
            line.vertical ? crosses_boundary(x1, x2, line.site)
                          : crosses_boundary(y1, y2, line.site);
        if (crossed) {
            delay += line.delay;
        }
    }

    for (const auto& block : block_gaps_) {
        if (y1 == y2 && block.lower <= y1 && y1 <= block.upper &&
            block.horizontal_crossable &&
            segment_intersects_closed_interval(x1, x2, block.left, block.right)) {
            delay += block.horizontal_cross_delay;
        }
        if (x1 == x2 && block.left <= x1 && x1 <= block.right &&
            block.vertical_crossable &&
            segment_intersects_closed_interval(y1, y2, block.lower, block.upper)) {
            delay += block.vertical_cross_delay;
        }
    }
    return delay;
}

Architecture::ResolvedNet Architecture::resolve_net(int x, int y, const NetRule& rule) const {
    int target_x = x + rule.delta_x;
    int target_y = y + rule.delta_y;

    for (std::size_t guard = 0; guard <= block_gaps_.size(); ++guard) {
        if (target_x < 0 || target_y < 0 || target_x >= static_cast<int>(width_) ||
            target_y >= static_cast<int>(height_)) {
            return {};
        }
        const BlockGap* block = block_containing(target_x, target_y);
        if (block == nullptr) {
            break;
        }
        if (rule.delta_x != 0) {
            if (!block->horizontal_crossable) {
                return {};
            }
            const int width = block->right - block->left + 1;
            target_x += rule.delta_x > 0 ? width : -width;
        } else {
            if (!block->vertical_crossable) {
                return {};
            }
            const int height = block->upper - block->lower + 1;
            target_y += rule.delta_y > 0 ? height : -height;
        }
    }

    if (target_x < 0 || target_y < 0 || target_x >= static_cast<int>(width_) ||
        target_y >= static_cast<int>(height_)) {
        return {};
    }
    const std::size_t target_cell = cell(static_cast<std::size_t>(target_x),
                                         static_cast<std::size_t>(target_y));
    if (!cell_exists(target_cell)) {
        return {};
    }
    const std::uint32_t delay = crossing_delay(x, y, target_x, target_y);
    if (delay > std::numeric_limits<std::uint16_t>::max()) {
        throw std::runtime_error("net crossing delay does not fit in uint16_t");
    }
    return {node_from(target_cell, rule.target_port), static_cast<std::uint16_t>(delay)};
}

void Architecture::precompute_nets() {
#ifdef P42_GEOMETRY_FACTS
    if(can_use_node_nets()&&initialize_geometry_layout()) {
        precompute_geometry_nets();
        return;
    }
#endif
#ifdef P42_NODE_NET_FACTS
    if(can_use_node_nets()) {
        precompute_node_nets();
        return;
    }
#endif
    const std::size_t cell_count = width_ * height_;
    const std::size_t rule_count = net_rules_.size();
#ifdef P14_PACKED_NET
    packed_net_active_=width_<=65535U && height_<=65535U;
    if(packed_net_active_)packed_net_.assign(cell_count*rule_count,0xffffffffULL);
    else
#endif
    {
        net_destinations_.assign(cell_count * rule_count, kInvalidNode);
        net_delays_.assign(cell_count * rule_count, 0);
    }
#ifdef P38_PACKED_REVERSE_NET
    packed_reverse_net_active_=width_==120&&height_==550;
    if(packed_reverse_net_active_)
        packed_reverse_net_.assign(cell_count*rule_count,kInvalidNode);
    else
#endif
    {
        reverse_net_sources_.assign(cell_count * rule_count, kInvalidNode);
        reverse_net_delays_.assign(cell_count * rule_count, 0);
    }
    for (std::size_t current_cell = 0; current_cell < cell_count; ++current_cell) {
        if (!cell_exists(current_cell)) {
            continue;
        }
        const int x = static_cast<int>(current_cell % width_);
        const int y = static_cast<int>(current_cell / width_);
        for (const auto& rule : net_rules_) {
            const ResolvedNet resolved = resolve_net(x, y, rule);
            const std::size_t index = current_cell * rule_count + rule.slot;
#ifdef P14_PACKED_NET
            if(!packed_net_active_)
#endif
            {
                net_destinations_[index] = resolved.destination;
                net_delays_[index] = resolved.delay;
            }
            if (resolved.destination != kInvalidNode) {
                const std::size_t target_cell = cell_from_node(resolved.destination);
#ifdef P14_PACKED_NET
                if(packed_net_active_)packed_net_[index]=
                    static_cast<std::uint64_t>(target_cell%width_) |
                    (static_cast<std::uint64_t>(target_cell/width_)<<16U) |
                    (static_cast<std::uint64_t>(resolved.delay)<<32U);
#endif
                const std::size_t reverse_index = target_cell * rule_count + rule.slot;
                const std::uint32_t source_node = node_from(current_cell, rule.source_port);
#ifdef P38_PACKED_REVERSE_NET
                if(packed_reverse_net_active_) {
                    if(resolved.delay>=32768U)
                        throw std::runtime_error("packed reverse Net delay exceeds 15 bits");
                    auto& entry=packed_reverse_net_[reverse_index];
                    if(entry!=kInvalidNode) {
                        const std::size_t prior_x=entry&127U;
                        const std::size_t prior_y=(entry>>7U)&1023U;
                        const auto prior_source=node_from(prior_y*width_+prior_x,rule.source_port);
                        if(prior_source!=source_node)
                            throw std::runtime_error("multiple sources map to one reverse Net slot");
                    }
                    entry=static_cast<std::uint32_t>(x)|
                          (static_cast<std::uint32_t>(y)<<7U)|
                          (static_cast<std::uint32_t>(resolved.delay)<<17U);
                } else
#endif
                {
                if (reverse_net_sources_[reverse_index] != kInvalidNode &&
                    reverse_net_sources_[reverse_index] != source_node) {
                    throw std::runtime_error("multiple sources map to one reverse Net slot");
                }
                reverse_net_sources_[reverse_index] = source_node;
                reverse_net_delays_[reverse_index] = resolved.delay;
                }
            }
        }
    }

}

#ifdef P42_NODE_NET_FACTS
#ifdef P42_GEOMETRY_FACTS
bool Architecture::initialize_geometry_layout() {
    std::vector<std::uint16_t> representatives;
    std::vector<std::uint8_t> by_slot(net_rules_.size(),0xffU);
    for(const auto& rule:net_rules_) {
        std::size_t group=0;
        while(group<representatives.size()) {
            const auto& old=net_rules_[representatives[group]];
            if(old.delta_x==rule.delta_x&&old.delta_y==rule.delta_y)break;
            ++group;
        }
        if(group==representatives.size())representatives.push_back(rule.slot);
        if(group>=16U)return false;
        by_slot[rule.slot]=static_cast<std::uint8_t>(group);
    }
    // Freeze this experiment to the actual16 movements. Other architectures
    // retain EF2, not a capacity/geometry scan or weakened generic contract.
    if(representatives.size()!=16U)return false;
    geometry_representatives_.swap(representatives);geometry_by_slot_.swap(by_slot);
    geometry_stride_=2U*geometry_representatives_.size();
    forward_geometry_by_port_.assign(port_names_.size(),0xffU);
    reverse_geometry_by_port_.assign(port_names_.size(),0xffU);
    reverse_source_port_by_port_.assign(port_names_.size(),0xffffU);
    for(const auto& rule:net_rules_) {
        forward_geometry_by_port_[rule.source_port]=geometry_by_slot_[rule.slot];
        reverse_geometry_by_port_[rule.target_port]=geometry_by_slot_[rule.slot];
        reverse_source_port_by_port_[rule.target_port]=rule.source_port;
    }
    return true;
}

void Architecture::precompute_geometry_nets() {
    // No rawnode or160slot table is allocated. Even/odd words are forward/reverse
    // geometry for the same group, in cell-major order.
    geometry_net_.assign(width_*height_*geometry_stride_,kInvalidNode);
    for(std::size_t current_cell=0;current_cell<width_*height_;++current_cell) {
        if(!cell_exists(current_cell))continue;
        const auto x=static_cast<unsigned>(current_cell%width_);
        const auto y=static_cast<unsigned>(current_cell/width_);
        // Representative order is FIRST originalrule occurrence. Skippedaliases
        // have the identical fee/error/collision predicate for thiscell.
        for(std::size_t group=0;group<geometry_representatives_.size();++group) {
            const auto& rule=net_rules_[geometry_representatives_[group]];
            const auto resolved=resolve_net(x,y,rule);
            if(resolved.destination==kInvalidNode)continue;
            if(resolved.delay>=32768U)
                throw std::runtime_error("packed reverse Net delay exceeds 15 bits");
            const auto target_cell=cell_from_node(resolved.destination);
            const auto tx=static_cast<unsigned>(target_cell%width_);
            const auto ty=static_cast<unsigned>(target_cell/width_);
            geometry_net_[current_cell*geometry_stride_+2U*group]=
                tx|(ty<<7U)|(std::uint32_t(resolved.delay)<<17U);
            auto& reverse=geometry_net_[target_cell*geometry_stride_+2U*group+1U];
            if(reverse!=kInvalidNode) {
                const auto previous=decode_node_net(reverse);
                const auto previous_cell=std::size_t(previous.y)*width_+previous.x;
                // Do NOT compare portednodes from differentlanes. For any ONE
                // originalrule its sourceport is constant, making this exact.
                if(previous_cell!=current_cell)
                    throw std::runtime_error("multiple sources map to one reverse Net slot");
            }
            reverse=x|(y<<7U)|(std::uint32_t(resolved.delay)<<17U);
        }
    }
    geometry_net_active_=true;
}

std::uint32_t Architecture::legacy_geometry_word(std::size_t current_cell,std::uint16_t slot,bool reverse)const {
    const auto count=net_rules_.size(),index=current_cell*count+slot,size=width_*height_*count;
    if(index>=size)
        throw std::out_of_range("vector::_M_range_check: __n (which is "+std::to_string(index)+
            ") >= this->size() (which is "+std::to_string(size)+")");
    const auto group=geometry_by_slot_[index%count];
    return geometry_net_[(index/count)*geometry_stride_+2U*group+unsigned(reverse)];
}

void Architecture::check_geometry_endpoint_node(std::uint32_t node)const {
    if(node>=total_node_slots())
        throw std::out_of_range("vector::_M_range_check: __n (which is "+std::to_string(node)+
            ") >= this->size() (which is "+std::to_string(total_node_slots())+")");
}
#endif
bool Architecture::can_use_node_nets() const {
#if defined(P14_PACKED_NET) && defined(P38_PACKED_REVERSE_NET)
    // This exact geometry already imposes the same15-bit fee contract in the
    // frozen reverse-Net constructor. Other geometries keep all old paths.
    if(width_!=120U || height_!=550U || port_names_.size()!=496U ||
       net_rules_.size()!=160U)return false;
    for(std::size_t p=0;p<port_names_.size();++p)
        if(net_slot_by_port_[p]>=0 && reverse_net_slot_by_port_[p]>=0)return false;
    return true;
#else
    return false;
#endif
}

void Architecture::precompute_node_nets() {
    // No forward/reverse old array is allocated first. Build only the final
    // representation. resolve_net retains real landing, Line and Block rules.
    node_net_.assign(total_node_slots(),kInvalidNode);
    reverse_source_port_by_port_.assign(port_names_.size(),0xffffU);
    for(const auto& rule:net_rules_)
        reverse_source_port_by_port_[rule.target_port]=rule.source_port;
    for(std::size_t current_cell=0;current_cell<width_*height_;++current_cell) {
        if(!cell_exists(current_cell))continue;
        const unsigned x=static_cast<unsigned>(current_cell%width_);
        const unsigned y=static_cast<unsigned>(current_cell/width_);
        for(const auto& rule:net_rules_) {
            const auto resolved=resolve_net(static_cast<int>(x),static_cast<int>(y),rule);
            if(resolved.destination==kInvalidNode)continue;
            if(resolved.delay>=32768U)
                throw std::runtime_error("packed reverse Net delay exceeds 15 bits");
            const auto target_cell=cell_from_node(resolved.destination);
            const unsigned tx=static_cast<unsigned>(target_cell%width_);
            const unsigned ty=static_cast<unsigned>(target_cell/width_);
            const auto source_node=node_from(current_cell,rule.source_port);
            node_net_[source_node]=tx|(ty<<7U)|(static_cast<std::uint32_t>(resolved.delay)<<17U);
            auto& reverse=node_net_[resolved.destination];
            if(reverse!=kInvalidNode) {
                const auto old=decode_node_net(reverse);
                const auto prior_source=node_from(static_cast<std::size_t>(old.y)*width_+old.x,rule.source_port);
                if(prior_source!=source_node)
                    throw std::runtime_error("multiple sources map to one reverse Net slot");
            }
            reverse=x|(y<<7U)|(static_cast<std::uint32_t>(resolved.delay)<<17U);
        }
    }
    node_net_active_=true;
}

std::uint32_t Architecture::legacy_node_net_word(std::size_t current_cell,
                                                std::uint16_t slot,bool reverse) const {
#ifdef P42_GEOMETRY_FACTS
    if(geometry_net_active_)return legacy_geometry_word(current_cell,slot,reverse);
#endif
    // Preserve the old vector.at(flat-index) contract, including overflow and
    // a slot that spills into the next cell. net_destination historically uses
    // slot%rule_count; reverse_net_source separately checks the ORIGINAL slot.
    const auto count=net_rules_.size();
    const auto index=current_cell*count+slot;
    const auto size=width_*height_*count;
    if(index>=size)
        throw std::out_of_range("vector::_M_range_check: __n (which is "+std::to_string(index)+
            ") >= this->size() (which is "+std::to_string(size)+")");
    const auto& rule=net_rules_[index%count];
    const auto raw_port=reverse?rule.target_port:rule.source_port;
    return node_net_[node_from(index/count,raw_port)];
}
#endif

void Architecture::ensure_periodic_shift_safe() const {
    if (!periodic_shift_safe_.empty()) return;
    constexpr std::size_t kPeriod = 100;
    const std::size_t cell_count = width_ * height_;
    periodic_shift_safe_.assign(cell_count, 0);
    if (height_ <= kPeriod || (net_destinations_.empty()
#ifdef P14_PACKED_NET
        && packed_net_.empty()
#endif
#ifdef P42_NODE_NET_FACTS
        && node_net_.empty()
#endif
#ifdef P42_GEOMETRY_FACTS
        && geometry_net_.empty()
#endif
        )) return;
    for (std::size_t y = 0; y + kPeriod < height_; ++y) {
        for (std::size_t x = 0; x < width_; ++x) {
            const std::size_t first_cell = cell(x, y);
            const std::size_t shifted_cell = cell(x, y + kPeriod);
            if (!cell_exists(first_cell) || !cell_exists(shifted_cell)) continue;
            bool equivalent = true;
            for (const NetRule& rule : net_rules_) {
                const std::uint32_t first_destination =
                    net_destination(first_cell,rule.slot);
                const std::uint32_t shifted_destination =
                    net_destination(shifted_cell,rule.slot);
                if ((first_destination == kInvalidNode) !=
                    (shifted_destination == kInvalidNode)) {
                    equivalent = false;
                    break;
                }
                if (first_destination == kInvalidNode) continue;
                const std::size_t first_target = cell_from_node(first_destination);
                const std::size_t shifted_target =
                    cell_from_node(shifted_destination);
                const int first_dx = static_cast<int>(first_target % width_) -
                                     static_cast<int>(x);
                const int first_dy = static_cast<int>(first_target / width_) -
                                     static_cast<int>(y);
                const int shifted_dx =
                    static_cast<int>(shifted_target % width_) -
                    static_cast<int>(x);
                const int shifted_dy =
                    static_cast<int>(shifted_target / width_) -
                    static_cast<int>(y + kPeriod);
                if (first_dx != shifted_dx || first_dy != shifted_dy ||
                    net_delay(first_cell,rule.slot) != net_delay(shifted_cell,rule.slot)) {
                    equivalent = false;
                    break;
                }
            }
            periodic_shift_safe_[first_cell] = equivalent ? 1U : 0U;
        }
    }
}

const NetRule* Architecture::net_from(std::uint16_t port) const {
    const std::int16_t slot = net_slot_by_port_.at(port);
    return slot < 0 ? nullptr : &net_rules_.at(static_cast<std::size_t>(slot));
}

const NetRule* Architecture::reverse_net_to(std::uint16_t port) const {
    const std::int16_t slot = reverse_net_slot_by_port_.at(port);
    return slot < 0 ? nullptr : &net_rules_.at(static_cast<std::size_t>(slot));
}

std::uint32_t Architecture::net_destination(std::size_t current_cell,
                                            std::uint16_t slot) const {
#ifdef P42_NODE_NET_FACTS
    if(node_net_facts_active()) {
        const auto f=decode_node_net(legacy_node_net_word(current_cell,slot,false));
        if(!f.reachable)return kInvalidNode;
        const auto rule_index=slot<net_rules_.size()?slot:slot%net_rules_.size();
        return node_from(static_cast<std::size_t>(f.y)*width_+f.x,net_rules_[rule_index].target_port);
    }
#endif
#ifdef P14_PACKED_NET
    if(packed_net_active_) {
        const auto entry=packed_net_.at(current_cell*net_rules_.size()+slot);
        const auto x=static_cast<std::uint16_t>(entry);
        if(x==65535U)return kInvalidNode;
        const auto y=static_cast<std::uint16_t>(entry>>16U);
        const auto rule_index=slot<net_rules_.size()?slot:slot%net_rules_.size();
        return node_from(static_cast<std::size_t>(y)*width_+x,net_rules_[rule_index].target_port);
    }
#endif
    return net_destinations_.at(current_cell * net_rules_.size() + slot);
}

std::uint16_t Architecture::net_delay(std::size_t current_cell, std::uint16_t slot) const {
#ifdef P42_NODE_NET_FACTS
    if(node_net_facts_active())return decode_node_net(legacy_node_net_word(current_cell,slot,false)).delay;
#endif
#ifdef P14_PACKED_NET
    if(packed_net_active_)return static_cast<std::uint16_t>(packed_net_.at(current_cell*net_rules_.size()+slot)>>32U);
#endif
    return net_delays_.at(current_cell * net_rules_.size() + slot);
}

NetFacts Architecture::net_facts(std::size_t current_cell,std::uint16_t slot) const {
#ifdef P42_NODE_NET_FACTS
    if(node_net_facts_active())return decode_node_net(legacy_node_net_word(current_cell,slot,false));
#endif
#ifdef P14_PACKED_NET
    if(packed_net_active_) {
        const auto entry=packed_net_.at(current_cell*net_rules_.size()+slot);
        const auto x=static_cast<std::uint16_t>(entry);
        if(x==65535U)return {};
        return {x,static_cast<std::uint16_t>(entry>>16U),static_cast<std::uint16_t>(entry>>32U),true};
    }
#endif
    const auto node=net_destination(current_cell,slot);
    if(node==kInvalidNode)return {};
    const auto xy=coordinates(node);
    return {xy.first,xy.second,net_delay(current_cell,slot),true};
}

std::uint32_t Architecture::reverse_net_source(std::size_t current_cell,
                                               std::uint16_t slot) const {
#ifdef P42_NODE_NET_FACTS
    if(node_net_facts_active()) {
        const auto f=decode_node_net(legacy_node_net_word(current_cell,slot,true));
        if(!f.reachable)return kInvalidNode;
        return node_from(static_cast<std::size_t>(f.y)*width_+f.x,net_rules_.at(slot).source_port);
    }
#endif
#ifdef P38_PACKED_REVERSE_NET
    if(packed_reverse_net_active_) {
        const auto entry=packed_reverse_net_.at(current_cell*net_rules_.size()+slot);
        if(entry==kInvalidNode)return kInvalidNode;
        const std::size_t x=entry&127U,y=(entry>>7U)&1023U;
        return node_from(y*width_+x,net_rules_.at(slot).source_port);
    }
#endif
    return reverse_net_sources_.at(current_cell * net_rules_.size() + slot);
}

std::uint16_t Architecture::reverse_net_delay(std::size_t current_cell,
                                              std::uint16_t slot) const {
#ifdef P42_NODE_NET_FACTS
    if(node_net_facts_active())return decode_node_net(legacy_node_net_word(current_cell,slot,true)).delay;
#endif
#ifdef P38_PACKED_REVERSE_NET
    if(packed_reverse_net_active_) {
        const auto entry=packed_reverse_net_.at(current_cell*net_rules_.size()+slot);
        return entry==kInvalidNode?0U:static_cast<std::uint16_t>(entry>>17U);
    }
#endif
    return reverse_net_delays_.at(current_cell * net_rules_.size() + slot);
}

NetFacts Architecture::reverse_net_facts(std::size_t current_cell,
                                         std::uint16_t slot) const {
#ifdef P42_NODE_NET_FACTS
    if(node_net_facts_active())return decode_node_net(legacy_node_net_word(current_cell,slot,true));
#endif
#ifdef P38_PACKED_REVERSE_NET
    if(packed_reverse_net_active_) {
        const auto entry=packed_reverse_net_.at(current_cell*net_rules_.size()+slot);
        if(entry==kInvalidNode)return {};
        return {static_cast<int>(entry&127U),static_cast<int>((entry>>7U)&1023U),
                static_cast<std::uint16_t>(entry>>17U),true};
    }
#endif
    const auto source=reverse_net_sources_.at(current_cell*net_rules_.size()+slot);
    if(source==kInvalidNode)return {};
    const auto xy=coordinates(source);
    return {xy.first,xy.second,
            reverse_net_delays_.at(current_cell*net_rules_.size()+slot),true};
}

bool Architecture::primary_monotone_impossible(std::uint16_t target_port,
                                                int dx,
                                                int dy) const {
    const NetRule* rule = reverse_net_to(target_port);
    if (rule == nullptr || !reverse_arcs_from_[target_port].empty()) {
        return false;
    }
    if (rule->delta_x > 0) return dx < 0;
    if (rule->delta_x < 0) return dx > 0;
    if (rule->delta_y > 0) return dy < 0;
    if (rule->delta_y < 0) return dy > 0;
    return false;
}

std::uint32_t Architecture::parse_endpoint(std::string_view raw_text) const {
    return parse_endpoint_facts(raw_text).node;
}

EndpointFacts Architecture::parse_endpoint_facts(std::string_view raw_text) const {
    const std::string_view text = trim_view(raw_text);
    if (text.rfind("SRB_", 0) != 0) {
        throw std::runtime_error("invalid endpoint prefix: " + std::string(text));
    }
    int x=-1,y=-1;
    std::size_t slash=std::string_view::npos;
#ifdef P14_SINGLE_PASS_COORDS
    bool coordinates_ready=false;
    const auto* end=text.data()+text.size();
    const auto first=std::from_chars(text.data()+4,end,x);
    if(first.ec==std::errc() && x>=0 && first.ptr<end && *first.ptr=='_') {
        const auto second=std::from_chars(first.ptr+1,end,y);
        if(second.ec==std::errc() && y>=0 && second.ptr<end &&
           *second.ptr=='/' && second.ptr+1<end) {
            slash=static_cast<std::size_t>(second.ptr-text.data());
            coordinates_ready=true;
        }
    }
    // Preserve complete legacy exception priority on failed fast parsing.
    if(!coordinates_ready)
#endif
    {
    const std::size_t second_underscore = text.find('_', 4);
    slash = text.find('/', second_underscore == std::string::npos
                                               ? second_underscore
                                               : second_underscore + 1);
    if (second_underscore == std::string::npos || slash == std::string::npos ||
        slash + 1 >= text.size()) {
        throw std::runtime_error("invalid endpoint syntax: " + std::string(text));
    }
    x = parse_nonnegative_int(
        text.substr(4, second_underscore - 4), text);
    y = parse_nonnegative_int(text.substr(second_underscore + 1,
                                            slash - second_underscore - 1),
                                        text);
    }
    if (x >= static_cast<int>(width_) || y >= static_cast<int>(height_)) {
        throw std::runtime_error("endpoint coordinate outside architecture: " +
                                 std::string(text));
    }
    const std::size_t current_cell = cell(static_cast<std::size_t>(x),
                                          static_cast<std::size_t>(y));
    if (!cell_exists(current_cell)) {
        throw std::runtime_error("endpoint refers to a block-gap coordinate: " +
                                 std::string(text));
    }
    const std::string_view port_name = text.substr(slash + 1);
    const std::uint16_t port = lookup_port(port_name);
    if (port == std::numeric_limits<std::uint16_t>::max()) {
        throw std::runtime_error("unknown endpoint port: " + std::string(text));
    }
    return {current_cell, node_from(current_cell, port), x, y, port};
}

std::string Architecture::describe_node(std::uint32_t node) const {
    if (node >= total_node_slots()) {
        return "<invalid>";
    }
    const std::size_t current_cell = cell_from_node(node);
    const std::size_t x = current_cell % width_;
    const std::size_t y = current_cell / width_;
    return "SRB_" + std::to_string(x) + "_" + std::to_string(y) + "/" +
           port_names_.at(port_from_node(node));
}

std::pair<int, int> Architecture::coordinates(std::uint32_t node) const {
    if (node >= total_node_slots()) {
        throw std::runtime_error("invalid node identifier");
    }
    const std::size_t current_cell = cell_from_node(node);
    return {static_cast<int>(current_cell % width_),
            static_cast<int>(current_cell / width_)};
}

void Architecture::enable_line_timing(bool enabled) {
    line_timing_enabled_ = enabled;
    line_timing_calls_ = 0;
    line_timing_nanoseconds_ = 0;
}

LineCrossingFeatures Architecture::line_crossing_features(int x1,
                                                           int y1,
                                                           int x2,
                                                           int y2) const {
    const auto started = line_timing_enabled_
                             ? std::chrono::steady_clock::now()
                             : std::chrono::steady_clock::time_point{};
    LineCrossingFeatures result;
    const std::size_t x_low = static_cast<std::size_t>(std::min(x1, x2));
    const std::size_t x_high = static_cast<std::size_t>(std::max(x1, x2));
    const std::size_t y_low = static_cast<std::size_t>(std::min(y1, y2));
    const std::size_t y_high = static_cast<std::size_t>(std::max(y1, y2));
    result.delay = (vertical_line_delay_prefix_[x_high] -
                    vertical_line_delay_prefix_[x_low]) +
                   (horizontal_line_delay_prefix_[y_high] -
                    horizontal_line_delay_prefix_[y_low]);
    result.vertical_count = static_cast<std::uint16_t>(
        vertical_line_count_prefix_[x_high] - vertical_line_count_prefix_[x_low]);
    result.horizontal_count = static_cast<std::uint16_t>(
        horizontal_line_count_prefix_[y_high] - horizontal_line_count_prefix_[y_low]);
    if (line_timing_enabled_) {
        line_timing_nanoseconds_ += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - started)
                .count());
        ++line_timing_calls_;
    }
    return result;
}

std::uint32_t Architecture::line_crossing_delay(int x1,
                                                int y1,
                                                int x2,
                                                int y2) const {
    const std::size_t x_low = static_cast<std::size_t>(std::min(x1, x2));
    const std::size_t x_high = static_cast<std::size_t>(std::max(x1, x2));
    const std::size_t y_low = static_cast<std::size_t>(std::min(y1, y2));
    const std::size_t y_high = static_cast<std::size_t>(std::max(y1, y2));
    return (vertical_line_delay_prefix_[x_high] -
            vertical_line_delay_prefix_[x_low]) +
           (horizontal_line_delay_prefix_[y_high] -
            horizontal_line_delay_prefix_[y_low]);
}

bool Architecture::crosses_line_gap(int x1,
                                    int y1,
                                    int x2,
                                    int y2) const {
    const std::size_t x_low = static_cast<std::size_t>(std::min(x1, x2));
    const std::size_t x_high = static_cast<std::size_t>(std::max(x1, x2));
    const std::size_t y_low = static_cast<std::size_t>(std::min(y1, y2));
    const std::size_t y_high = static_cast<std::size_t>(std::max(y1, y2));
    return vertical_line_count_prefix_[x_high] !=
               vertical_line_count_prefix_[x_low] ||
           horizontal_line_count_prefix_[y_high] !=
               horizontal_line_count_prefix_[y_low];
}

BlockCrossingFeatures Architecture::block_crossing_features(int x1,
                                                              int y1,
                                                              int x2,
                                                              int y2) const {
    if (x1 != x2 && y1 != y2) {
        throw std::invalid_argument("block crossing query must be axis-aligned");
    }
    BlockCrossingFeatures result;
    for (const auto& block : block_gaps_) {
        if (y1 == y2 && block.lower <= y1 && y1 <= block.upper &&
            segment_intersects_closed_interval(x1, x2,
                                               block.left, block.right)) {
            if (!block.horizontal_crossable) {
                result.traversable = false;
                continue;
            }
            result.delay += block.horizontal_cross_delay;
            ++result.count;
        }
        if (x1 == x2 && block.left <= x1 && x1 <= block.right &&
            segment_intersects_closed_interval(y1, y2,
                                               block.lower, block.upper)) {
            if (!block.vertical_crossable) {
                result.traversable = false;
                continue;
            }
            result.delay += block.vertical_cross_delay;
            ++result.count;
        }
    }
    return result;
}

std::uint64_t Architecture::gap_signature(int x1, int y1, int x2, int y2) const {
    std::uint64_t result = 0;
    unsigned bit = 0;
    auto append_lines = [&](bool vertical) {
        for (const auto& line : line_gaps_) {
            if (line.vertical != vertical) {
                continue;
            }
            if (bit >= 64) {
                throw std::runtime_error("gap signature exceeds 64 bits");
            }
            const bool crossed = vertical ? crosses_boundary(x1, x2, line.site)
                                          : crosses_boundary(y1, y2, line.site);
            if (crossed) {
                result |= std::uint64_t{1} << bit;
            }
            ++bit;
        }
    };
    append_lines(true);
    append_lines(false);

    for (const auto& block : block_gaps_) {
        if (bit + 1 >= 64) {
            throw std::runtime_error("gap signature exceeds 64 bits");
        }
        const bool horizontal_relation =
            (((x1 < block.left && x2 > block.right) ||
              (x2 < block.left && x1 > block.right)) &&
             std::min(y1, y2) <= block.upper && block.lower <= std::max(y1, y2));
        if (horizontal_relation) {
            result |= std::uint64_t{1} << bit;
        }
        ++bit;
        const bool vertical_relation =
            (((y1 < block.lower && y2 > block.upper) ||
              (y2 < block.lower && y1 > block.upper)) &&
             std::min(x1, x2) <= block.right && block.left <= std::max(x1, x2));
        if (vertical_relation) {
            result |= std::uint64_t{1} << bit;
        }
        ++bit;
    }
    return result;
}

bool Architecture::periodic_query_equivalent(int x1,
                                             int y1,
                                             int x2,
                                             int y2) const {
    constexpr int kPeriod = 100;
    ensure_periodic_shift_safe();
    if (periodic_shift_safe_.empty() || x1 < 0 || x2 < 0 || y1 < 0 || y2 < 0 ||
        x1 >= static_cast<int>(width_) || x2 >= static_cast<int>(width_) ||
        y1 + kPeriod >= static_cast<int>(height_) ||
        y2 + kPeriod >= static_cast<int>(height_)) {
        return false;
    }
    const std::size_t first = cell(static_cast<std::size_t>(x1),
                                   static_cast<std::size_t>(y1));
    const std::size_t second = cell(static_cast<std::size_t>(x2),
                                    static_cast<std::size_t>(y2));
    if (periodic_shift_safe_[first] == 0 || periodic_shift_safe_[second] == 0) {
        return false;
    }
    return crossing_delay(x1, y1, x2, y2) ==
           crossing_delay(x1, y1 + kPeriod, x2, y2 + kPeriod);
}

ExactEngine::ExactEngine(const Architecture& architecture)
    : architecture_(architecture),
      distances_(architecture.total_search_state_slots() + 2, kInfiniteDelay),
      reverse_distances_(architecture.total_search_state_slots() + 2,
                         kInfiniteDelay) {
    touched_.reserve(1U << 20U);
    reverse_touched_.reserve(1U << 20U);
}

std::vector<std::uint32_t>
ExactEngine::shortest_paths(std::uint32_t source,
                            const std::vector<std::uint32_t>& targets) {
    std::vector<std::uint32_t> results(targets.size(), kInfiniteDelay);
    if (targets.empty()) {
        return results;
    }

    if (targets.size() == 1) {
        const std::uint32_t target = targets.front();
        if (source == target) {
            results[0] = 0;
            return results;
        }

        using Queue = ExactQueue;
        Queue forward_queue;
        Queue reverse_queue;
        const auto endpoint_base =
            static_cast<std::uint32_t>(architecture_.total_search_state_slots());
        auto distance_index = [&](std::uint32_t node) -> std::uint32_t {
            const std::uint32_t state = architecture_.search_state_index(node);
            if (state != kInvalidNode) {
                return state;
            }
            if (node == source) {
                return endpoint_base;
            }
            if (node == target) {
                return endpoint_base + 1U;
            }
            throw std::logic_error("contracted search queued a non-state port");
        };
        const std::uint32_t source_index = distance_index(source);
        const std::uint32_t target_index = distance_index(target);
        distances_[source_index] = 0;
        reverse_distances_[target_index] = 0;
        touched_.push_back(source_index);
        reverse_touched_.push_back(target_index);
        forward_queue.emplace(0, source);
        reverse_queue.emplace(0, target);
        std::uint32_t best = kInfiniteDelay;

        auto update_best = [&](std::uint32_t first, std::uint32_t second) {
            if (first == kInfiniteDelay || second == kInfiniteDelay) {
                return;
            }
            const std::uint64_t candidate =
                static_cast<std::uint64_t>(first) + static_cast<std::uint64_t>(second);
            if (candidate < best) {
                best = static_cast<std::uint32_t>(candidate);
            }
        };
        auto clean_queue = [&](Queue& queue,
                               const std::vector<std::uint32_t>& distances) {
            while (!queue.empty() &&
                   queue.top().first != distances[distance_index(queue.top().second)]) {
                queue.pop();
            }
        };
        auto relax_forward = [&](std::uint32_t destination, std::uint32_t candidate) {
            ++relaxed_edges_;
            if (destination == kInvalidNode) {
                return;
            }
            const std::uint32_t index = distance_index(destination);
            if (candidate >= distances_[index]) {
                return;
            }
            if (distances_[index] == kInfiniteDelay) {
                touched_.push_back(index);
            }
            distances_[index] = candidate;
            forward_queue.emplace(candidate, destination);
            update_best(candidate, reverse_distances_[index]);
        };
        auto relax_reverse = [&](std::uint32_t destination, std::uint32_t candidate) {
            ++relaxed_edges_;
            if (destination == kInvalidNode) {
                return;
            }
            const std::uint32_t index = distance_index(destination);
            if (candidate >= reverse_distances_[index]) {
                return;
            }
            if (reverse_distances_[index] == kInfiniteDelay) {
                reverse_touched_.push_back(index);
            }
            reverse_distances_[index] = candidate;
            reverse_queue.emplace(candidate, destination);
            update_best(distances_[index], candidate);
        };

        while (true) {
            clean_queue(forward_queue, distances_);
            clean_queue(reverse_queue, reverse_distances_);
            if (forward_queue.empty() && reverse_queue.empty()) {
                break;
            }
            const std::uint32_t min_forward =
                forward_queue.empty() ? kInfiniteDelay : forward_queue.top().first;
            const std::uint32_t min_reverse =
                reverse_queue.empty() ? kInfiniteDelay : reverse_queue.top().first;
            if (best != kInfiniteDelay) {
                if (!forward_queue.empty() && !reverse_queue.empty() &&
                    static_cast<std::uint64_t>(min_forward) + min_reverse >= best) {
                    break;
                }
                if (forward_queue.empty() && min_reverse >= best) {
                    break;
                }
                if (reverse_queue.empty() && min_forward >= best) {
                    break;
                }
            }

            const bool expand_forward =
                reverse_queue.empty() ||
                (!forward_queue.empty() && min_forward <= min_reverse);
            if (expand_forward) {
                const auto [distance, node] = forward_queue.top();
                forward_queue.pop();
                ++settled_nodes_;
                update_best(distance, reverse_distances_[distance_index(node)]);
                const std::size_t current_cell = architecture_.cell_from_node(node);
                const std::uint16_t port = architecture_.port_from_node(node);
                if (node != target) {
                    const auto& arcs = architecture_.arcs_from(port);
                    if (!arcs.empty()) {
                        for (const Arc& arc : arcs) {
                            const std::uint32_t output_node =
                                architecture_.node_from(current_cell, arc.target_port);
                            if (output_node == target) {
                                relax_forward(output_node, distance + arc.delay);
                                continue;
                            }
                            const NetRule* rule = architecture_.net_from(arc.target_port);
                            if (rule == nullptr) {
                                continue;
                            }
                            const std::uint32_t destination =
                                architecture_.net_destination(current_cell, rule->slot);
                            if (destination != kInvalidNode) {
                                relax_forward(
                                    destination,
                                    distance + arc.delay +
                                        architecture_.net_delay(current_cell, rule->slot));
                            }
                        }
                    } else if (const NetRule* rule = architecture_.net_from(port);
                               rule != nullptr) {
                        // A query may start at an interconnect output. Such output nodes
                        // are otherwise contracted out of the single-pair search.
                        const std::uint32_t destination =
                            architecture_.net_destination(current_cell, rule->slot);
                        if (destination != kInvalidNode) {
                            relax_forward(destination,
                                          distance + architecture_.net_delay(
                                                         current_cell, rule->slot));
                        }
                    }
                }
            } else {
                const auto [distance, node] = reverse_queue.top();
                reverse_queue.pop();
                ++settled_nodes_;
                update_best(distances_[distance_index(node)], distance);
                const std::size_t current_cell = architecture_.cell_from_node(node);
                const std::uint16_t port = architecture_.port_from_node(node);
                if (node != source) {
                    const auto& reverse_arcs = architecture_.reverse_arcs_from(port);
                    if (!reverse_arcs.empty()) {
                        // A target may be an output port. Expand its incoming Arcs once;
                        // other output nodes stay contracted out of the graph.
                        for (const Arc& arc : reverse_arcs) {
                            relax_reverse(
                                architecture_.node_from(current_cell, arc.target_port),
                                distance + arc.delay);
                        }
                    } else if (const NetRule* rule = architecture_.reverse_net_to(port);
                               rule != nullptr) {
                        const std::uint32_t output_node =
                            architecture_.reverse_net_source(current_cell, rule->slot);
                        if (output_node != kInvalidNode) {
                            const std::uint32_t net_delay =
                                architecture_.reverse_net_delay(current_cell, rule->slot);
                            if (output_node == source) {
                                relax_reverse(output_node, distance + net_delay);
                            }
                            const std::size_t output_cell =
                                architecture_.cell_from_node(output_node);
                            const std::uint16_t output_port =
                                architecture_.port_from_node(output_node);
                            for (const Arc& arc :
                                 architecture_.reverse_arcs_from(output_port)) {
                                relax_reverse(
                                    architecture_.node_from(output_cell, arc.target_port),
                                    distance + net_delay + arc.delay);
                            }
                        }
                    }
                }
            }
        }

        for (const std::uint32_t index : touched_) {
            distances_[index] = kInfiniteDelay;
        }
        for (const std::uint32_t index : reverse_touched_) {
            reverse_distances_[index] = kInfiniteDelay;
        }
        touched_.clear();
        reverse_touched_.clear();
        results[0] = best;
        return results;
    }

    std::unordered_map<std::uint32_t, std::vector<std::size_t>> pending;
    pending.reserve(targets.size() * 2);
    for (std::size_t index = 0; index < targets.size(); ++index) {
        if (targets[index] == source) {
            results[index] = 0;
        } else {
            pending[targets[index]].push_back(index);
        }
    }
    if (pending.empty()) {
        return results;
    }

    if (multi_distances_.empty()) {
        multi_distances_.assign(architecture_.total_node_slots(), kInfiniteDelay);
    }
    ExactQueue queue;
    multi_distances_[source] = 0;
    touched_.push_back(source);
    queue.emplace(0, source);

    auto relax = [&](std::uint32_t destination, std::uint32_t candidate) {
        ++relaxed_edges_;
        if (destination == kInvalidNode || candidate >= multi_distances_[destination]) {
            return;
        }
        if (multi_distances_[destination] == kInfiniteDelay) {
            touched_.push_back(destination);
        }
        multi_distances_[destination] = candidate;
        queue.emplace(candidate, destination);
    };

    while (!queue.empty()) {
        const auto [distance, node] = queue.top();
        queue.pop();
        if (distance != multi_distances_[node]) {
            continue;
        }
        ++settled_nodes_;

        const auto target_iter = pending.find(node);
        if (target_iter != pending.end()) {
            for (const std::size_t result_index : target_iter->second) {
                results[result_index] = distance;
            }
            pending.erase(target_iter);
            if (pending.empty()) {
                break;
            }
        }

        const std::size_t current_cell = architecture_.cell_from_node(node);
        const std::uint16_t port = architecture_.port_from_node(node);
        for (const Arc& arc : architecture_.arcs_from(port)) {
            relax(architecture_.node_from(current_cell, arc.target_port),
                  distance + arc.delay);
        }
        if (const NetRule* rule = architecture_.net_from(port); rule != nullptr) {
            const std::uint32_t destination =
                architecture_.net_destination(current_cell, rule->slot);
            if (destination != kInvalidNode) {
                relax(destination,
                      distance + architecture_.net_delay(current_cell, rule->slot));
            }
        }
    }

    for (const std::uint32_t node : touched_) {
        multi_distances_[node] = kInfiniteDelay;
    }
    touched_.clear();
    return results;
}

} // namespace pango
