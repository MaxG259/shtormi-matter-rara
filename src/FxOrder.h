#pragma once
#include <array>
#include <optional>
#include <algorithm>
namespace rara {
enum class FxModule:unsigned {tremolo,chorus,delay,reverb,corrosion,decay,radiance,pressure,expansion,ceiling};
inline constexpr unsigned orderCount=362880;
using FxOrder=std::array<FxModule,9>;
inline constexpr std::array<unsigned,9> factorial{40320,5040,720,120,24,6,2,1,1};
inline constexpr FxOrder decodeOrder(unsigned rank)noexcept{
  rank=std::min(rank,orderCount-1);FxOrder result{},available{};
  for(unsigned i=0;i<9;++i)available[i]=FxModule(i);
  for(unsigned i=0;i<9;++i){const unsigned n=rank/factorial[i];rank%=factorial[i];result[i]=available[n];for(unsigned j=n;j+1<9-i;++j)available[j]=available[j+1];}
  return result;
}
inline constexpr std::optional<unsigned> encodeOrder(const FxOrder& order)noexcept{
  FxOrder available{};for(unsigned i=0;i<9;++i)available[i]=FxModule(i);
  unsigned rank=0;
  for(unsigned i=0;i<9;++i){unsigned n=0;while(n<9-i&&available[n]!=order[i])++n;if(n>=9-i)return {};rank+=n*factorial[i];for(unsigned j=n;j+1<9-i;++j)available[j]=available[j+1];}
  return rank;
}
inline constexpr std::array<const char*,10> fxNames{"TREMOLO","CHORUS","DELAY","REVERB","CORROSION","DECAY","RADIANCE","PRESSURE","EXPANSION","CEILING"};
} // namespace rara
