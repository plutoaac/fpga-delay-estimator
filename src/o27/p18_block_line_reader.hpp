#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <istream>
#include <memory>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#ifdef P46_DELIMITER_SSE
#include <emmintrin.h>
#include <immintrin.h>
#endif
#if defined(C100_CORE) && !defined(C100_READER_AVX2)
#define C100_READER_AVX2 1   // C100 builds: 32-byte AVX2 steps (runtime dispatch)
#endif
#if defined(C100_CORE) && !defined(C100_READER_DIRECT)
#define C100_READER_DIRECT 1 // C100 builds: one sgetn per 4 MB block (no second copy)
#endif
#if defined(C100_CORE) && !defined(C100_READER_ROWMASK)
#define C100_READER_ROWMASK 1   // C100 builds: one 64-byte mask per row when 64 bytes are readable
#endif
#if defined(C100_CORE) && !defined(C100_INPUT_MMAP_DEFAULT)
#define C100_INPUT_MMAP_DEFAULT 0   // windowed input is opt-in (C100_INPUT_MMAP=1)
#endif
#if defined(C100_CORE) && !defined(C100_INPUT_DIRECT_DEFAULT)
#define C100_INPUT_DIRECT_DEFAULT 1 // direct-read input windows; C100_INPUT_DIRECT=0 keeps the stream
#endif
#if defined(C100_CORE)
#include "c100_direct_io.hpp"
#if defined(__linux__)
#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <fstream>
#endif
#endif

namespace pango::p18 {

#if defined(C100_CORE)
// Request-file windows for the block reader (C100_INPUT_MMAP=1).  Linux maps
// each window (MAP_POPULATE) and unmaps it before the next one; elsewhere the
// window is read into a buffer (same reader logic, testing only).  With
// `direct` (C100_INPUT_DIRECT=1) every window is read with unbuffered I/O
// (O_DIRECT / FILE_FLAG_NO_BUFFERING, c100io::DirectReader) into an aligned
// buffer on Linux and Windows.
class C100InputWindows {
  public:
#ifndef C100_INPUT_WINDOW_BYTES
#define C100_INPUT_WINDOW_BYTES (std::size_t(16) << 20)
#endif
    static constexpr std::size_t kWindow = C100_INPUT_WINDOW_BYTES;
#ifndef C100_INPUT_DIRECT_WINDOW_BYTES
#define C100_INPUT_DIRECT_WINDOW_BYTES (std::size_t(16) << 20)   // direct reads: 16 MB buffer
#endif
    static constexpr std::size_t kDirectWindow = C100_INPUT_DIRECT_WINDOW_BYTES;
    C100InputWindows() = default;
    C100InputWindows(const C100InputWindows&) = delete;
    C100InputWindows& operator=(const C100InputWindows&) = delete;
    ~C100InputWindows() {
        release();
#if defined(__linux__)
        if (fd_ >= 0) ::close(fd_);
#endif
    }
    bool open(const char* path, std::uint64_t start, bool direct = false) {
        if (direct) {
            auto reader = std::make_unique<pango::c100io::DirectReader>();
            if (!reader->open(path)) return false;
            size_ = reader->size();
            page_ = pango::c100io::kDirectAlign;
            window_ = kDirectWindow;
            if (window_ % page_ != 0) return false;
            direct_buffer_ = std::make_unique<pango::c100io::AlignedBuffer>(window_ + page_);
            direct_ = std::move(reader);
            next_ = start;
            return start <= size_;
        }
#if defined(__linux__)
        fd_ = ::open(path, O_RDONLY);
        if (fd_ < 0) return false;
        struct stat st;
        if (::fstat(fd_, &st) != 0 || !S_ISREG(st.st_mode)) return false;
        size_ = static_cast<std::uint64_t>(st.st_size);
        (void)::posix_fadvise(fd_, 0, 0, POSIX_FADV_SEQUENTIAL);
        const long page = ::sysconf(_SC_PAGESIZE);
        page_ = page > 0 ? static_cast<std::uint64_t>(page) : 4096U;
        if (kWindow % page_ != 0) return false;
#else
        in_.open(path, std::ios::binary | std::ios::ate);
        if (!in_) return false;
        size_ = static_cast<std::uint64_t>(in_.tellg());
#endif
        next_ = start;
        return start <= size_;
    }
    // The next window [data, data + length); false at the end of the file.
    bool next(const char*& data, std::size_t& length) {
        release();
        if (next_ >= size_) return false;
        const std::uint64_t aligned = next_ - next_ % page_;
        const std::size_t span = static_cast<std::size_t>(std::min<std::uint64_t>(window_, size_ - aligned));
        if (direct_) {
            const std::size_t request = (span + page_ - 1) / page_ * page_;
            if (direct_->read_at(aligned, direct_buffer_->data(), request) < span)
                throw std::runtime_error("failed while reading input CSV");
            data = direct_buffer_->data() + (next_ - aligned);
            length = span - static_cast<std::size_t>(next_ - aligned);
            next_ = aligned + span;
            return true;
        }
#if defined(__linux__)
        void* mapped = ::mmap(nullptr, span, PROT_READ, MAP_PRIVATE | MAP_POPULATE, fd_, static_cast<off_t>(aligned));
        const char* base;
        if (mapped == MAP_FAILED) {
            // A file system that cannot map it: the same bytes by plain reads.
            buffer_.resize(span);
            for (std::size_t done = 0; done < span;) {
                const ssize_t got = ::pread(fd_, buffer_.data() + done, span - done, static_cast<off_t>(aligned + done));
                if (got < 0 && errno == EINTR) continue;
                if (got <= 0) throw std::runtime_error("failed while reading input CSV");
                done += static_cast<std::size_t>(got);
            }
            base = buffer_.data();
        } else {
            map_ = mapped;
            map_bytes_ = span;
            base = static_cast<const char*>(mapped);
        }
#else
        buffer_.resize(span);
        in_.seekg(static_cast<std::streamoff>(aligned));
        in_.read(buffer_.data(), static_cast<std::streamsize>(span));
        if (!in_) throw std::runtime_error("failed while reading input CSV");
        const char* base = buffer_.data();
#endif
        data = base + (next_ - aligned);
        length = span - static_cast<std::size_t>(next_ - aligned);
        next_ = aligned + span;
        return true;
    }

  private:
    void release() {
#if defined(__linux__)
        if (map_ != nullptr) {
            ::munmap(map_, map_bytes_);
            map_ = nullptr;
        }
#endif
    }
    std::uint64_t size_ = 0, next_ = 0, page_ = 4096;
    std::size_t window_ = kWindow;
    std::unique_ptr<pango::c100io::DirectReader> direct_;
    std::unique_ptr<pango::c100io::AlignedBuffer> direct_buffer_;
#if defined(__linux__)
    int fd_ = -1;
    void* map_ = nullptr;
    std::size_t map_bytes_ = 0;
    std::vector<char> buffer_;
#else
    std::ifstream in_;
    std::vector<char> buffer_;
#endif
};
#endif

// Bounded block input for the traditional sorted two-column path only.
// Construct AFTER the existing header getline: reads consume the same
// istream, including any bytes already prefetched by its filebuf.
// A returned view is valid until the next next() call (or destruction).
// Ordinary rows are views into the block. Only crossing rows use spill_.
// Delimiter handling is intentionally identical to getline(..., '\n'):
// CR is not removed here, blank rows are returned, and no trailing empty
// row is invented after a final newline. Caller retains all CSV validation.
class BlockLineReader {
  public:
    static constexpr std::size_t kBlockBytes = 256U * 1024U;

    // Readable slack after the block (never filled from the input): a row
    // taken from the block may be read up to kTailPad bytes past its end.
    static constexpr std::size_t kTailPad = 64U;

    explicit BlockLineReader(std::istream& input,
                             std::size_t block_bytes = kBlockBytes)
        : input_(input), block_bytes_(validated_size(block_bytes)), storage_(block_bytes_ + kTailPad) {
        base_ = storage_.data();
        limit_ = storage_.data() + storage_.size();
    }

    // True when the n bytes after the end of `row` (the view returned by the
    // latest next() call, or a prefix of it) are readable memory: the block
    // slack or the rest of the current input window.  Rows assembled in
    // spill_ never qualify.
    bool tail_readable(std::string_view row, std::size_t n) const {
        return row_limit_ != nullptr &&
               n <= static_cast<std::size_t>(row_limit_ - (row.data() + row.size()));
    }
#if defined(C100_CORE)
    // Read the rest of the file (from byte `start`, the stream position after
    // the header) through C100InputWindows instead of the stream.  Returns
    // false (and keeps the stream) if the file cannot be opened that way.
    bool use_input_windows(const char* path, std::uint64_t start, bool direct = false) {
        auto windows = std::make_unique<C100InputWindows>();
        if (!windows->open(path, start, direct)) return false;
        windows_ = std::move(windows);
        return true;
    }
#endif

    bool next(std::string_view& row) {
        return next(row, []() {});
    }
    // The unread part of the block, for a caller that decodes rows itself. Only rows starting at least
    // 64 readable bytes before the end may be taken this way; fast_commit gives back where it stopped.
    const char* fast_cursor() const { return base_ + position_; }
    const char* fast_stop() const { return available_ >= 64U ? base_ + available_ - 63U : base_; }
    void fast_commit(const char* cursor) { position_ = static_cast<std::size_t>(cursor - base_); }
#ifdef P46_DELIMITER_SSE
    std::size_t sole_comma()const {
        return comma_count_==1?comma_position_:std::string_view::npos;
    }
#endif

    // The callback consumes all previously returned views immediately before
    // their backing storage can change. It must not recursively read input.
    // This permits a bounded batch of leases without copying ordinary rows.
    template<class BeforeInvalidate>
    bool next(std::string_view& row, BeforeInvalidate&& before_invalidate) {
        row = {};
        row_limit_ = nullptr;
        if (!spill_.empty()) before_invalidate();
        spill_.clear();
#ifdef P46_DELIMITER_SSE
        comma_count_=0;comma_position_=std::string_view::npos;
#endif
#if defined(P46_DELIMITER_SSE) && defined(C100_READER_ROWMASK) && C100_READER_ROWMASK
        // Row mask fast path: with 64 readable bytes from the row start (block
        // slack or the rest of the input window) and the newline among the
        // available bytes in them, one 64-byte newline / comma mask gives the
        // row, its comma count (saturating at 2) and its first comma, exactly
        // as the scan below.  Otherwise nothing has changed and the scan runs.
        if (position_ < available_ && limit_ - (base_ + position_) >= 64) {
            const char* first = base_ + position_;
            std::uint64_t newlines = 0, commas = 0;
            row_masks(first, newlines, commas);
            const std::size_t remaining = available_ - position_;
            if (remaining < 64U) {
                const std::uint64_t valid = (std::uint64_t(1) << remaining) - 1U;
                newlines &= valid;
                commas &= valid;
            }
            if (newlines) {
                const unsigned length = unsigned(__builtin_ctzll(newlines));
                commas &= (std::uint64_t(1) << length) - 1U;
                if (commas) {
                    comma_position_ = unsigned(__builtin_ctzll(commas));
                    comma_count_ = (commas & (commas - 1U)) ? 2U : 1U;
                }
                position_ += length + 1U;
                row = std::string_view(first, length);
                row_limit_ = limit_;
                return true;
            }
        }
#endif
        for (;;) {
            if (position_ == available_) {
                before_invalidate();
                if (!refill()) {
                if (failed_) {
#if defined(__GLIBCXX__)
                    // libstdc++ getline completes its no-character failbit
                    // check after catching a streambuf exception. libc++
                    // returns with badbit only. Match the host library in
                    // this exceptional path; ordinary file reads are shared.
                    if (spill_.empty()) input_.setstate(std::ios::failbit);
#endif
                    return false;
                }
                input_.setstate(std::ios::eofbit |
                    (spill_.empty() ? std::ios::failbit : std::ios::goodbit));
                if (spill_.empty()) return false;
                row = spill_;
                return true;
                }
            }
            const char* first = base_ + position_;
            const std::size_t remaining = available_ - position_;
#ifdef P46_DELIMITER_SSE
            // Find the newline and account for CSV commas in the same bounded
            // scan. Mask bytes following a newline before counting commas.
            // Crossing rows retain their exact position through spill_.size().
            const char* newline=nullptr;
            std::size_t scanned=0;
#if defined(C100_READER_AVX2) && C100_READER_AVX2 && (defined(__GNUC__) || defined(__clang__))
            if(avx2_)newline=scan32(first,remaining,scanned);
            if(!newline)
#endif
            while(scanned+16U<=remaining){
                const auto bytes=_mm_loadu_si128(reinterpret_cast<const __m128i*>(first+scanned));
                const unsigned newlines=unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(bytes,_mm_set1_epi8('\n'))));
                unsigned commas=unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(bytes,_mm_set1_epi8(','))));
                if(newlines){
                    const auto lane=unsigned(__builtin_ctz(newlines));
                    commas&=(1U<<lane)-1U;
                    newline=first+scanned+lane;
                }
                if(commas&&comma_count_<2){
                    if(!comma_count_)comma_position_=spill_.size()+scanned+unsigned(__builtin_ctz(commas));
                    comma_count_=comma_count_||(commas&(commas-1U))?2U:1U;
                }
                if(newline)break;
                scanned+=16U;
            }
            if(!newline){
                for(;scanned<remaining;++scanned){
                    const auto ch=first[scanned];
                    if(ch=='\n'){newline=first+scanned;break;}
                    if(ch==','&&comma_count_<2){
                        if(!comma_count_)comma_position_=spill_.size()+scanned;
                        ++comma_count_;
                    }
                }
            }
#else
            const char* newline = static_cast<const char*>(
                std::memchr(first, '\n', remaining));
#endif
            if (newline != nullptr) {
                const std::size_t length = static_cast<std::size_t>(newline - first);
                position_ += length + 1U;
                if (spill_.empty()) {
                    row = std::string_view(first, length);
                    row_limit_ = limit_;
                } else {
                    spill_.append(first, length);
                    row = spill_;
                }
                return true;
            }
            position_ = available_;
            spill_.append(first, remaining);
        }
    }

  private:
#if defined(P46_DELIMITER_SSE) && defined(C100_READER_ROWMASK) && C100_READER_ROWMASK
    // Newline and comma bit masks of the 64 bytes at `first` (bit i = byte i).
    static void row_masks(const char* first, std::uint64_t& newlines, std::uint64_t& commas) {
#if defined(__AVX2__)
        const __m256i nl = _mm256_set1_epi8('\n'), cm = _mm256_set1_epi8(',');
        const __m256i a = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(first));
        const __m256i b = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(first + 32));
        newlines = std::uint64_t(std::uint32_t(_mm256_movemask_epi8(_mm256_cmpeq_epi8(a, nl)))) |
                   (std::uint64_t(std::uint32_t(_mm256_movemask_epi8(_mm256_cmpeq_epi8(b, nl)))) << 32U);
        commas = std::uint64_t(std::uint32_t(_mm256_movemask_epi8(_mm256_cmpeq_epi8(a, cm)))) |
                 (std::uint64_t(std::uint32_t(_mm256_movemask_epi8(_mm256_cmpeq_epi8(b, cm)))) << 32U);
#else
        const __m128i nl = _mm_set1_epi8('\n'), cm = _mm_set1_epi8(',');
        newlines = 0;
        commas = 0;
        for (unsigned k = 0; k < 4U; ++k) {
            const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(first + 16U * k));
            newlines |= std::uint64_t(unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(v, nl)))) << (16U * k);
            commas |= std::uint64_t(unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(v, cm)))) << (16U * k);
        }
#endif
    }
#endif
#if defined(P46_DELIMITER_SSE) && defined(C100_READER_AVX2) && C100_READER_AVX2 && (defined(__GNUC__) || defined(__clang__))
    // 32-byte steps of the same scan; stops at the first newline or when
    // fewer than 32 bytes remain (the 16-byte loop then continues at `scanned`).
    __attribute__((target("avx2")))
    const char* scan32(const char* first,std::size_t remaining,std::size_t& scanned){
        const __m256i nl=_mm256_set1_epi8('\n'),cm=_mm256_set1_epi8(',');
        while(scanned+32U<=remaining){
            const auto bytes=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(first+scanned));
            const unsigned newlines=unsigned(_mm256_movemask_epi8(_mm256_cmpeq_epi8(bytes,nl)));
            unsigned commas=unsigned(_mm256_movemask_epi8(_mm256_cmpeq_epi8(bytes,cm)));
            const char* newline=nullptr;
            if(newlines){
                const auto lane=unsigned(__builtin_ctz(newlines));
                commas&=lane?((1U<<lane)-1U):0U;
                newline=first+scanned+lane;
            }
            if(commas&&comma_count_<2){
                if(!comma_count_)comma_position_=spill_.size()+scanned+unsigned(__builtin_ctz(commas));
                comma_count_=comma_count_||(commas&(commas-1U))?2U:1U;
            }
            if(newline)return newline;
            scanned+=32U;
        }
        return nullptr;
    }
    bool avx2_=(__builtin_cpu_init(),__builtin_cpu_supports("avx2")!=0);
#endif
    static std::size_t validated_size(std::size_t bytes) {
        if (bytes == 0 || bytes > static_cast<std::size_t>(
                std::numeric_limits<std::streamsize>::max())) {
            throw std::invalid_argument("invalid P18 input block size");
        }
        return bytes;
    }

    bool refill() {
        if (finished_) return false;
        position_ = 0;
        available_ = 0;
#if defined(C100_CORE)
        if (windows_) {
            const char* data = nullptr;
            std::size_t length = 0;
            if (!windows_->next(data, length)) {
                finished_ = true;
                return false;
            }
            base_ = data;
            available_ = length;
            limit_ = data + length;
            return true;
        }
#endif
        std::istream::sentry sentry(input_, true);
        if (!sentry) {
            finished_ = failed_ = true;
            return false;
        }
        try {
            std::streambuf* buffer = input_.rdbuf();
            using Traits = std::char_traits<char>;
#if defined(C100_READER_DIRECT) && C100_READER_DIRECT
            // One request for the whole block: a std::filebuf hands over its
            // get area and reads the remainder directly into the block.
            const std::streamsize count = buffer->sgetn(storage_.data(), static_cast<std::streamsize>(block_bytes_));
            if (count <= 0) {
                finished_ = true;
                return false;
            }
            available_ = static_cast<std::size_t>(count);
            return true;
#endif
            // Force refill before querying in_avail(). For a filebuf this
            // ensures the reported span is the actual get area, not the
            // showmanyc() estimate of unread file size. sgetn() then consumes
            // buffered bytes only: an I/O exception cannot discard an earlier
            // complete row hidden inside a partially completed read().
            const auto first = buffer->sgetc();
            if (Traits::eq_int_type(first, Traits::eof())) {
                finished_ = true;
                return false;
            }
            const std::streamsize buffered = buffer->in_avail();
            if (buffered > 0) {
                const std::streamsize wanted = std::min(
                    buffered, static_cast<std::streamsize>(block_bytes_));
                const std::streamsize count = buffer->sgetn(storage_.data(), wanted);
                if (count <= 0) throw std::ios_base::failure("P18 buffered read made no progress");
                available_ = static_cast<std::size_t>(count);
            } else {
                // Support streambufs which deliberately expose no get area.
                // Production std::filebuf takes the bounded block path above.
                storage_[0] = Traits::to_char_type(buffer->sbumpc());
                available_ = 1;
            }
            return true;
        } catch (...) {
            const auto exception = std::current_exception();
            const bool rethrow = (input_.exceptions() & std::ios::badbit) != 0;
            finished_ = failed_ = true;
            // getline also drops an unfinished row on a streambuf exception;
            // preserve the underlying exception when badbit is in the mask.
            try { input_.setstate(std::ios::badbit); } catch (...) {}
            if (rethrow) std::rethrow_exception(exception);
            return false;
        }
    }

    std::istream& input_;
    std::size_t block_bytes_;                   // bytes read per block; storage_ adds kTailPad
    std::vector<char> storage_;
    const char* base_ = nullptr;                // storage_.data(), or the current input window
    const char* limit_ = nullptr;               // end of readable memory after base_
    const char* row_limit_ = nullptr;           // limit_ for a block row, nullptr for a spill row
#if defined(C100_CORE)
    std::unique_ptr<C100InputWindows> windows_;
#endif
    std::string spill_;
    std::size_t position_ = 0;
    std::size_t available_ = 0;
    bool finished_ = false;
    bool failed_ = false;
#ifdef P46_DELIMITER_SSE
    unsigned comma_count_=0;
    std::size_t comma_position_=std::string_view::npos;
#endif
};

} // namespace pango::p18
