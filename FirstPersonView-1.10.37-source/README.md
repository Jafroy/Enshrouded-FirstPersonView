# FirstPersonView 1.10.37

Windows x64 client-side first-person-view mod for Enshrouded build 1326332 / Steam build 27410447. Includes local body rendering and camera behavior, independently adjustable in-game F8 settings, named settings profiles, translations, and guarded local compatibility with the supported Shroudtopia/Kiln runtime. See [installation and settings](docs/INSTALL_PANEL_RU_EN.md).

## Compatibility

The qualified Kiln 0.2.0-dev.33.47 paths include Radiance 1.3.2 and Flame Altar Placement Preview (AltarSurvey 1.2.3), along with the previously supported versions listed in the [changelog](CHANGELOG.md). Follow the camera handoff guidance in the [installation notes](docs/INSTALL_PANEL_RU_EN.md) when using the altar preview. The release still refuses unknown code modifications rather than silently accepting them.

## Build and tests

Requires Windows, x64 MSVC, Windows SDK, CMake and Node.js 24.

```powershell
.\BUILD.bat -Configuration Release
.\BUILD.bat -Configuration Release -GameExe "path\to\enshrouded.exe"
```

The optional executable check reads the exact supported game build as data; the build does not launch the game, remove mods, or alter a live profile. The default build runs legacy migration fixtures and six native CTest checks, then creates distinct Manual and Kiln runtime archives plus a source snapshot and SHA-256 receipt. Use `-SkipPackage` to build/test without packaging. `node tools/generate.mjs` regenerates camera schema and exact build evidence headers from checked-in data.

`tests/legacy/` contains historical config/parser/UI fixtures used solely for backwards-compatibility regression tests. The historical packaging markup is assembled in memory for tests; an obsolete external Config Tool application is not built or shipped. The only supported user editor is the native F8 panel.

The game executable, installed loader, other mods, user settings or traces, local development handoffs and compiled developer tests are not included. No third-party loader is installed automatically.

## Licensing

The project owner's additions/modifications, insofar as the licensor holds the rights, are offered under **PolyForm Noncommercial License 1.0.0** (SPDX `PolyForm-Noncommercial-1.0.0`). Read the unmodified [license](LICENSE) and [required notice](NOTICE). Existing MIT-licensed upstream portions remain MIT; see [third-party notices](THIRD_PARTY_NOTICES.md). This is source-available/noncommercial software, not an unrestricted open-source license. No rights in third-party contributions are implied.

## Credits

Jafroy and GPT 6.3 Astra; s0T7x / Miguel Oppermann (Shroudtopia and original first-person example); Aerox912 (Steam compatibility); RockyRaccoon995 (community compatibility assistance).

Enshrouded and game assets are not included.
