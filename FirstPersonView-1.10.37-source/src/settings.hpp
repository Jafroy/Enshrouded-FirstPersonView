#pragma once
#include <string>
#include <filesystem>
#include <type_traits>
struct Settings {
#define FIELD(id,key,alias,initial,low,high) std::conditional_t<std::is_arithmetic_v<decltype(initial)>,std::conditional_t<std::is_same_v<decltype(initial),bool>,bool,double>,std::string> id=initial;
#include "fields.inc"
#undef FIELD
 int vk=45;
 // Panel metadata is intentionally independent of the legacy generated camera schema.
 std::string menuKey="F8";
 int menuVk=119;
 std::string language="en";
};
Settings readSettings(const std::filesystem::path& file,bool kiln=false);
bool equipmentChain(const std::filesystem::path& file);

// A document is the exact bytes seen when the panel opened. Saves reject
// subsequent external edits, and update this snapshot only after verification.
struct PanelDocument {
 Settings values;
 std::filesystem::path file;
 std::string source;
 bool exists=false, kiln=false, loaded=false;
};
bool loadPanelSettings(const std::filesystem::path&,bool kiln,PanelDocument&,std::string& error) noexcept;
bool savePanelSettings(const std::filesystem::path&,bool kiln,PanelDocument&,const Settings& draft,std::string& error) noexcept;
bool validatePanelSettings(const Settings&,bool kiln,std::string& error) noexcept;

