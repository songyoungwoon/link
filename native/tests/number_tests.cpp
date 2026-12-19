// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/number.hpp"
#include <array>
#include <charconv>
#include <clocale>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
int main(){try{
  const auto test=[](const std::string& text){double expected=42,actual=42;auto reference=std::from_chars(text.data(),text.data()+text.size(),expected,std::chars_format::general);auto parsed=linkworld::decimalNumber(text.data(),text.data()+text.size(),actual);if(parsed.ec!=reference.ec||parsed.ptr-text.data()!=reference.ptr-text.data()||std::memcmp(&actual,&expected,sizeof(double)))throw std::runtime_error("Decimal mismatch: "+text);};
  const std::vector<std::string> cases={"","-","+1"," 1",".","-.","0","-0",".5","-.5","1.","1e","1e+","1e-","1.25e-8","1.25x","0x1p2","1e309","1e-4000","0e-99999","-0e-99999","1.7976931348623157e308","2.2250738585072014e-308","4.9406564584124654e-324","-4.9406564584124654e-324","2.4703282292062327e-324","12345678901234567890123456789.125"};
  const std::string originalLocale=std::setlocale(LC_NUMERIC,nullptr);for(const auto& value:cases)test(value);
  std::uint64_t state=0x4c494e4b71756573ULL;unsigned finite=0;for(unsigned i=0;i<2000;++i){state^=state<<13;state^=state>>7;state^=state<<17;double value;std::memcpy(&value,&state,sizeof value);if(!std::isfinite(value))continue;std::array<char,128> buffer{};auto end=std::to_chars(buffer.data(),buffer.data()+buffer.size(),value,std::chars_format::general,std::numeric_limits<double>::max_digits10);if(end.ec!=std::errc{})throw std::runtime_error("Test decimal formatting failed");test(std::string(buffer.data(),end.ptr));++finite;}
  if(originalLocale!=std::setlocale(LC_NUMERIC,nullptr))throw std::runtime_error("Decimal conversion changed process locale");
  std::cout<<"PASS bounded decimal syntax, prefix/errors, overflow/underflow, subnormal rounding, signed zero, locale isolation and "<<finite<<" finite bit-pattern conversions\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
