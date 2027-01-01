#pragma once
#include <array>
#include <cstdint>
#include <cwchar>
#include <string_view>

namespace fpv::kiln {
// Each row is one verified Kiln distribution. Hashes from different releases must not mix.
struct Runtime {
 std::wstring_view version;
 std::array<std::string_view,4> hashes; // core, Shroudtopia host, types service, Greeneye host
};
inline constexpr Runtime builds[]={
 {L"0.2.0-dev.33.44",{
  "fdfe3a9f2174ced15ce1dd12ea033e2897920bd958fee6733025a5af3e4c0bd1",
  "f239e8df8e654dcb21828552066dc2a443f0927e325a561eb2fddb7e6db25a42",
  "8a86e1716cdd30879631a08e530e4ef700626de9435b5710d975e7ac03dc298c",
  "058ab20d1f496541e4b13835d77448e83755cd011a1034b7032512729896d541"}},
 {L"0.2.0-dev.33.47",{
  "9730f8049566bc7dc5f1770b21be982a60dff64bfd0c10539c8813066f29996b",
  "ce936ec3574fd7a35ddefdfc9a73ab3aa9ee1b789c60bc3eedd151f8a86c8356",
  "5fb9fa9e11803e9339a842d0482e093993a67330c0e8ac745b35c9fe1338eda5",
  "4bcca8e9613717cafc425591297bf699ad4f9b2d517a991ee89de2b943877e94"}}
};
// Exact camera identities published by the loader, independently matched to the installed package.
struct MapPackage {
 std::wstring_view report; const wchar_t* dll; std::uintptr_t offset; std::string_view sha256;
};
inline constexpr MapPackage worstMap{
 L"call redirected to unlock-map-markers.dll+0x77aa0 [greeneye/unlock-map-markers/unlock-map-markers.dll]",
 L"unlock-map-markers.dll",0x77aa0,"543a7dac3c616a7ca65191b57100a60829ea065670067f2201f9671fa751f220"};
inline constexpr MapPackage hdMap{
 L"call redirected to hd-map.dll+0x595c0 [greeneye/hd-map/hd-map.dll]",
 L"hd-map.dll",0x595c0,"8f751c6c39a2afb6bc21056ec03724d28d59fb466c28f23b5704d3b6f1062d6c"};
inline bool matchesMapImage(const MapPackage& expected,const wchar_t* dll,std::uintptr_t offset,std::string_view hash){
 return dll&&_wcsicmp(dll,expected.dll)==0&&offset==expected.offset&&hash==expected.sha256;
}
constexpr const Runtime* runtimeFor(std::wstring_view version) noexcept{
 for(const auto& row:builds)if(version==row.version)return &row;
 return nullptr;
}
}
