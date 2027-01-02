# FirstPersonView 1.10.37

## Compatibility

- Restored FPV activation and normal first-person camera behavior with Radiance - Player Light Source 1.3.2 on the qualified Kiln 0.2.0-dev.33.47 runtime. The three verified Radiance callbacks remain intact, allowing player lighting to keep functioning.
- Added compatibility with Flame Altar Placement Preview (AltarSurvey 1.2.3) on the same supported Kiln runtime. Verified camera updates receive the real game camera state; FPV and the preview can share the installation without replacing AltarSurvey.
- Retained previously supported map, Holster and Gear Up compatibility, core camera behavior, named presets, F8 settings panel, controls and separate Manual/Kiln installations. Unknown loaded binaries and unverified code changes still trigger the existing safe refusal.
- Radiance was tested in a large mod profile; Flame Altar Placement Preview was tested in a separate pair with FPV. Combined guard and regression tests also pass, but arbitrary third-party interactions are not guaranteed.

## Compatibility notes

- **Flame Altar Placement Preview:** toggle FPV off (Delete by default) before pinning the preview with its own control (F6 by default); unpin/exit the preview before toggling FPV back on. There is no automatic pin-state detection. While verified AltarSurvey is loaded, the native camera Pivot Distance is retained rather than overriding it with the FPV Pivot Distance setting. This does not change saved settings.
- **Radiance:** F8 is also Radiance's default light switch. Remap one of the shortcuts if necessary. FPV's camera toggle remains Delete by default.
- Conflicts between other mods can affect Flame Altar Placement Preview independently of FPV. This update does not fix those unrelated third-party conflicts or unrelated game crashes. The new specific compatibility routes are qualified for the stated Kiln version and exact package builds, not every standalone loader or future update.

# FirstPersonView 1.10.36

## Compatibility

- Restored FPV activation on Enshrouded's existing supported client build with Kiln 0.2.0-dev.33.47 (including the official Greeneye host). Exact versions, module identities and live hook ownership remain checked; unknown alterations still cause a safe refusal.
- Restored compatibility with The Worst Map Mod 1.5.4 and standalone HD Map and Minimap 1.4.2, and with Holster 1.1.16 (holster_quiver 1.1.9). Known third-party camera calls and system links are preserved rather than overwritten.
- In-game testing of the release candidate on Kiln .47 covered the individual map/Holster combinations and the combined configuration with both maps, Enemy Weakness HUD, Native Tweaks and either Holster or Gear Up 1.1.0-beta. Deluxe Map and Embervale Minimap were also checked together with FPV.
- Existing camera, body movement, settings panel, saved presets, keys and standalone Manual installation behavior are unchanged. The prior qualified Kiln .44 identity is retained.

## Known limitations

- The Worst Map Mod and HD Map and Minimap together can show a minimap issue independently of FPV; it was also reproduced with FPV disabled. This update does not fix that separate map issue.
- Holster's stowed weapons can still clip into the first-person view. They are separate visuals controlled by Holster; this release fixes activation, not that visibility issue. Gear Up was observed hiding its holsters in first person and restoring them on return to third person.
- This is not a fix for unrelated game/driver allocation failures or all possible future loader/mod versions.

# FirstPersonView 1.10.35

- Guarded compatibility with the supported Kiln/Shroudtopia runtime and known camera chain; retain the exact-build activation checks.
- Integrated F8 settings panel (independent remapping), six languages, named presets, explicit Save + restart, stable custom controls and scrolling.
- Confirmed steep-ascent camera relief with conservative entry and continuation; independent adjustment of the base ascent amplitude (default 41 cm) and extra running relief (default 12 cm). Existing camera settings and old presets remain compatible.
- Separate Manual and Kiln packages. No external Config Tool, debug capture recorder, or user trace files.
- Project changes offered under PolyForm Noncommercial 1.0.0 to the extent of the licensor's rights. Existing upstream MIT notice remains unchanged.

Thanks to RockyRaccoon995 for community compatibility assistance.
