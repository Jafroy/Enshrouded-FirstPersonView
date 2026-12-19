#pragma once
#include "build.hpp"
#include <windows.h>
#include <filesystem>
#include <string>
#include <array>
namespace client {
using Byte=unsigned char;
using Target=void(*)();
constexpr size_t count=15;
using Handlers=std::array<Target,count>;
std::string digest(const std::filesystem::path&);
bool verify(const Byte* base,size_t available,uintptr_t address,const char*& reason,bool kilnEquipment=false);
struct Links {
 Byte *image=nullptr,*page=nullptr;
 std::array<bool,count> changed{};
 bool install(Byte* base,const Handlers&,const char*& reason,bool turn=true);
 bool restore();
 bool intact(bool turn)const;
 private:
 bool exchange(size_t index,bool attach);
};
}

