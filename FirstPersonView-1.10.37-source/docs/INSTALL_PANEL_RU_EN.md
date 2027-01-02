# FirstPersonView 1.10.37

Enshrouded build 1326332 / Steam build 27410447, Windows x64. Client-side mod. Choose **one** installation route with the game closed. Built-in F8 settings panel; no external Config Tool.

## Русский

**Установка.** Архив **Kiln** импортируйте целиком через Add/Quick Add в нужный профиль Kiln Launcher: `FirstPersonView-1.10.37-Kiln.zip`. Не импортируйте Manual ZIP или отдельную DLL: Kiln может создать неверную карточку версии 0.0.0 без иконки. Выберите мод `first_person_view`, версия 1.10.37. Если в библиотеке уже есть тестовые варианты с тем же номером версии, убедитесь, что в активном профиле выбран новый импортированный архив. Не устанавливайте одновременно ручную DLL.

**Manual:** нужен уже установленный совместимый загрузчик Shroudtopia API 0.1.1. Загрузчик не входит в архив. С закрытой игрой сделайте резервную копию существующих `shroudtopia.json` и DLL, замените только `mods/first_person_view.dll` из `FirstPersonView-1.10.37-Manual.zip`. Не смешивайте Manual и Kiln.

**Управление.** Клавиша включения камеры сохраняется из существующих настроек (по умолчанию INSERT в Manual, DELETE в Kiln). **F8** открывает/закрывает встроенную панель; её клавишу можно переназначить независимо. Если камера уже назначена на F8, панель по умолчанию использует F7 и не меняет ваш существующий переключатель. Escape закрывает окно без сохранения. Сделайте изменения, нажмите **Сохранить**, затем **перезапустите игру**. Мод не меняет видеонастройки, драйверы и другие конфиги. Для удалённых профилей/настроек пользуйтесь только фактическим конфигом активного загрузчика.

**Совместимость Kiln:** для проверенных версий Radiance 1.3.2 и Flame Altar Placement Preview (AltarSurvey 1.2.3) используется проверенный рантайм Kiln 0.2.0-dev.33.47. Radiance по умолчанию использует F8 для света; при необходимости переназначьте одну из клавиш. Перед закреплением предпросмотра алтаря выключите FPV (DELETE по умолчанию), затем используйте управление предпросмотром (F6 по умолчанию). После снятия закрепления и выхода из предпросмотра вновь включите FPV. Автоматического распознавания закрепления нет. При загруженном совместимом AltarSurvey используется собственная дистанция камеры игры вместо настройки Pivot Distance в FPV; сохранённое значение настройки не меняется. Другие конфликты между сторонними модами не исправляются этой версией. Новые пути совместимости рассчитаны именно на указанные версии в Kiln.

**Подъём на лестнице:** F8 → Камера → Стабилизация. Базовая помощь 0–60 см, по умолчанию 41 см; дополнительная при беге 0–25 см, по умолчанию 12 см. Эта помощь действует только на распознанном крутом подъёме при включённой стабилизации высоты; беговая добавка дополнительно зависит от общей настройки подъёма при беге и фактического движения. Обе 0 отключают эту локальную помощь, другие фильтры остаются прежними. Значение — максимально возможная амплитуда, не постоянное смещение. Делайте небольшие изменения; одинаковый по движению очень крутой плавный склон может получить такую же коррекцию. Проверки столкновения/низкого потолка нет. Старые конфиги получают прежние значения, другие пользовательские поля сохраняются.

**Профили FPV:** выберите Default или сохраните именованный профиль. Загрузка профиля меняет только черновик панели; применяйте через Сохранить + перезапуск. Текущий язык и клавиша панели остаются при загрузке именованного профиля; конфликт клавиш отклоняет загрузку. Файл профилей `shroudtopia.json.fpv-presets.json` находится рядом с действующим конфигом. «Обновить страницу» перечитывает конфиг, не применяя черновик.

Панель — нативное окно внутри процесса игры; лучший вариант windowed/borderless. В эксклюзивном fullscreen системное окно может не появиться. Steam Deck: сопоставьте F8 (или свою клавишу) в Steam Input, трекпад с мышью и Tab/стрелки/Enter/Escape. Реальная работа в Proton/Deck требует проверки. Не меняйте глобальные настройки графики для появления панели.

Если панель не открывается, сначала проверьте, что мод успешно активировался для совместимой версии игры. С закрытой игрой создайте резервную копию конфигурации перед изменением `mods.FirstPersonView.menu_key`. Manual: `<папка игры>\shroudtopia.json`; Kiln: `%LOCALAPPDATA%\Kiln\profiles\<ID активного профиля>\config\shroudtopia\shroudtopia.json` (сверьте `configDir` в `<папка игры>\kiln\profile.json`, если путь нестандартный). При повреждении JSON восстановите проверенную .bak. Откат: закрыть игру и выбрать предыдущую версию в Kiln либо восстановить прежнюю DLL в Manual.

## English

**Installation:** close the game. For Kiln, import the entire `FirstPersonView-1.10.37-Kiln.zip` using Add/Quick Add to the intended profile and enable `first_person_view`, version 1.10.37. Do not import the Manual ZIP or a bare DLL into Kiln (that may create an incorrect 0.0.0 entry with no icon). Check the exact selected artifact if the library already contains a test build with the same version. Never install both variants simultaneously.

**Manual:** requires an existing compatible Shroudtopia API 0.1.1 loader (not included). With the game closed, back up your existing `shroudtopia.json` and previous DLL; replace only `mods/first_person_view.dll` from `FirstPersonView-1.10.37-Manual.zip`. Do not unpack the Kiln ZIP as a Manual mod.

**Controls:** existing camera-toggle binding is preserved (default INSERT for Manual, DELETE for Kiln). F8 opens/closes the native settings panel; it can be rebound independently. If the camera already uses F8, the panel defaults to F7 without changing your camera binding. Escape closes without saving. Press Save and restart the game to apply changes. No game graphics settings or drivers are changed. Only the actual loader configuration is edited; the loader's active flag and required head masking remain protected.

**Kiln compatibility:** the new qualified paths cover Radiance 1.3.2 and Flame Altar Placement Preview (AltarSurvey 1.2.3) with Kiln 0.2.0-dev.33.47. Radiance also uses F8 for its light by default; rebind either control if needed. Before pinning the altar preview, switch FPV off (DELETE by default), then use the preview's own control (F6 by default). Unpin and leave the preview before switching FPV back on. There is no automatic pin-state detection. While compatible AltarSurvey is loaded, the game's native camera pivot distance is retained instead of the FPV Pivot Distance setting; the stored setting is not changed. Unrelated third-party conflicts are outside this update. The new compatibility routes are specific to the stated package builds under Kiln.

**Stairs / steep ascent:** F8 → Camera → Stabilization. Base relief 0–60 cm (41 cm default); extra running ascent lift 0–25 cm (12 cm default). These scale the previous confirmed-ascent assistance rather than add a constant height. Both require vertical stabilization; the running part also requires the existing sprint-lift setting and real sprint motion. Both zero disable only this relief. An equally steep smooth slope with identical motion cannot be distinguished from stairs. Use small adjustments and check clearance beneath ceilings; this is not collision detection. Missing settings in older configs and profiles receive the previous defaults.

Named FPV settings profiles edit the panel draft only. Press Save and restart to apply. Profiles preserve current language and panel key; key conflicts are rejected. The preset file `shroudtopia.json.fpv-presets.json` is next to the active Shroudtopia config. Refresh page rereads the config without applying the draft.

Use windowed or borderless fullscreen for best panel visibility; exclusive fullscreen can hide owned native windows. For Steam Deck, map F8 or your chosen key using Steam Input, a trackpad as mouse, and Tab/arrows/Enter/Escape. Proton/Deck interaction requires live testing.

If the panel fails to open, first verify successful mod activation for the compatible game build. With the game closed, back up JSON before editing `mods.FirstPersonView.menu_key` only. Manual: `<game folder>\shroudtopia.json`. Kiln: `%LOCALAPPDATA%\Kiln\profiles\<active profile id>\config\shroudtopia\shroudtopia.json`; check `configDir` in `<game folder>\kiln\profile.json` for custom locations. Restore a verified .bak if JSON is corrupt. Rollback: close game and select previous artifact in Kiln or restore previous DLL in Manual.

## License / Лицензия

For rights held by the FPV project licensor: **PolyForm Noncommercial License 1.0.0**. Noncommercial use, modification and redistribution are permitted subject to the exact terms. Preserve the required notices. Read `LICENSE.txt`, `NOTICE.txt`, `THIRD_PARTY_NOTICES.md` and the separate upstream `Shroudtopia-LICENSE.txt` (MIT). The license does not override third-party rights.

Лицензия изменений проекта в пределах принадлежащих ему прав — **PolyForm Noncommercial 1.0.0**. Некоммерческое использование, изменение и распространение допускаются на условиях точного текста лицензии с сохранением уведомлений. Исходные MIT-компоненты сохраняют свою лицензию; права третьих лиц не передаются. 

Credits: Jafroy and GPT 6.3 Astra; s0T7x / Miguel Oppermann; Aerox912; RockyRaccoon995 (compatibility assistance).
