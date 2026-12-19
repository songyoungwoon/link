// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <charconv>
#include <cmath>
#include <string>
#if defined(__ANDROID__) || defined(LINK_TEST_C_LOCALE_DECIMAL)
#include <cerrno>
#include <cstdlib>
#include <locale.h>
#endif
namespace linkworld {
// NDK r27 libc++ has integral from_chars but no floating-point overload.
// A private C numeric locale avoids changing the process or Android UI locale.
inline std::from_chars_result decimalNumber(const char* first,const char* last,double& output){
#if defined(__ANDROID__) || defined(LINK_TEST_C_LOCALE_DECIMAL)
  const auto digit=[](char c){return c>='0'&&c<='9';};
  auto at=first;
  if(at!=last&&*at=='-')++at;
  auto whole=at;while(at!=last&&digit(*at))++at;
  bool digits=at!=whole;
  if(at!=last&&*at=='.'){++at;const auto fraction=at;while(at!=last&&digit(*at))++at;digits=digits||at!=fraction;}
  if(!digits)return {first,std::errc::invalid_argument};
  if(at!=last&&(*at=='e'||*at=='E')){const auto exponent=at++;if(at!=last&&(*at=='+'||*at=='-'))++at;const auto start=at;while(at!=last&&digit(*at))++at;if(at==start)at=exponent;}
  static locale_t numericLocale=newlocale(LC_NUMERIC_MASK,"C",nullptr);
  if(!numericLocale)return {first,std::errc::invalid_argument};
  const std::string token(first,at);char* end=nullptr;
  const int savedErrno=errno;errno=0;const double value=strtod_l(token.c_str(),&end,numericLocale);const int error=errno;errno=savedErrno;
  if(end!=token.c_str()+token.size())return {first,std::errc::invalid_argument};
  if(!std::isfinite(value)||(error==ERANGE&&value==0))return {at,std::errc::result_out_of_range};
  output=value;return {at,{}};
#else
  return std::from_chars(first,last,output,std::chars_format::general);
#endif
}
} // namespace linkworld
