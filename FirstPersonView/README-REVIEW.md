# FirstPersonView 1.10.34-1 | Nexus Mods source review

This archive contains the full project source from FirstPersonView-1.10.34-1-source.zip. The review additions are this file and the REVIEW directory. The submitted version is 1.10.34-1, based on the development revision r21. Use config/mod.json as the version reference. No precompiled DLL or EXE is included here.

## File map

| Submitted file | Sources and resources | Build output |
| --- | --- | --- |
| first_person_view.dll | CMakeLists.txt, src/, config/, game_builds/, tools/generate.mjs, tools/windows/version.cmake and version.rc.in | build/Release/first_person_view.dll |
| FPVConfigTool.html | tools/ui/index.html, style.css, schema.js, locale.js, migrate.js, app.js, config/ and tools/generate.mjs | ConfigTool/FPVConfigTool.html |
| FPVConfigTool.exe | tools/windows/ including main.cpp, session.hpp, resources.rc.in, icon, version resources, CMake project and build script, plus the generated HTML | build/config-win/Release/FPVConfigTool.exe |

- Both the Kiln and Shroudtopia downloads use the same DLL. Kiln's first_person_view/mod.json is config/mod.json. The mod is loaded through the Shroudtopia API. The header and its license are in src/.
- The entry point is CreateModInstance in src/plugin.cpp. The plugin checks the host and game build. The in-process call redirection and restoration for camera, character rendering and HUD behavior are in src/compat.cpp. See src/session.cpp and the associated headers for the handlers and src/settings.cpp for configuration. The build identifier and compatibility data are provided in game_builds/6b2124ef.json.
- The standalone HTML contains the UI, styles and scripts. The Windows application hosts that same HTML in WebView2 as resource 101. The synthetic address https://fpv.invalid/index.html is served from the embedded resource by main.cpp. The Windows host handles local file selection, profile discovery, configuration changes and backups. See session.hpp for the file operations. The icon generator is tools/windows/make-icon.ps1.
- The review covers this project's code. External products such as Enshrouded, Kiln, the Shroudtopia loader and Microsoft's SDK/runtime are separate dependencies.

## Clean build on Windows x64

Extract to a short writable path with no prior build directory. Preserve file bytes and line endings. Install Node.js, PowerShell 7 and Visual Studio Build Tools with MSVC x64 C++ tools, Windows SDK, CMake integration and vswhere. The verification build used Node.js 24.16.0, Visual Studio 18 2026, MSVC 19.51.36260.0, Windows SDK 10.0.26100.0 and CMake 4.3.1-msvc1. Run each command from this archive's root in PowerShell, proceeding only if the previous step succeeds.

    node tools/generate.mjs
    node tests/config.mjs
    ./tools/windows/build.ps1
    ./BUILD.ps1 -Configuration Release -SkipPackage

The first two commands can also be used alone for the HTML. The Windows build runs the native configuration tests. The last command builds the DLL and runs the native plugin tests. These steps require no running game, game executable, live profile or game installation. The separate optional game analysis and browser tests are outside this build.

The Windows build fetches the Microsoft.Web.WebView2 1.0.3537.50 NuGet package if missing and checks its SHA-256 against the value in tools/windows/build.ps1. For an offline build, place that original package at build/config-win/webview2.zip before running the script. It links WebView2LoaderStatic.lib and embeds the SDK license and notice. Running the desktop UI requires the Microsoft Edge WebView2 Runtime.

## Comparison with the submitted files

REVIEW/release-sha256.txt lists the unmodified original files and ZIPs, including the original source ZIP. It does not describe the outer review ZIP. To repeat the optional read-only comparison, place the three original files side by side in a separate directory. Extract the DLL from either loader package and the HTML and EXE from ConfigTool in the combined release or Shroudtopia ZIP. After building, run the following command with that directory.

    node REVIEW/compare.mjs "C:\FPV-originals"

The script checks the original SHA-256 values and compares every byte against the build outputs. For the two PE files it reports differences inside the COFF and first debug directory TimeDateStamp fields and fails on any other difference. It checks the locations against the PE headers and verifies the embedded HTML in both EXEs. It never writes to the files.

| File | Bytes | Clean rebuild result with the toolchain above |
| --- | ---: | --- |
| FPVConfigTool.html | 87,647 | Identical |
| first_person_view.dll | 155,136 | Four differing bytes, confined to timestamps at file offsets 0x118 and 0x1DAD4 |
| FPVConfigTool.exe | 493,056 | Four differing bytes, confined to timestamps at file offsets 0x128 and 0x4ACE4 |

Different toolchain versions, build options or changed line endings can yield additional differences. The original source includes the project's tests, documentation and licenses. See LICENSE and src/Shroudtopia-LICENSE.txt.
