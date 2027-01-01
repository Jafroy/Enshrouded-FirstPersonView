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
