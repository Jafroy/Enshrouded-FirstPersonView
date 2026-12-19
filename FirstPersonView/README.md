# FirstPersonView 1.10.34-1

First-person camera mod for Enshrouded on Windows x64, with a standalone HTML configuration tool and a Windows WebView2 application.

**For Nexus Mods reviewers** — [Build instructions, dependencies and verification results](README-REVIEW.md).

| Release file | Source |
| --- | --- |
| first_person_view.dll | [C++ plugin](src/) and [CMake project](CMakeLists.txt) |
| FPVConfigTool.html | [Editable HTML, CSS and JavaScript](tools/ui/), [generator](tools/generate.mjs) and [standalone HTML](ConfigTool/FPVConfigTool.html) |
| FPVConfigTool.exe | [Windows application and resources](tools/windows/), [entry point](tools/windows/main.cpp) and [build script](tools/windows/build.ps1) |

The Kiln and Shroudtopia packages share the same DLL. The Windows configuration tool embeds the standalone HTML.

[Release hashes](REVIEW/release-sha256.txt) · [Version manifest](config/mod.json) · [Tests](tests/) · [License](LICENSE) · [Shroudtopia API license](src/Shroudtopia-LICENSE.txt)
