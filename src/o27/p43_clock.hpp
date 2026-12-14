#pragma once
#include <ctime>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace pango::p43 {
inline std::clock_t cpu_clock(){
#ifdef _WIN32
    FILETIME created,exited,kernel,user;
    if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return std::clock_t(-1);
    ULARGE_INTEGER k,u;k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;
    return std::clock_t((k.QuadPart+u.QuadPart)*CLOCKS_PER_SEC/10000000ULL);
#else
    return std::clock();
#endif
}
}
