#pragma once
#include "settings.hpp"
#include <array>
#include <string>
#include <variant>
#include <string_view>
namespace client::panel {
using Words=std::array<const wchar_t*,6>;
enum class Page { General, Position, Altitude, Crouching, Motion, Water, Diagnostics, About };
using Member=std::variant<bool Settings::*, double Settings::*, std::string Settings::*>;
struct FieldDef {
 const wchar_t* id;
 Page page;
 Member member;
 double minimum, maximum, step;
 bool readOnly;
 Words name, details;
};
inline constexpr std::array<std::string_view,6> languages{"ru","en","fr","de","ja","zh"};
inline constexpr Words languageNames{L"Русский",L"English",L"Français",L"Deutsch",L"日本語",L"简体中文"};
inline constexpr FieldDef fields[]={
#include "panel_fields_general.inc"
#include "panel_fields_position.inc"
#include "panel_fields_motion.inc"
#include "panel_fields_water.inc"
};
}

