#pragma once
#include <string>
#include <filesystem>
#include <type_traits>
struct Settings {
#define FIELD(id,key,alias,initial,low,high) std::conditional_t<std::is_arithmetic_v<decltype(initial)>,std::conditional_t<std::is_same_v<decltype(initial),bool>,bool,double>,std::string> id=initial;
#include "fields.inc"
#undef FIELD
 int vk=45;
};
Settings readSettings(const std::filesystem::path& file,bool kiln=false);
bool equipmentChain(const std::filesystem::path& file);
