#pragma once
#ifndef C100_BUFFERED_WRITEBACK
#define C100_BUFFERED_WRITEBACK 0
#endif
#if C100_BUFFERED_WRITEBACK != 0 && C100_BUFFERED_WRITEBACK != 1
#error "C100_BUFFERED_WRITEBACK must be 0 or 1"
#endif

#if C100_BUFFERED_WRITEBACK
#if !defined(__linux__)
#error "bounded buffered writeback uses the selected Linux libstdc++ runtime"
#endif
#include <ext/stdio_filebuf.h>
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <streambuf>
#include <unistd.h>

#ifndef R212_SYNC_BELOW_GIB
#define R212_SYNC_BELOW_GIB 8
#endif

namespace pango::buffered_writeback {
// The native filebuf owns the ONE ordinary buffered descriptor. This adapter
// has no put area, so both bulk writes and single characters are accounted.
// It adds no row buffer and does not reopen, duplicate or discard file pages.
class Buffer final : public std::streambuf {
    __gnu_cxx::stdio_filebuf<char> file_;
    std::uint64_t pending_=0,total_=0,checkpoints_=0,max_pending_=0;
    int sync_error_=0;
    bool presized_=false,periodic_sync_=true;
    // The periodic sync exists so that dirty output cannot fill a memory limit that counts page cache: under a 2 GB cgroup
    // that ended in an out-of-memory failure. So it stays only where such a limit can be read. Elsewhere the kernel's flusher
    // writes the file and slows a writer that gets too far ahead. On the evaluation machine the sync made a 100M run wait
    // 30 to 50 s on the disk and cost CPU as well: 10.39 s at best against 9.62 s.
    static constexpr std::uint64_t kEnough=std::uint64_t(R212_SYNC_BELOW_GIB)<<30U;
    static bool limit_allows(const std::string& file) {
        std::ifstream in(file);
        std::string text;
        if(!(in>>text)||text=="max")return true;
        std::uint64_t value=0;
        for(const char c:text) {
            if(c<'0'||c>'9')return true;
            if(value>(std::uint64_t(1)<<60U))return true;
            value=value*10U+unsigned(c-'0');
        }
        return value>=kEnough;
    }
    static bool small_memory_limit() {
        std::ifstream groups("/proc/self/cgroup");
        std::string line;
        while(std::getline(groups,line)) {
            const auto first=line.find(':'),second=line.find(':',first+1U);
            if(first==std::string::npos||second==std::string::npos)continue;
            const auto controllers=line.substr(first+1U,second-first-1U);
            std::string base,file;
            if(controllers.empty()) {base="/sys/fs/cgroup";file="/memory.max";}
            else if(controllers.find("memory")!=std::string::npos) {base="/sys/fs/cgroup/memory";file="/memory.limit_in_bytes";}
            else continue;
            // Every level up to the root limits this process.
            for(std::string path=line.substr(second+1U);;) {
                while(!path.empty()&&path.back()=='/')path.pop_back();
                if(!limit_allows(base+path+file))return true;
                if(path.empty())break;
                path.erase(path.rfind('/'));
            }
        }
        return false;
    }
    void checkpoint() {
        if(file_.pubsync()!=0)
            throw std::runtime_error("failed to flush owned buffered CSV before fdatasync");
        for(;;) {
            if(::fdatasync(file_.fd())==0)break;
            const int error=errno;
            if(error==EINTR)continue;
            sync_error_=error;
            throw std::runtime_error(std::string("fdatasync owned buffered CSV: ")+std::strerror(error));
        }
        pending_=0;++checkpoints_;
    }
  protected:
    std::streamsize xsputn(const char* data,std::streamsize size)override {
        std::streamsize accepted=0;
        while(size>0) {
            const auto chunk=periodic_sync_?std::streamsize(std::min<std::uint64_t>(std::uint64_t(size),kWindow-pending_)):size;
            const auto wrote=file_.sputn(data,chunk);
            if(wrote<=0)break;
            pending_+=std::uint64_t(wrote);total_+=std::uint64_t(wrote);
            max_pending_=std::max(max_pending_,pending_);
            accepted+=wrote;data+=wrote;size-=wrote;
            if(pending_==kWindow&&periodic_sync_)checkpoint();
            if(wrote!=chunk)break;
        }
        return accepted;
    }
    int_type overflow(int_type ch=traits_type::eof())override {
        if(traits_type::eq_int_type(ch,traits_type::eof()))
            return sync()==0?traits_type::not_eof(ch):traits_type::eof();
        const char value=traits_type::to_char_type(ch);
        return xsputn(&value,1)==1?ch:traits_type::eof();
    }
    int sync()override {return file_.pubsync();}
    void imbue(const std::locale& value)override {file_.pubimbue(value);}
  public:
    static constexpr std::uint64_t kWindow=64ULL*1024ULL*1024ULL;
    bool open(const std::filesystem::path& path) {
        periodic_sync_=small_memory_limit();
        return file_.open(path,std::ios::out|std::ios::binary|std::ios::trunc)!=nullptr;
    }
    bool periodic_sync()const {return periodic_sync_;}
    bool is_open()const {return file_.is_open();}
    // Past the end of a file, each page written also grows the file, and on ext4 that dirties the inode through a journal
    // transaction. A file that is already long enough skips this. The holes take no space, and close cuts the file back.
    void presize(std::uint64_t bytes) {presized_=::ftruncate(file_.fd(),off_t(bytes))==0;}
    bool close() {
        bool good=true;
        if(presized_&&file_.is_open())good=file_.pubsync()==0&&::ftruncate(file_.fd(),off_t(total_))==0;
        return file_.close()!=nullptr&&good;
    }
    std::uint64_t total_bytes()const {return total_;}
    std::uint64_t pending_bytes()const {return pending_;}
    std::uint64_t checkpoints()const {return checkpoints_;}
    std::uint64_t max_pending_bytes()const {return max_pending_;}
    int sync_error()const {return sync_error_;}
};
} // namespace pango::buffered_writeback
#endif
