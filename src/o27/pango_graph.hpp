#pragma once
#if defined(P42_GEOMETRY_FACTS) && !defined(P42_NODE_NET_FACTS)
#error "P42_GEOMETRY_FACTS requires the EF2 helper/API contract"
#endif

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pango {

constexpr std::uint32_t kInvalidNode = 0xffffffffU;
constexpr std::uint32_t kInfiniteDelay = 0xffffffffU;

struct Arc {
    std::uint16_t target_port = 0;
    std::uint16_t delay = 0;
};

struct NetRule {
    std::uint16_t source_port = 0;
    std::uint16_t target_port = 0;
    std::int16_t delta_x = 0;
    std::int16_t delta_y = 0;
    std::uint16_t slot = 0;
};

struct LineGap {
    bool vertical = false;
    std::int16_t site = 0;
    std::uint16_t delay = 0;
};

struct BlockGap {
    std::int16_t lower = 0;
    std::int16_t upper = 0;
    std::int16_t left = 0;
    std::int16_t right = 0;
    bool vertical_crossable = false;
    bool horizontal_crossable = false;
    std::uint16_t vertical_cross_delay = 0;
    std::uint16_t horizontal_cross_delay = 0;
};

struct LineCrossingFeatures {
    std::uint32_t delay = 0;
    std::uint16_t vertical_count = 0;
    std::uint16_t horizontal_count = 0;
};

struct BlockCrossingFeatures {
    std::uint32_t delay = 0;
    std::uint16_t count = 0;
    bool traversable = true;
};

// Validated facts retained from text parsing. Transient only: no larger
// persistent query/batch representation is required.
struct EndpointFacts {
    std::size_t cell = 0;
    std::uint32_t node = kInvalidNode;
    int x = 0;
    int y = 0;
    std::uint16_t port = 0;
};

struct NetFacts {
    int x=0,y=0;
    std::uint16_t delay=0;
    bool reachable=false;
};

#ifdef P42_NODE_NET_FACTS
struct EndpointNetFacts {
    int x=0,y=0;
    std::uint16_t delay=0;
    std::uint16_t port=0xffffU;
    bool reachable=false;
};
#endif

// Query-local features shared by Profile, min-plus and fallback paths. The
// source/target node ids remain the original endpoints; source_x/source_y are
// the coordinates after the optional first Net transition.
struct PreparedQuery {
    std::uint32_t source = kInvalidNode;
    std::uint32_t target = kInvalidNode;
    std::uint16_t source_port = 0;
    std::uint16_t target_port = 0;
    // The fixed PANGOTR6 device is 120x550.  Signed 16-bit coordinates cover
    // every absolute coordinate and displacement while keeping large online
    // query batches compact enough to remain below the memory limit.
    std::int16_t source_x = 0;
    std::int16_t source_y = 0;
    std::int16_t target_x = 0;
    std::int16_t target_y = 0;
    std::int16_t dx = 0;
    std::int16_t dy = 0;
    std::uint16_t initial_delay = 0;
    std::uint32_t line_delay = 0;
    // Query-local port-class mapping populated by the TraditionalMinPlus instance that
    // consumes the query. A negative value requests the instance's own port
    // mapping, which keeps standalone/research callers safe.
    std::int16_t minplus_source_class = -1;
    std::int16_t minplus_target_class = -1;
    bool source_net_reachable = true;
};

class Architecture {
  public:
    explicit Architecture(const std::filesystem::path& arch_directory,
                          bool precompute_exact_transitions = true);

    [[nodiscard]] std::uint32_t parse_endpoint(std::string_view text) const;
    [[nodiscard]] EndpointFacts parse_endpoint_facts(std::string_view text) const;
    [[nodiscard]] std::string describe_node(std::uint32_t node) const;
    [[nodiscard]] std::pair<int, int> coordinates(std::uint32_t node) const;
    [[nodiscard]] LineCrossingFeatures line_crossing_features(int x1,
                                                               int y1,
                                                               int x2,
                                                               int y2) const;
    [[nodiscard]] std::uint32_t line_crossing_delay(int x1,
                                                     int y1,
                                                     int x2,
                                                     int y2) const;
    [[nodiscard]] bool crosses_line_gap(int x1,
                                        int y1,
                                        int x2,
                                        int y2) const;
    void enable_line_timing(bool enabled);
    [[nodiscard]] std::uint64_t line_timing_calls() const {
        return line_timing_calls_;
    }
    [[nodiscard]] std::uint64_t line_timing_nanoseconds() const {
        return line_timing_nanoseconds_;
    }
    [[nodiscard]] BlockCrossingFeatures block_crossing_features(int x1,
                                                                 int y1,
                                                                 int x2,
                                                                 int y2) const;
    [[nodiscard]] std::uint64_t gap_signature(int x1,
                                              int y1,
                                              int x2,
                                              int y2) const;
    // Diagnostic contract for the fixed-architecture period-100 Oracle.
    // True means that both endpoint cells have identical local Net behaviour
    // after a simultaneous +100-y translation and that the direct crossing
    // delay is unchanged. It does not by itself replace global path search.
    [[nodiscard]] bool periodic_query_equivalent(int x1,
                                                  int y1,
                                                  int x2,
                                                  int y2) const;
    // The final official Line Gap rule and the public Golden both place
    // Line.site=N between N and N+1.  Kept as an explicit feature-contract hook
    // for supervised model versions; every valid endpoint is currently safe.
    [[nodiscard]] bool supervised_line_semantics_safe(int x1,
                                                       int y1,
                                                       int x2,
                                                       int y2) const;
    [[nodiscard]] const std::vector<LineGap>& line_gaps() const {
        return line_gaps_;
    }

    [[nodiscard]] std::size_t width() const { return width_; }
    [[nodiscard]] std::size_t height() const { return height_; }
    [[nodiscard]] std::size_t port_count() const { return port_names_.size(); }
    [[nodiscard]] std::size_t instance_count() const { return instance_count_; }
    [[nodiscard]] const std::vector<BlockGap>& block_gaps() const {
        return block_gaps_;
    }
    [[nodiscard]] std::size_t total_node_slots() const {
        return width_ * height_ * port_names_.size();
    }
    [[nodiscard]] std::size_t search_state_port_count() const {
        return search_state_port_count_;
    }
    [[nodiscard]] std::size_t total_search_state_slots() const {
        return width_ * height_ * search_state_port_count_;
    }

    [[nodiscard]] std::uint32_t node_from(std::size_t cell, std::uint16_t port) const {
        return static_cast<std::uint32_t>(cell * port_names_.size() + port);
    }
    [[nodiscard]] std::size_t cell_from_node(std::uint32_t node) const {
        return node / port_names_.size();
    }
    [[nodiscard]] std::uint16_t port_from_node(std::uint32_t node) const {
        return static_cast<std::uint16_t>(node % port_names_.size());
    }
    [[nodiscard]] bool is_search_state_port(std::uint16_t port) const {
        return search_state_slot_by_port_[port] >= 0;
    }
    // Single-pair search contracts Arc-output + Net pairs, so only ports with
    // outgoing Arcs survive as persistent states. Output query endpoints use
    // two temporary distance slots.
    [[nodiscard]] std::uint32_t search_state_index(std::uint32_t node) const {
        const std::int16_t slot = search_state_slot_by_port_[port_from_node(node)];
        if (slot < 0) {
            return kInvalidNode;
        }
        return static_cast<std::uint32_t>(cell_from_node(node) *
                                              search_state_port_count_ +
                                          static_cast<std::uint16_t>(slot));
    }
    [[nodiscard]] bool cell_exists(std::size_t cell) const { return exists_[cell] != 0; }
    [[nodiscard]] const std::vector<Arc>& arcs_from(std::uint16_t port) const {
        return arcs_from_[port];
    }
    [[nodiscard]] const std::vector<Arc>& reverse_arcs_from(std::uint16_t port) const {
        return reverse_arcs_from_[port];
    }
    [[nodiscard]] const NetRule* net_from(std::uint16_t port) const;
    [[nodiscard]] const NetRule* reverse_net_to(std::uint16_t port) const;
    [[nodiscard]] std::uint32_t net_destination(std::size_t cell,
                                                std::uint16_t slot) const;
    [[nodiscard]] std::uint16_t net_delay(std::size_t cell, std::uint16_t slot) const;
    [[nodiscard]] NetFacts net_facts(std::size_t cell, std::uint16_t slot) const;
    [[nodiscard]] std::uint32_t reverse_net_source(std::size_t cell,
                                                   std::uint16_t slot) const;
    [[nodiscard]] std::uint16_t reverse_net_delay(std::size_t cell,
                                                  std::uint16_t slot) const;
    // Source coordinates and fee from one reverse-table load. The source port
    // is immutable in net_rules_[slot] and is intentionally not stored per cell.
    [[nodiscard]] NetFacts reverse_net_facts(std::size_t cell,
                                             std::uint16_t slot) const;
#ifdef P42_NODE_NET_FACTS
    // Query-only helpers. The source helper is called only after establishing
    // that the original endpoint is nonpersistent; a reverse record must never
    // be interpreted as a first-Net record. Original endpoint IDs are retained.
    [[nodiscard]] NetFacts first_endpoint_net_facts(const EndpointFacts& endpoint) const {
#ifdef P42_GEOMETRY_FACTS
        if(geometry_net_active_) {
            const auto group=forward_geometry_by_port_[endpoint.port];
            if(group==0xffU)return {};
            return decode_node_net(geometry_net_.at(endpoint.cell*geometry_stride_+2U*group));
        }
#endif
        if (node_net_active_) return decode_node_net(node_net_.at(endpoint.node));
        const auto* rule = net_from(endpoint.port);
        return rule ? net_facts(endpoint.cell,rule->slot) : NetFacts{};
    }
    [[nodiscard]] EndpointNetFacts final_endpoint_net_facts(std::uint32_t node,
                                                           std::uint16_t port) const {
#ifdef P42_GEOMETRY_FACTS
        if(geometry_net_active_) {
            const auto source_port=reverse_source_port_by_port_.at(port);
            if(source_port==0xffffU)return {};
            check_geometry_endpoint_node(node);
            const auto group=reverse_geometry_by_port_[port];
            const auto f=decode_node_net(geometry_net_[cell_from_node(node)*geometry_stride_+2U*group+1U]);
            return {f.x,f.y,f.delay,source_port,f.reachable};
        }
#endif
        if (node_net_active_) {
            const auto source_port = reverse_source_port_by_port_.at(port);
            if (source_port == 0xffffU) return {};
            const auto f = decode_node_net(node_net_.at(node));
            return {f.x,f.y,f.delay,source_port,f.reachable};
        }
        const auto* rule=reverse_net_to(port);
        if(!rule) return {};
        const auto f=reverse_net_facts(cell_from_node(node),rule->slot);
        return {f.x,f.y,f.delay,rule->source_port,f.reachable};
    }
    [[nodiscard]] bool node_net_facts_active() const { return node_net_active_
#ifdef P42_GEOMETRY_FACTS
        ||geometry_net_active_
#endif
        ; }
#ifdef P42_GEOMETRY_FACTS
    [[nodiscard]] EndpointNetFacts final_endpoint_net_facts(std::uint32_t node,std::uint16_t port,
                                                           int original_x,int original_y) const {
        if(!geometry_net_active_)return final_endpoint_net_facts(node,port);
        const auto source_port=reverse_source_port_by_port_.at(port);
        if(source_port==0xffffU)return {};
        const auto group=reverse_geometry_by_port_[port];
        // Original coordinates are validated parse facts. No node/port division.
        const auto cell=std::size_t(original_y)*width_+static_cast<unsigned>(original_x);
        const auto f=decode_node_net(geometry_net_.at(cell*geometry_stride_+2U*group+1U));
        return {f.x,f.y,f.delay,source_port,f.reachable};
    }
    [[nodiscard]] bool geometry_net_active()const{return geometry_net_active_;}
#ifdef P43_DUAL_GEOMETRY
    struct EndpointGeometryWords {
        std::uint32_t first=kInvalidNode,last=kInvalidNode;
    };
    // The compact full-domain caller supplies validated parse facts and tests
    // geometry_net_active() once per stream. These are independent cell loads;
    // return both before the caller branches on the first Net's reachability.
    [[nodiscard]] EndpointGeometryWords endpoint_geometry_words(
        const EndpointFacts& source,const EndpointFacts& target)const {
        const auto f=forward_geometry_by_port_[source.port];
        const auto r=reverse_geometry_by_port_[target.port];
        const auto* geometry=geometry_net_.data();
        EndpointGeometryWords pair;
        if(f!=0xffU)pair.first=geometry[source.cell*geometry_stride_+2U*f];
        if(r!=0xffU)pair.last=geometry[target.cell*geometry_stride_+2U*r+1U];
        return pair;
    }
#endif
#ifdef P43_PIPELINE
    void prefetch_endpoint_geometry(const EndpointFacts& source,const EndpointFacts& target)const {
#if defined(__GNUC__) || defined(__clang__)
        if(!geometry_net_active_)return;
        const auto f=forward_geometry_by_port_[source.port];
        const auto r=reverse_geometry_by_port_[target.port];
        if(f!=0xffU)__builtin_prefetch(geometry_net_.data()+source.cell*geometry_stride_+2U*f,0,1);
        if(r!=0xffU)__builtin_prefetch(geometry_net_.data()+target.cell*geometry_stride_+2U*r+1U,0,1);
#else
        (void)source;(void)target;
#endif
    }
#endif
    [[nodiscard]] std::size_t geometry_group_count()const{return geometry_representatives_.size();}
    [[nodiscard]] std::size_t geometry_payload_bytes()const{return geometry_net_.size()*sizeof(std::uint32_t);}
    [[nodiscard]] std::size_t legacy_node_payload_bytes()const{return node_net_.size()*sizeof(std::uint32_t);}
#endif
#endif
    // True only when a Net-only target requires a final movement opposite to
    // the query's monotone axis direction. The ordinary limited-bend primary
    // search cannot reach such a target without a fold-back detour.
    [[nodiscard]] bool primary_monotone_impossible(
        std::uint16_t target_port, int dx, int dy) const;

  private:
#ifdef P42_NODE_NET_FACTS
    static NetFacts decode_node_net(std::uint32_t entry) {
        if(entry==kInvalidNode)return {};
        return {static_cast<int>(entry&127U),static_cast<int>((entry>>7U)&1023U),
                static_cast<std::uint16_t>(entry>>17U),true};
    }
    [[nodiscard]] bool can_use_node_nets() const;
    void precompute_node_nets();
    [[nodiscard]] std::uint32_t legacy_node_net_word(std::size_t cell,
                                                   std::uint16_t slot,bool reverse) const;
    bool node_net_active_=false;
    std::vector<std::uint32_t> node_net_;
    std::vector<std::uint16_t> reverse_source_port_by_port_;
#ifdef P42_GEOMETRY_FACTS
    [[nodiscard]] bool initialize_geometry_layout();
    void precompute_geometry_nets();
    [[nodiscard]] std::uint32_t legacy_geometry_word(std::size_t cell,std::uint16_t slot,bool reverse)const;
    void check_geometry_endpoint_node(std::uint32_t node)const;
    bool geometry_net_active_=false;
    std::size_t geometry_stride_=0;
    std::vector<std::uint32_t> geometry_net_;
    std::vector<std::uint16_t> geometry_representatives_;
    std::vector<std::uint8_t> geometry_by_slot_,forward_geometry_by_port_,reverse_geometry_by_port_;
#endif
#endif
    [[nodiscard]] std::uint16_t lookup_port(std::string_view name) const;

    struct ResolvedNet {
        std::uint32_t destination = kInvalidNode;
        std::uint16_t delay = 0;
    };

    [[nodiscard]] std::size_t cell(std::size_t x, std::size_t y) const {
        return y * width_ + x;
    }
    [[nodiscard]] const BlockGap* block_containing(int x, int y) const;
    [[nodiscard]] ResolvedNet resolve_net(int x, int y, const NetRule& rule) const;
    [[nodiscard]] std::uint32_t crossing_delay(int x1, int y1, int x2, int y2) const;
    void ensure_periodic_shift_safe() const;
    void load_instances(const std::filesystem::path& path);
    void load_ports(const std::filesystem::path& path);
    void load_arcs(const std::filesystem::path& path);
    void load_nets(const std::filesystem::path& path);
    void load_gaps(const std::filesystem::path& path);
    void precompute_nets();

    std::size_t width_ = 0;
    std::size_t height_ = 0;
    std::size_t instance_count_ = 0;
    std::vector<std::uint8_t> exists_;
    std::vector<std::string> port_names_;
    std::unordered_map<std::string, std::uint16_t> port_ids_;
    std::vector<std::uint16_t> port_lookup_ids_;
#ifdef P40_PACKED_PORT_KEYS
    struct PortKeySlot {
        std::uint64_t key=0;
        std::uint16_t id=0xffffU;
    };
    static_assert(sizeof(PortKeySlot)==16,"P40 fixed 16-byte packed-key slot");
    std::vector<PortKeySlot> port_key_slots_;
#endif
    std::size_t port_lookup_mask_ = 0;
    std::vector<std::vector<Arc>> arcs_from_;
    std::vector<std::vector<Arc>> reverse_arcs_from_;
    std::vector<std::int16_t> search_state_slot_by_port_;
    std::uint16_t search_state_port_count_ = 0;
    std::vector<NetRule> net_rules_;
    std::vector<std::int16_t> net_slot_by_port_;
    std::vector<std::int16_t> reverse_net_slot_by_port_;
    std::vector<LineGap> line_gaps_;
    std::vector<std::uint8_t> vertical_line_sites_;
    std::vector<std::uint8_t> horizontal_line_sites_;
    std::vector<std::uint32_t> vertical_line_delay_by_site_;
    std::vector<std::uint32_t> horizontal_line_delay_by_site_;
    std::vector<std::uint16_t> vertical_line_count_by_site_;
    std::vector<std::uint16_t> horizontal_line_count_by_site_;
    std::vector<std::uint32_t> vertical_line_delay_prefix_;
    std::vector<std::uint32_t> horizontal_line_delay_prefix_;
    std::vector<std::uint16_t> vertical_line_count_prefix_;
    std::vector<std::uint16_t> horizontal_line_count_prefix_;
    std::vector<BlockGap> block_gaps_;
    std::vector<std::uint32_t> net_destinations_;
    std::vector<std::uint16_t> net_delays_;
#ifdef P14_PACKED_NET
    // Replace two forward arrays with x16/y16/delay16 in one uint64 record.
    // x=65535 means unreachable. Larger architectures retain legacy arrays.
    bool packed_net_active_=false;
    std::vector<std::uint64_t> packed_net_;
#endif
    std::vector<std::uint32_t> reverse_net_sources_;
    std::vector<std::uint16_t> reverse_net_delays_;
#ifdef P38_PACKED_REVERSE_NET
    // Fixed PANGOTR6 layout: x7 | y10 | fee15. 0xffffffff is unreachable;
    // valid x<=119 and y<=549 ensure it cannot collide with a real record.
    bool packed_reverse_net_active_=false;
    std::vector<std::uint32_t> packed_reverse_net_;
#endif
    mutable std::vector<std::uint8_t> periodic_shift_safe_;
    mutable bool line_timing_enabled_ = false;
    mutable std::uint64_t line_timing_calls_ = 0;
    mutable std::uint64_t line_timing_nanoseconds_ = 0;
};

class ExactEngine {
  public:
    explicit ExactEngine(const Architecture& architecture);

    [[nodiscard]] std::vector<std::uint32_t>
    shortest_paths(std::uint32_t source, const std::vector<std::uint32_t>& targets);

    [[nodiscard]] std::uint64_t settled_nodes() const { return settled_nodes_; }
    [[nodiscard]] std::uint64_t relaxed_edges() const { return relaxed_edges_; }

  private:
    const Architecture& architecture_;
    std::vector<std::uint32_t> distances_;
    std::vector<std::uint32_t> reverse_distances_;
    std::vector<std::uint32_t> multi_distances_;
    std::vector<std::uint32_t> touched_;
    std::vector<std::uint32_t> reverse_touched_;
    std::uint64_t settled_nodes_ = 0;
    std::uint64_t relaxed_edges_ = 0;
};

} // namespace pango
