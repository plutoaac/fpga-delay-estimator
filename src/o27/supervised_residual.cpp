#include "supervised_residual.hpp"

#include "sha256.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace pango {
namespace {

template <typename T>
T checked_product(T first, T second, const char* label) {
    if (first != 0 && second > std::numeric_limits<T>::max() / first) {
        throw std::runtime_error(std::string("PANGOML1 size overflow: ") + label);
    }
    return first * second;
}

class Reader {
  public:
    explicit Reader(const std::filesystem::path& path) {
        std::ifstream stream(path, std::ios::binary | std::ios::ate);
        if (!stream) {
            throw std::runtime_error("cannot open supervised residual model: " +
                                     path.string());
        }
        const std::streamoff length = stream.tellg();
        if (length < 0) {
            throw std::runtime_error("cannot size supervised residual model");
        }
        bytes_.resize(static_cast<std::size_t>(length));
        stream.seekg(0);
        if (!bytes_.empty()) {
            stream.read(reinterpret_cast<char*>(bytes_.data()),
                        static_cast<std::streamsize>(bytes_.size()));
        }
        if (!stream) {
            throw std::runtime_error("cannot read supervised residual model");
        }
    }

    template <typename T>
    T scalar(const char* label) {
        static_assert(std::is_trivially_copyable<T>::value,
                      "binary scalar must be trivially copyable");
        require(sizeof(T), label);
        T result{};
        std::memcpy(&result, bytes_.data() + offset_, sizeof(T));
        offset_ += sizeof(T);
        return result;
    }

    template <typename T>
    std::vector<T> vector(std::size_t count, const char* label) {
        const std::size_t bytes = checked_product(count, sizeof(T), label);
        require(bytes, label);
        std::vector<T> result(count);
        if (bytes != 0) {
            std::memcpy(result.data(), bytes_.data() + offset_, bytes);
        }
        offset_ += bytes;
        return result;
    }

    Sha256Digest digest(const char* label) {
        require(32, label);
        Sha256Digest result{};
        std::memcpy(result.data(), bytes_.data() + offset_, result.size());
        offset_ += result.size();
        return result;
    }

    [[nodiscard]] std::size_t offset() const { return offset_; }
    [[nodiscard]] std::size_t size() const { return bytes_.size(); }
    [[nodiscard]] const std::uint8_t* data() const { return bytes_.data(); }

  private:
    void require(std::size_t count, const char* label) const {
        if (count > bytes_.size() - std::min(offset_, bytes_.size())) {
            throw std::runtime_error(std::string("truncated PANGOML1 while reading ") +
                                     label);
        }
    }

    std::vector<std::uint8_t> bytes_;
    std::size_t offset_ = 0;
};

} // namespace

SupervisedResidualModel::SupervisedResidualModel(
    const std::filesystem::path& path,
    const Architecture& architecture,
    const std::filesystem::path& arch_directory,
    const std::filesystem::path& profile_path) {
    Reader reader(path);
    const auto magic = reader.vector<char>(8, "magic");
    if (magic.size() != 8 || std::memcmp(magic.data(), "PANGOML1", 8) != 0) {
        throw std::runtime_error("invalid supervised residual model magic");
    }
    const std::uint32_t version = reader.scalar<std::uint32_t>("version");
    width_ = reader.scalar<std::uint32_t>("width");
    height_ = reader.scalar<std::uint32_t>("height");
    port_count_ = reader.scalar<std::uint32_t>("port count");
    region_count_ = reader.scalar<std::uint32_t>("region count");
    const std::uint32_t x_cut_count = reader.scalar<std::uint32_t>("x cut count");
    y_band_size_ = reader.scalar<std::uint32_t>("y band size");
    y_band_count_ = reader.scalar<std::uint32_t>("y band count");
    distance_band_count_ = reader.scalar<std::uint32_t>("distance band count");
    const std::uint32_t signature_count = reader.scalar<std::uint32_t>(
        "signature count");
    correction_cap_ = reader.scalar<std::int32_t>("correction cap");
    const std::uint32_t reserved = reader.scalar<std::uint32_t>("reserved");
    if (version != 1 || reserved != 0 || correction_cap_ <= 0 ||
        width_ != architecture.width() || height_ != architecture.height() ||
        port_count_ != architecture.port_count() || x_cut_count == 0 ||
        y_band_size_ == 0 || y_band_count_ == 0 ||
        y_band_count_ != (height_ + y_band_size_ - 1) / y_band_size_ ||
        region_count_ != (x_cut_count + 1) * y_band_count_ ||
        distance_band_count_ != 576) {
        throw std::runtime_error("PANGOML1 is incompatible with the architecture");
    }

    constexpr std::array<const char*, 5> kArchitectureFiles{
        "SRB_Inst.json", "SRB_Port.json", "SRB_Arc.json",
        "SRB_Net.json", "SRB_Gap.json"};
    for (const char* name : kArchitectureFiles) {
        const Sha256Digest expected = reader.digest("architecture hash");
        if (sha256_file(arch_directory / name) != expected) {
            throw std::runtime_error(std::string("PANGOML1 architecture hash mismatch: ") +
                                     name);
        }
    }
    const Sha256Digest expected_profile = reader.digest("profile hash");
    if (sha256_file(profile_path) != expected_profile) {
        throw std::runtime_error("PANGOML1 profile hash mismatch");
    }
    const Sha256Digest expected_payload = reader.digest("payload hash");
    const std::size_t payload_offset = reader.offset();
    const Sha256Digest actual_payload = sha256_bytes(
        reader.data() + payload_offset, reader.size() - payload_offset);
    if (actual_payload != expected_payload) {
        throw std::runtime_error("PANGOML1 payload hash mismatch");
    }

    const std::size_t ports = port_count_;
    const std::size_t pair_count = checked_product(ports, ports, "pair table");
    const std::size_t pair_quadrant_count = checked_product(
        pair_count, std::size_t{9}, "pair-quadrant table");
    const std::size_t region_pair_count = checked_product(
        static_cast<std::size_t>(region_count_),
        static_cast<std::size_t>(region_count_), "region-pair table");
    x_cuts_ = reader.vector<std::int16_t>(x_cut_count, "x cuts");
    pair_correction_ = reader.vector<std::int16_t>(pair_count, "pair correction");
    pair_quadrant_correction_ = reader.vector<std::int16_t>(
        pair_quadrant_count, "pair-quadrant correction");
    distance_band_correction_ = reader.vector<std::int16_t>(
        distance_band_count_, "distance-band correction");
    region_pair_correction_ = reader.vector<std::int16_t>(
        region_pair_count, "region-pair correction");
    signature_keys_ = reader.vector<std::uint64_t>(signature_count,
                                                   "signature keys");
    signature_correction_ = reader.vector<std::int16_t>(
        signature_count, "signature correction");
    if (reader.offset() != reader.size()) {
        throw std::runtime_error("unexpected trailing bytes in PANGOML1");
    }
    if (!std::is_sorted(x_cuts_.begin(), x_cuts_.end()) ||
        std::adjacent_find(x_cuts_.begin(), x_cuts_.end()) != x_cuts_.end() ||
        !std::is_sorted(signature_keys_.begin(), signature_keys_.end()) ||
        std::adjacent_find(signature_keys_.begin(), signature_keys_.end()) !=
            signature_keys_.end()) {
        throw std::runtime_error("PANGOML1 keys must be strictly sorted");
    }
}

SupervisedCorrection SupervisedResidualModel::predict(
    const Architecture& architecture,
    std::uint32_t source,
    std::uint32_t target) const {
    const auto [source_x, source_y] = architecture.coordinates(source);
    const auto [target_x, target_y] = architecture.coordinates(target);
    if (!architecture.supervised_line_semantics_safe(
            source_x, source_y, target_x, target_y)) {
        return {};
    }
    const int dx = target_x - source_x;
    const int dy = target_y - source_y;
    const auto sign_code = [](int value) -> std::size_t {
        return value < 0 ? 0U : (value > 0 ? 2U : 1U);
    };
    const std::size_t quadrant = sign_code(dx) * 3 + sign_code(dy);
    const std::size_t x_band = std::min<std::size_t>(
        static_cast<std::size_t>(std::abs(dx)) / 8, 15);
    const std::size_t y_band = std::min<std::size_t>(
        static_cast<std::size_t>(std::abs(dy)) / 16, 35);
    const std::size_t distance_band = x_band * 36 + y_band;
    const auto region_of = [&](int x, int y) -> std::size_t {
        const std::size_t x_region = static_cast<std::size_t>(
            std::upper_bound(x_cuts_.begin(), x_cuts_.end(), x) -
            x_cuts_.begin());
        const std::size_t y_region = static_cast<std::size_t>(y) / y_band_size_;
        return x_region * y_band_count_ + y_region;
    };
    const std::size_t source_region = region_of(source_x, source_y);
    const std::size_t target_region = region_of(target_x, target_y);
    const std::size_t source_port = architecture.port_from_node(source);
    const std::size_t target_port = architecture.port_from_node(target);
    const std::size_t pair = source_port * port_count_ + target_port;
    std::int64_t correction = pair_correction_[pair];
    correction += pair_quadrant_correction_[pair * 9 + quadrant];
    correction += distance_band_correction_[distance_band];
    correction += region_pair_correction_[source_region * region_count_ +
                                          target_region];
    const std::uint64_t signature = architecture.gap_signature(
        source_x, source_y, target_x, target_y);
    const auto signature_iter = std::lower_bound(signature_keys_.begin(),
                                                  signature_keys_.end(), signature);
    if (signature_iter != signature_keys_.end() && *signature_iter == signature) {
        correction += signature_correction_[static_cast<std::size_t>(
            signature_iter - signature_keys_.begin())];
    }
    const bool capped = correction < -correction_cap_ || correction > correction_cap_;
    correction = std::max<std::int64_t>(-correction_cap_,
                                        std::min<std::int64_t>(correction_cap_,
                                                               correction));
    return {true, capped, static_cast<std::int32_t>(correction)};
}

std::size_t SupervisedResidualModel::memory_bytes() const {
    return x_cuts_.capacity() * sizeof(std::int16_t) +
           pair_correction_.capacity() * sizeof(std::int16_t) +
           pair_quadrant_correction_.capacity() * sizeof(std::int16_t) +
           distance_band_correction_.capacity() * sizeof(std::int16_t) +
           region_pair_correction_.capacity() * sizeof(std::int16_t) +
           signature_keys_.capacity() * sizeof(std::uint64_t) +
           signature_correction_.capacity() * sizeof(std::int16_t);
}

} // namespace pango
