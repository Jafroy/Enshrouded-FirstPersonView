# FirstPersonView 1.10.34-1

Windows x64 client for Enshrouded 1326332, Steam 27410447. Close the game and choose one installation method.

- Kiln Launcher. Import FirstPersonView-Kiln.zip into Library. Add first_person_view 1.10.34-1 to your own profile, enable it, apply the profile and launch through Kiln. The default key is DELETE.
- Standalone Shroudtopia. Back up shroudtopia.json, remove previous FPV copies from mods and copy mods/first_person_view.dll from FirstPersonView-Shroudtopia.zip into the game’s mods directory. The default key is INSERT.

Enter a world and press the configured key to toggle. Existing keys take precedence. Change INSERT if it opens the Kiln overlay. FPV does not log startup or gameplay. The loader maintains its own logs. In Kiln, check kiln/state/shroudtopia.json for the active version and settings file.

Use CameraUse Camera → Water to adjust forward, vertical and side offsets in centimetres separately for swimming and diving. Camera → Crouching includes a crouched eye height offset of −0.05 m. Set this to 0 for the r10 height. The Camera tab also controls the extra camera drop and reach when looking down in combat. Set both extra offsets to zero for r7 behaviour. The default drop is 0.10 m. Set attack_camera_lowering_m to 0 to disable it. Both loaders passed an in-game camera check. Body Turn and stamina HUD pinning default to on. Existing settings take precedence. The Default profile restores all mod settings. On land the local model keeps its facing during backward travel. Turning the camera beyond the threshold turns the visible model toward the view, including during sprint and crouch. Movement and foot animation remain under game control, so feet may slide. Swimming and diving keep the existing horizontal body turn. Glide and special actions suspend turning. Test in single player first.

With Body Turn enabled, Camera → Motion → Moving backward controls three extra offsets. Walking backward adds 5 cm forward. Running backward adds 10 cm forward and 3 cm down. Set all three to zero for r15 behaviour.

Close the game. On Windows, run FPVConfigTool.exe with Microsoft Edge WebView2 Runtime installed. The app opens the applied Kiln profile at startup. Check the name and full path before editing. Reconnect after profile changes. Edits are saved automatically with verified backups. In classic mode choose the game folder.

FPVConfigTool.html is also available as a standalone offline editor. Chrome and Edge restrict direct access to AppData. Choose Kiln and open the individual shroudtopia.json file instead. Use Enshrouded\kiln\profile.json to display the expected path. Download a backup and the edited JSON, then replace the file in the correct profile manually. Folder linking and autosave remain available for browser-accessible directories. Settings take effect at next launch. Never replace the full loader file with config/defaults.json. Use Diagnostics to select a local log or download a report. No files are uploaded.

From the source tree run BUILD.bat -GameExe "path to enshrouded.exe" with MSVC, Windows SDK, CMake and Node.js 24. Debug builds use -Configuration Debug. Standalone tools use node tools/analyze.mjs or node tools/migrate.mjs followed by the input path.


The local head shadow behavior from r18 is preserved. The user confirmed the shadow in r18.
