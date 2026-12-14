#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace pango::p49 {
struct DecimalEntry { char text[4]{}; std::uint8_t length{}; };
constexpr std::array<DecimalEntry,10000> make_decimal_table() {
    std::array<DecimalEntry,10000> result{};
    for (unsigned value=0;value<result.size();++value) {
        unsigned n=value, digits=1;
        while (n>=10) { n/=10; ++digits; }
        result[value].length=static_cast<std::uint8_t>(digits);
        n=value;
        for(unsigned pos=digits;pos>0;--pos) {
            result[value].text[pos-1]=static_cast<char>('0'+n%10); n/=10;
        }
    }
    return result;
}
inline constexpr auto decimal_table=make_decimal_table();
inline void append_decimal(std::string& output,std::uint32_t value) {
    if(value<decimal_table.size()) {
        const auto& entry=decimal_table[value];
        output.append(entry.text,entry.length);
    } else {
        char buffer[16];
        const auto result=std::to_chars(buffer,buffer+sizeof(buffer),value);
        if(result.ec!=std::errc())throw std::runtime_error("failed to format delay");
        output.append(buffer,result.ptr);
    }
}
}
