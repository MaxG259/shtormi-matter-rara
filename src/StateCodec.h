#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
namespace rara {
inline constexpr std::size_t stateSize=20;
using State=std::array<std::uint8_t,stateSize>;
inline std::uint32_t checksum(std::span<const std::uint8_t> in) noexcept {std::uint32_t v=2166136261u;for(auto b:in){v^=b;v*=16777619u;}return v;}
inline State encode(double gain) noexcept {
  State b{}; b[0]='R';b[1]='A';b[2]='R';b[3]='A';b[4]=1;
  auto bits=std::bit_cast<std::uint64_t>(gain);for(int i=0;i<8;++i)b[8+i]=static_cast<std::uint8_t>(bits>>(8*i));
  auto c=checksum(std::span<const std::uint8_t>(b).first(16));for(int i=0;i<4;++i)b[16+i]=static_cast<std::uint8_t>(c>>(8*i));return b;
}
inline std::optional<double> decode(std::span<const std::uint8_t> b) noexcept {
  if(b.size()!=stateSize || b[0]!='R'||b[1]!='A'||b[2]!='R'||b[3]!='A'||b[4]!=1||b[5]||b[6]||b[7])return {};
  std::uint32_t c=0;for(int i=0;i<4;++i)c|=static_cast<std::uint32_t>(b[16+i])<<(8*i);if(c!=checksum(b.first(16)))return {};
  std::uint64_t bits=0;for(int i=0;i<8;++i)bits|=static_cast<std::uint64_t>(b[8+i])<<(8*i);auto g=std::bit_cast<double>(bits);if(!std::isfinite(g)||g<0.||g>100.)return {};return g;
}
// The single-component VST3 state appends a four-byte little-endian bypass
// value. Validate the entire envelope before publishing any parameter value.
inline constexpr std::size_t hostStateSize=stateSize+4;
using HostState=std::array<std::uint8_t,hostStateSize>;
struct HostValues { double gain; bool bypass; };
inline HostState encodeHost(double gain,bool bypass) noexcept {
  HostState result{};const auto state=encode(gain);for(std::size_t i=0;i<state.size();++i)result[i]=state[i];result[stateSize]=bypass?1:0;return result;
}
inline std::optional<HostValues> decodeHost(std::span<const std::uint8_t> in) noexcept {
  if(in.size()!=hostStateSize||in[stateSize]>1||in[stateSize+1]||in[stateSize+2]||in[stateSize+3])return {};
  const auto gain=decode(in.first(stateSize));if(!gain)return {};return HostValues{*gain,in[stateSize]!=0};
}
// Reader/writer return the number of bytes transferred, or a negative error.
// A hostile/abbreviated stream can never make us allocate or read unboundedly.
template<class Reader> std::optional<HostValues> readHost(Reader read) {
  HostState bytes{};std::size_t pos=0;
  while(pos<bytes.size()) {const auto remaining=bytes.size()-pos;const int n=read(bytes.data()+pos,static_cast<int>(remaining));if(n<=0||static_cast<std::size_t>(n)>remaining)return {};pos+=static_cast<std::size_t>(n);}
  std::uint8_t extra=0;if(read(&extra,1)!=0)return {};return decodeHost(bytes);
}
template<class Writer> bool writeHost(HostState bytes,Writer write) {
  std::size_t pos=0;while(pos<bytes.size()){const auto remaining=bytes.size()-pos;const int n=write(bytes.data()+pos,static_cast<int>(remaining));if(n<=0||static_cast<std::size_t>(n)>remaining)return false;pos+=static_cast<std::size_t>(n);}return true;
}
} // namespace rara
