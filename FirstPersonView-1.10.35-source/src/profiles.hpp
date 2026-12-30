#pragma once
#include "settings.hpp"
#include <string_view>
#include <vector>

// Named presets belong to the exact active configuration filename. This
// document points at its separate <config>.fpv-presets.json sidecar, never
// at the loader/game configuration itself for writing.
struct NamedProfile {std::string name; Settings values;};
struct ProfilesDocument {
 std::vector<NamedProfile> entries;
 std::filesystem::path configFile;
 bool kiln=false,exists=false,loaded=false;
 std::string source;
};
bool loadProfiles(const std::filesystem::path& activeConfig,bool kiln,ProfilesDocument&,std::string& error) noexcept;
bool saveProfile(ProfilesDocument&,std::string_view name,const Settings& draft,bool overwrite,std::string& error) noexcept;
bool applyProfile(const ProfilesDocument&,std::string_view name,Settings& draft,std::string& error) noexcept;
bool deleteProfile(ProfilesDocument&,std::string_view name,std::string& error) noexcept;
// Explicit, read-only import of a legacy Config Tool schema-2 export or its
// localStorage fpv2 list of [name,settings] pairs, as well as a native sidecar.
// A single export uses singleName; lists retain their names. All-or-nothing.
bool importProfiles(ProfilesDocument&,const std::filesystem::path& input,std::string_view singleName,bool overwrite,std::string& error) noexcept;
