#include "fast_model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

namespace pango {
namespace {

template <typename T>
void read_scalar(std::ifstream& stream, T& value, const std::string& label) {
    stream.read(reinterpret_cast<char*>(&value), sizeof(value));
    if (!stream) {
        throw std::runtime_error("truncated model while reading " + label);
    }
}

template <typename T>
void read_vector(std::ifstream& stream,
                 std::vector<T>& values,
                 std::size_t count,
                 const std::string& label) {
    values.resize(count);
    if (count == 0) {
        return;
    }
    stream.read(reinterpret_cast<char*>(values.data()),
                static_cast<std::streamsize>(count * sizeof(T)));
    if (!stream) {
        throw std::runtime_error("truncated model while reading " + label);
    }
}

} // namespace

FastModel::FastModel(const std::filesystem::path& path,
                     const Architecture& architecture) {
    static_assert(sizeof(float) == 4 && sizeof(double) == 8,
                  "model format requires IEEE-754 float32/float64");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        throw std::runtime_error("cannot open fast model: " + path.string());
    }
    std::array<char, 8> magic{};
    stream.read(magic.data(), static_cast<std::streamsize>(magic.size()));
    const bool format_v1 =
        stream && std::memcmp(magic.data(), "PANGOAM1", magic.size()) == 0;
    const bool format_v2 =
        stream && std::memcmp(magic.data(), "PANGOAM2", magic.size()) == 0;
    const bool format_v3 =
        stream && std::memcmp(magic.data(), "PANGOAM3", magic.size()) == 0;
    if (!format_v1 && !format_v2 && !format_v3) {
        throw std::runtime_error("invalid fast-model magic");
    }
    hierarchical_ = format_v2 || format_v3;
    compact_hierarchical_ = format_v3;

    std::uint32_t version = 0;
    std::uint32_t feature_count = 0;
    std::uint32_t reserved = 0;
    read_scalar(stream, version, "version");
    read_scalar(stream, width_, "width");
    read_scalar(stream, height_, "height");
    read_scalar(stream, port_count_, "port count");
    read_scalar(stream, feature_count, "feature count");
    read_scalar(stream, reserved, "reserved header");
    const std::uint32_t expected_version = format_v3 ? 3U : (format_v2 ? 2U : 1U);
    if (version != expected_version || feature_count != 24 || reserved != 0) {
        throw std::runtime_error("unsupported fast-model version or feature layout");
    }
    if (width_ != architecture.width() || height_ != architecture.height() ||
        port_count_ != architecture.port_count()) {
        throw std::runtime_error("fast model does not match the loaded architecture");
    }

    const std::size_t ports = port_count_;
    const std::size_t delta_width = 2 * static_cast<std::size_t>(width_) - 1;
    const std::size_t delta_height = 2 * static_cast<std::size_t>(height_) - 1;
    read_vector(stream, coefficients_, feature_count, "coefficients");
    read_vector(stream, source_bias_, ports, "source biases");
    read_vector(stream, target_bias_, ports, "target biases");
    read_vector(stream, pair_bias_, ports * ports, "port-pair biases");
    read_vector(stream, delta_bias_, delta_width * delta_height, "delta biases");
    if (hierarchical_) {
        std::uint32_t x_cut_count = 0;
        std::uint32_t signature_count = 0;
        read_scalar(stream, region_count_, "region count");
        read_scalar(stream, x_cut_count, "x cut count");
        read_scalar(stream, y_band_size_, "y band size");
        read_scalar(stream, y_band_count_, "y band count");
        read_scalar(stream, distance_band_count_, "distance band count");
        read_scalar(stream, signature_count, "gap-signature count");
        if (x_cut_count == 0 || y_band_size_ == 0 || y_band_count_ == 0 ||
            distance_band_count_ != 576 ||
            region_count_ != (x_cut_count + 1) * y_band_count_ ||
            y_band_count_ != (height_ + y_band_size_ - 1) / y_band_size_) {
            throw std::runtime_error("invalid hierarchical model dimensions");
        }
        read_vector(stream, x_cuts_, x_cut_count, "x region cuts");
        if (!std::is_sorted(x_cuts_.begin(), x_cuts_.end()) ||
            std::adjacent_find(x_cuts_.begin(), x_cuts_.end()) != x_cuts_.end()) {
            throw std::runtime_error("hierarchical x cuts must be strictly sorted");
        }
        std::size_t source_table_ports = ports;
        std::size_t target_table_ports = ports;
        if (compact_hierarchical_) {
            read_scalar(stream, compact_source_count_, "compact source-port count");
            read_scalar(stream, compact_target_count_, "compact target-port count");
            if (compact_source_count_ == 0 || compact_target_count_ == 0 ||
                compact_source_count_ > ports || compact_target_count_ > ports ||
                compact_source_count_ > static_cast<std::uint32_t>(
                                            std::numeric_limits<std::int16_t>::max()) ||
                compact_target_count_ > static_cast<std::uint32_t>(
                                            std::numeric_limits<std::int16_t>::max())) {
                throw std::runtime_error("invalid compact port dimensions");
            }
            std::vector<std::uint16_t> source_ids;
            std::vector<std::uint16_t> target_ids;
            read_vector(stream,
                        source_ids,
                        compact_source_count_,
                        "compact source-port identifiers");
            read_vector(stream,
                        target_ids,
                        compact_target_count_,
                        "compact target-port identifiers");
            source_compact_index_.assign(ports, -1);
            target_compact_index_.assign(ports, -1);
            for (std::size_t index = 0; index < source_ids.size(); ++index) {
                const std::uint16_t port = source_ids[index];
                if (port >= ports || source_compact_index_[port] >= 0) {
                    throw std::runtime_error("invalid or duplicate compact source port");
                }
                source_compact_index_[port] = static_cast<std::int16_t>(index);
            }
            for (std::size_t index = 0; index < target_ids.size(); ++index) {
                const std::uint16_t port = target_ids[index];
                if (port >= ports || target_compact_index_[port] >= 0) {
                    throw std::runtime_error("invalid or duplicate compact target port");
                }
                target_compact_index_[port] = static_cast<std::int16_t>(index);
            }
            source_table_ports = compact_source_count_;
            target_table_ports = compact_target_count_;
        }
        read_vector(stream,
                    pair_quadrant_bias_,
                    source_table_ports * target_table_ports * 9,
                    "port-pair quadrant biases");
        read_vector(stream,
                    source_quadrant_band_bias_,
                    source_table_ports * 9 * distance_band_count_,
                    "source quadrant-band biases");
        read_vector(stream,
                    source_region_bias_,
                    source_table_ports * region_count_,
                    "source-region biases");
        read_vector(stream,
                    region_pair_bias_,
                    static_cast<std::size_t>(region_count_) * region_count_,
                    "region-pair biases");
        read_vector(stream,
                    target_quadrant_band_bias_,
                    target_table_ports * 9 * distance_band_count_,
                    "target quadrant-band biases");
        read_vector(stream, signature_keys_, signature_count, "gap-signature keys");
        if (!std::is_sorted(signature_keys_.begin(), signature_keys_.end()) ||
            std::adjacent_find(signature_keys_.begin(), signature_keys_.end()) !=
                signature_keys_.end()) {
            throw std::runtime_error("gap-signature keys must be strictly sorted");
        }
        read_vector(stream,
                    source_gap_signature_bias_,
                    source_table_ports * signature_count,
                    "source gap-signature biases");
    }
    if (stream.peek() != std::char_traits<char>::eof()) {
        throw std::runtime_error("unexpected trailing bytes in fast model");
    }
}

std::uint32_t FastModel::predict(const Architecture& architecture,
                                 std::uint32_t source,
                                 std::uint32_t target) const {
    if (source == target) {
        return 0;
    }
    const auto [source_x, source_y] = architecture.coordinates(source);
    const auto [target_x, target_y] = architecture.coordinates(target);
    const int dx = target_x - source_x;
    const int dy = target_y - source_y;
    const double abs_x = std::abs(static_cast<double>(dx));
    const double abs_y = std::abs(static_cast<double>(dy));
    const auto line =
        architecture.line_crossing_features(source_x, source_y, target_x, target_y);
    const double source_block_band = 76 <= source_x && source_x <= 89 ? 1.0 : 0.0;
    const double target_block_band = 76 <= target_x && target_x <= 89 ? 1.0 : 0.0;
    const double source_bottom_left = source_x <= 15 && source_y <= 99 ? 1.0 : 0.0;
    const double target_bottom_left = target_x <= 15 && target_y <= 99 ? 1.0 : 0.0;
    const double crosses_right_blocks =
        std::min(source_x, target_x) <= 89 && 90 <= std::max(source_x, target_x) ? 1.0
                                                                                  : 0.0;

    const std::array<double, 24> features = {
        1.0,
        abs_x,
        abs_y,
        std::ceil(abs_x / 10.0),
        std::ceil(abs_y / 12.0),
        abs_x * abs_x / 120.0,
        abs_y * abs_y / 550.0,
        std::hypot(abs_x, abs_y),
        std::log1p(abs_x),
        std::log1p(abs_y),
        dx > 0 ? 1.0 : 0.0,
        dx < 0 ? 1.0 : 0.0,
        dy > 0 ? 1.0 : 0.0,
        dy < 0 ? 1.0 : 0.0,
        dx == 0 ? 1.0 : 0.0,
        dy == 0 ? 1.0 : 0.0,
        static_cast<double>(line.delay),
        static_cast<double>(line.vertical_count),
        static_cast<double>(line.horizontal_count),
        source_block_band,
        target_block_band,
        source_bottom_left,
        target_bottom_left,
        crosses_right_blocks,
    };

    double prediction = 0.0;
    for (std::size_t index = 0; index < features.size(); ++index) {
        prediction += coefficients_[index] * features[index];
    }
    const std::uint16_t source_port = architecture.port_from_node(source);
    const std::uint16_t target_port = architecture.port_from_node(target);
    const std::int16_t compact_source =
        compact_hierarchical_ ? source_compact_index_[source_port]
                              : static_cast<std::int16_t>(source_port);
    const std::int16_t compact_target =
        compact_hierarchical_ ? target_compact_index_[target_port]
                              : static_cast<std::int16_t>(target_port);
    const bool source_known = compact_source >= 0;
    const bool target_known = compact_target >= 0;
    const std::size_t source_index =
        source_known ? static_cast<std::size_t>(compact_source) : 0;
    const std::size_t target_index =
        target_known ? static_cast<std::size_t>(compact_target) : 0;
    const std::size_t target_table_ports =
        compact_hierarchical_ ? compact_target_count_ : port_count_;
    prediction += source_bias_[source_port];
    prediction += target_bias_[target_port];
    const std::size_t raw_pair_index =
        static_cast<std::size_t>(source_port) * port_count_ + target_port;
    prediction += pair_bias_[raw_pair_index];

    const int shifted_x = dx + static_cast<int>(width_) - 1;
    const int shifted_y = dy + static_cast<int>(height_) - 1;
    if (shifted_x >= 0 && shifted_x < 2 * static_cast<int>(width_) - 1 &&
        shifted_y >= 0 && shifted_y < 2 * static_cast<int>(height_) - 1) {
        const std::size_t delta_height = 2 * static_cast<std::size_t>(height_) - 1;
        prediction += delta_bias_[static_cast<std::size_t>(shifted_x) * delta_height +
                                  static_cast<std::size_t>(shifted_y)];
    }

    if (hierarchical_) {
        const auto sign_code = [](int value) -> std::size_t {
            return value < 0 ? 0U : (value > 0 ? 2U : 1U);
        };
        const std::size_t quadrant = sign_code(dx) * 3 + sign_code(dy);
        const std::size_t x_band =
            std::min<std::size_t>(static_cast<std::size_t>(std::abs(dx)) / 8, 15);
        const std::size_t y_band =
            std::min<std::size_t>(static_cast<std::size_t>(std::abs(dy)) / 16, 35);
        const std::size_t distance_band = x_band * 36 + y_band;
        const auto region_of = [&](int x, int y) -> std::size_t {
            const std::size_t x_region = static_cast<std::size_t>(
                std::upper_bound(x_cuts_.begin(), x_cuts_.end(), x) - x_cuts_.begin());
            const std::size_t y_region = static_cast<std::size_t>(y) / y_band_size_;
            return x_region * y_band_count_ + y_region;
        };
        const std::size_t source_region = region_of(source_x, source_y);
        const std::size_t target_region = region_of(target_x, target_y);
        if (source_known && target_known) {
            const std::size_t pair_index =
                source_index * target_table_ports + target_index;
            const std::size_t pair_quadrant_index = pair_index * 9 + quadrant;
            prediction += pair_quadrant_bias_[pair_quadrant_index];
        }
        if (source_known) {
            prediction += source_quadrant_band_bias_[
                (source_index * 9 + quadrant) * distance_band_count_ + distance_band];
            prediction += source_region_bias_[source_index * region_count_ +
                                               source_region];
        }
        prediction += region_pair_bias_[source_region * region_count_ + target_region];
        if (target_known) {
            prediction += target_quadrant_band_bias_[
                (target_index * 9 + quadrant) * distance_band_count_ + distance_band];
        }

        const std::uint64_t signature =
            architecture.gap_signature(source_x, source_y, target_x, target_y);
        const auto signature_iter =
            std::lower_bound(signature_keys_.begin(), signature_keys_.end(), signature);
        if (source_known && signature_iter != signature_keys_.end() &&
            *signature_iter == signature) {
            const std::size_t signature_index = static_cast<std::size_t>(
                signature_iter - signature_keys_.begin());
            prediction += source_gap_signature_bias_[
                source_index * signature_keys_.size() +
                signature_index];
        }
    }

    if (!std::isfinite(prediction)) {
        throw std::runtime_error("fast model produced a non-finite prediction");
    }
    const long long rounded = std::llround(prediction);
    if (rounded <= 0) {
        return 0;
    }
    if (static_cast<unsigned long long>(rounded) >=
        static_cast<unsigned long long>(kInfiniteDelay)) {
        return kInfiniteDelay - 1;
    }
    return static_cast<std::uint32_t>(rounded);
}

} // namespace pango
