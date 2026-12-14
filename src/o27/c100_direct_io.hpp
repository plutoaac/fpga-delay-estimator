#pragma once
// C100 direct output (C100_DIRECT_OUTPUT): the result rows are written to the
// output file with unbuffered I/O -- O_DIRECT on Linux,
// FILE_FLAG_NO_BUFFERING on Windows -- in 4096-byte aligned pieces from a
// 4096-byte aligned buffer, so the kernel moves the data by DMA instead of
// copying it into the page cache.  The bytes written are identical.  The last
// unaligned piece, and everything after any failed direct write, is written
// through an ordinary (cached) descriptor at the same offset.  If the file
// cannot be opened for direct I/O, the caller keeps its stream.
// Measured on Windows (4 GB, 4 MB requests): kernel CPU 0.29 -> 0.065 s/GB.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <malloc.h>
#include <windows.h>
#elif defined(__linux__)
#include <fcntl.h>
#include <unistd.h>
#endif

#if defined(C100_CORE) && !defined(C100_DIRECT_OUTPUT)
#if defined(_WIN32) || defined(__linux__)
#define C100_DIRECT_OUTPUT 1
#else
#define C100_DIRECT_OUTPUT 0
#endif
#endif
#if !defined(C100_DIRECT_OUTPUT_DEFAULT)
#define C100_DIRECT_OUTPUT_DEFAULT 1   // build default; C100_DIRECT_OUTPUT=0/1 overrides at run time
#endif

namespace pango::c100io {

inline constexpr std::size_t kDirectAlign = 4096;

// Diagnostic: C100_DIRECT_REFUSE_AFTER=N makes the (N+1)-th direct write or
// read of a descriptor report a refusal, to exercise the cached fallback.
inline long direct_refuse_after() {
    const char* text = std::getenv("C100_DIRECT_REFUSE_AFTER");
    return text != nullptr ? std::atol(text) : -1;
}

// 4096-byte aligned byte buffer.
class AlignedBuffer {
  public:
    explicit AlignedBuffer(std::size_t bytes) : size_(bytes) {
        const std::size_t rounded = (bytes + kDirectAlign - 1) / kDirectAlign * kDirectAlign;
#if defined(_WIN32)
        data_ = static_cast<char*>(_aligned_malloc(rounded, kDirectAlign));
#else
        void* p = nullptr;
        if (posix_memalign(&p, kDirectAlign, rounded) != 0) p = nullptr;
        data_ = static_cast<char*>(p);
#endif
        if (data_ == nullptr) throw std::bad_alloc();
    }
    ~AlignedBuffer() {
#if defined(_WIN32)
        _aligned_free(data_);
#else
        std::free(data_);
#endif
    }
    AlignedBuffer(const AlignedBuffer&) = delete;
    AlignedBuffer& operator=(const AlignedBuffer&) = delete;
    char* data() { return data_; }
    std::size_t size() const { return size_; }

  private:
    char* data_ = nullptr;
    std::size_t size_ = 0;
};

class DirectWriter {
  public:
    DirectWriter() = default;
    DirectWriter(const DirectWriter&) = delete;
    DirectWriter& operator=(const DirectWriter&) = delete;
    ~DirectWriter() { close_handle(); }

    // Opens `path` (an existing, empty file) for direct writes from offset 0.
    bool open(const std::filesystem::path& path) {
        path_ = path;
#if defined(_WIN32)
        handle_ = CreateFileW(path.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_NO_BUFFERING, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) return false;
        direct_ = true;
        return true;
#elif defined(__linux__) && defined(O_DIRECT)
        fd_ = ::open(path.string().c_str(), O_WRONLY | O_DIRECT | O_CLOEXEC);
        if (fd_ < 0) return false;
        direct_ = true;
        return true;
#else
        return false;
#endif
    }
    bool direct() const { return direct_; }
    std::uint64_t offset() const { return offset_; }

    // `data` 4096-aligned, `bytes` a multiple of 4096 (while direct); written
    // in full or an exception is thrown.
    void write_aligned(const char* data, std::size_t bytes) {
        while (bytes > 0) {
            const std::size_t done = direct_ ? write_some(data, bytes) : 0;
            if (done == 0) {                            // direct write refused: continue cached
                to_cached();
                write_cached(data, bytes);
                return;
            }
            data += done;
            bytes -= done;
            offset_ += done;
            if (bytes % kDirectAlign != 0) {            // partial direct write left an unaligned rest
                to_cached();
                write_cached(data, bytes);
                return;
            }
        }
    }
    // Any bytes at the current offset (the unaligned end of the output).
    void write_tail(const char* data, std::size_t bytes) {
        if (bytes == 0) return;
        to_cached();
        write_cached(data, bytes);
    }
    void close() {
        if (!close_handle()) throw std::runtime_error("failed while writing output CSV");
    }

  private:
    // One direct write; returns the bytes written, 0 if refused.
    std::size_t write_some(const char* data, std::size_t bytes) {
        if (refuse_after_ >= 0 && refuse_after_-- == 0) return 0;
#if defined(_WIN32)
        const DWORD request = static_cast<DWORD>(bytes > (std::size_t(1) << 30) ? (std::size_t(1) << 30) : bytes);
        DWORD written = 0;
        if (!WriteFile(handle_, data, request, &written, nullptr)) return 0;
        return written;
#elif defined(__linux__)
        const ssize_t written = ::write(fd_, data, bytes);
        return written > 0 ? static_cast<std::size_t>(written) : 0;
#else
        (void)data;
        (void)bytes;
        return 0;
#endif
    }
    // Leave direct mode: the same file through the page cache, positioned at offset_.
    void to_cached() {
        if (!direct_) return;
        direct_ = false;
#if defined(_WIN32)
        CloseHandle(handle_);
        handle_ = CreateFileW(path_.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) throw std::runtime_error("failed while writing output CSV");
        LARGE_INTEGER position;
        position.QuadPart = static_cast<LONGLONG>(offset_);
        if (!SetFilePointerEx(handle_, position, nullptr, FILE_BEGIN)) throw std::runtime_error("failed while writing output CSV");
#elif defined(__linux__)
        const int flags = ::fcntl(fd_, F_GETFL);
        if (flags < 0 || ::fcntl(fd_, F_SETFL, flags & ~O_DIRECT) != 0 ||
            ::lseek(fd_, static_cast<off_t>(offset_), SEEK_SET) != static_cast<off_t>(offset_))
            throw std::runtime_error("failed while writing output CSV");
#endif
    }
    void write_cached(const char* data, std::size_t bytes) {
        while (bytes > 0) {
#if defined(_WIN32)
            const DWORD request = static_cast<DWORD>(bytes > (std::size_t(1) << 30) ? (std::size_t(1) << 30) : bytes);
            DWORD written = 0;
            if (!WriteFile(handle_, data, request, &written, nullptr) || written == 0)
                throw std::runtime_error("failed while writing output CSV");
            const std::size_t done = written;
#elif defined(__linux__)
            const ssize_t written = ::write(fd_, data, bytes);
            if (written <= 0) throw std::runtime_error("failed while writing output CSV");
            const std::size_t done = static_cast<std::size_t>(written);
#else
            (void)data;
            throw std::runtime_error("failed while writing output CSV");
            const std::size_t done = bytes;
#endif
            data += done;
            bytes -= done;
            offset_ += done;
        }
    }
    bool close_handle() {
        bool ok = true;
#if defined(_WIN32)
        if (handle_ != INVALID_HANDLE_VALUE) {
            ok = CloseHandle(handle_) != 0;
            handle_ = INVALID_HANDLE_VALUE;
        }
#elif defined(__linux__)
        if (fd_ >= 0) {
            ok = ::close(fd_) == 0;
            fd_ = -1;
        }
#endif
        return ok;
    }

    std::filesystem::path path_;
    std::uint64_t offset_ = 0;
    bool direct_ = false;
    long refuse_after_ = direct_refuse_after();
#if defined(_WIN32)
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#elif defined(__linux__)
    int fd_ = -1;
#endif
};

// Direct input (C100_INPUT_DIRECT, used through the block reader's input
// windows): whole windows read with O_DIRECT / FILE_FLAG_NO_BUFFERING at
// 4096-aligned offsets into a 4096-aligned buffer.  A refused direct read
// switches the descriptor to ordinary cached reads and repeats the request.
class DirectReader {
  public:
    DirectReader() = default;
    DirectReader(const DirectReader&) = delete;
    DirectReader& operator=(const DirectReader&) = delete;
    ~DirectReader() { close_handle(); }

    bool open(const std::filesystem::path& path) {
        path_ = path;
#if defined(_WIN32)
        handle_ = CreateFileW(path.wstring().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_NO_BUFFERING, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size;
        if (!GetFileSizeEx(handle_, &size)) return false;
        size_ = static_cast<std::uint64_t>(size.QuadPart);
        direct_ = true;
        return true;
#elif defined(__linux__) && defined(O_DIRECT)
        fd_ = ::open(path.string().c_str(), O_RDONLY | O_DIRECT | O_CLOEXEC);
        if (fd_ < 0) return false;
        const off_t end = ::lseek(fd_, 0, SEEK_END);
        if (end < 0) return false;
        size_ = static_cast<std::uint64_t>(end);
        direct_ = true;
        return true;
#else
        return false;
#endif
    }
    std::uint64_t size() const { return size_; }
    bool direct() const { return direct_; }

    // Up to `bytes` (a multiple of 4096) at `offset` (a multiple of 4096) into
    // `data` (4096-aligned); fewer only at the end of the file.
    std::size_t read_at(std::uint64_t offset, char* data, std::size_t bytes) {
        std::size_t total = 0;
        while (total < bytes) {
            const std::size_t got = read_some(offset + total, data + total, bytes - total);
            if (got == kRefused) {
                if (!direct_) throw std::runtime_error("failed while reading input CSV");
                to_cached();
                continue;
            }
            if (got == 0) break;                         // end of file
            total += got;
            if (direct_ && (total % kDirectAlign) != 0) to_cached();   // short direct read inside the file
        }
        return total;
    }

  private:
    static constexpr std::size_t kRefused = ~std::size_t(0);
    std::size_t read_some(std::uint64_t offset, char* data, std::size_t bytes) {
        if (direct_ && refuse_after_ >= 0 && refuse_after_-- == 0) return kRefused;
#if defined(_WIN32)
        LARGE_INTEGER position;
        position.QuadPart = static_cast<LONGLONG>(offset);
        if (!SetFilePointerEx(handle_, position, nullptr, FILE_BEGIN)) return kRefused;
        const DWORD request = static_cast<DWORD>(bytes > (std::size_t(1) << 30) ? (std::size_t(1) << 30) : bytes);
        DWORD got = 0;
        if (!ReadFile(handle_, data, request, &got, nullptr)) return kRefused;
        return got;
#elif defined(__linux__)
        const ssize_t got = ::pread(fd_, data, bytes, static_cast<off_t>(offset));
        if (got < 0) return kRefused;
        return static_cast<std::size_t>(got);
#else
        (void)offset;
        (void)data;
        (void)bytes;
        return kRefused;
#endif
    }
    void to_cached() {
        direct_ = false;
#if defined(_WIN32)
        CloseHandle(handle_);
        handle_ = CreateFileW(path_.wstring().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) throw std::runtime_error("failed while reading input CSV");
#elif defined(__linux__)
        const int flags = ::fcntl(fd_, F_GETFL);
        if (flags < 0 || ::fcntl(fd_, F_SETFL, flags & ~O_DIRECT) != 0) throw std::runtime_error("failed while reading input CSV");
#endif
    }
    void close_handle() {
#if defined(_WIN32)
        if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
#elif defined(__linux__)
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
#endif
    }

    std::filesystem::path path_;
    std::uint64_t size_ = 0;
    bool direct_ = false;
    long refuse_after_ = direct_refuse_after();
#if defined(_WIN32)
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#elif defined(__linux__)
    int fd_ = -1;
#endif
};

}  // namespace pango::c100io
