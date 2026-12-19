# Аудит 1.11.44 от 16.12.2026

Эталон только для исследования. Изучены src/dllmain.cpp (настройки, клавиши, HUD, жизненный цикл), camera_patch.h (профили и видимость), camera_pivot_distance_hook.h и camera_final_pose_hook.h (геометрия и телеметрия), camera_memory.h (защита чтения), actor_rotation_query_hook.h и actor_rotation_source_writer_override.h (поворот). Изучены ABI include/shroudtopia.h, сценарии BUILD, экспорт CreateModInstance из build/first_person_view.dll (SHA-256 32dee722c924e2a6c3b57fd155e08d30679c193e90ccc20ddd9ce752f356d2d1), назначение валидаторов validate_target_exe и трёх validate_water_*, схема и рекомендации HTML, README_RU.txt. PDB, ILK, LIB, EXP, OBJ и кэш Python являются артефактами сборки. Отдельного changelog в поставке нет.

В игре проверены BUILD-RECEIPT, хеши обеих DLL загрузчика, INSTALL, RELEASE-NOTES, журналы и резервные настройки. mods пуст, JSON состоит из LF. Последний запуск по журналу 12 декабря с 1.10.97. Есть записи 1.11.59, они исключены. Журнал не подтверждает 1.11.44 на патче от 15 декабря. Старый валидатор требует 598f0973a2bc5752f0e9ce1f70a5fccbe1387f9b9a0a19100b8aa80dabdf21d6, timestamp 1796740897, image 0x2a7c000. Файла этой игры нет.

|Возможность|Старое поведение|Ограничение|Новое решение|
|---|---|---|---|
|First Person|INSERT, старт в третьем лице, 04–10 и 24 → 22|глобальный перехват клавиатуры, изменение запроса|фронт клавиши в игровом контексте, отдельный запрос селектору|
|Pivot|0–2.5 м, временная запись в состояние|внешний наблюдатель мог увидеть подмену|частная копия входа transform|
|Eye|горизонтальная ось +Z, отрицательное значение вперёд, Y вверх|несколько записей Q32|одна композиция из свежей позы|
|Vertical|ограниченное выравнивание по высоте root|отдельное изменение Y|ограничитель скорости коррекции|
|Movement|подтягивание XZ, подъём в спринте, наклон по скорости|зависимость от выборки скорости и позы|единая оценка скорости и сброс на разрывах|
|Crouch|11 → 23, опускание, вынос и наклон|11 отсутствует в отражённом enum|проверка ветки управления, отдельный вес приседа|
|Run|наклон вниз, подъём, следование телу|взаимодействие нескольких поправок|один локальный поворот с приседом|
|Player Visibility|раздельные флаги, маска рендер-слотов 0–5,15|контекст из кэша, флаги CPU вокруг CMOV|сопоставление локального Hide, маска в результате построителя модели|
|Stamina HUD|позиция от левого верхнего угла, исходный размер|глобальный detour фильтрует адрес возврата, постоянные пределы|один вызывающий виджет, ограничение доступной областью|
|Swimming / Diving|17 и 18 → 22|экспериментальные поиски трансформов|та же политика по именам, раздельные счётчики|
|Body Turn|порог, скорость и пауза 16|близость указателей не доказывает личность|вычисление шага отдельно, запрет записи без доказательства принадлежности|

## Карта RVA в hex по старому коду и независимому разбору EXE

|Назначение|1.11.44|Текущая игра, CALL → функция|
|---|---|---|
|player_camera_control|2ba7e2 → ec0d30|2ba7e2 → ec0e00|
|player_camera_transform|2baa12 → eb9e20|2baa12 → eb9ef0|
|итератор позы|2bb03a → 9c93e0|2bb03a → 9c94b0|
|local_player_hide|38d7ec → 49c6a0|38d7ec → 49c6a0|
|local_visual_equipment_hide|38dc9d → ec4270|38dc9d → ec4340|
|render_equipment_models_ag2|маска 38e646 и тест 38e7a2|38de46 → 38e520, 38e619 → 388dc0|
|floatingResourceWidgetRoot|bd7398 → d4ca10|bd7468 → d4cae0|
|actor_rotation|270b6d → 9c93e0, записи 27636c и 13fa576|270b6d → 9c94b0, запись запрещена|

## Карта параметров mods.FirstPersonView

Значения DLL, затем допустимый интервал. В HTML рекомендованы другие значения для HUD (вкл), приседа (0.45, 0.1, 0.2) и поворота (90,400). hide_head есть в DLL, но отсутствует в списке полей старого экрана.

- active (управление загрузчика), toggle_key INSERT, show_equipment, show_local_player_mesh, hide_head включены.
- camera_pivot_distance 0 [0,2.5], camera_eye_forward_offset −0.2 и camera_eye_height_offset −0.1 [−0.5,0.5].
- vertical_compensation_enabled вкл, vertical_target_gap_m 1.75 [0.26,3.99], vertical_max_correction_m 0.35 [0.01,0.75].
- movement_follow_compensation_enabled вкл, movement_follow_max_correction_m 0.1 [0.005,0.25].
- crouch_camera_lowering_m 0.35 [0,1.5], crouch_camera_ease_time_s 0.12 [0.03,1], crouch_camera_forward_offset_m 0.5 и crouch_camera_walk_forward_offset_m 0.15 [0,2], crouch_camera_pitch_degrees 2 [0,20], run_camera_pitch_degrees 1.5 [0,15].
- stamina_hud_pin_left_enabled выкл, stamina_hud_position_x 700 [0,4096], stamina_hud_position_y 634 [0,2160].
- body_turn_to_camera_enabled выкл, body_turn_start_threshold_degrees 45 [5,179], body_turn_max_degrees_per_second 300 [30,720].
- Дополнительно в DLL sprint_vertical_lift_enabled вкл, sprint_vertical_lift_max_m 0.15 [0,0.35], sprint_speed_start_mps 5.5, sprint_speed_full_mps 8. body_lean_follow_enabled вкл, body_root_forward_follow_max_m_v2 0.45 [0,0.45], body_root_vertical_drop_ratio_v3 0.95 [0,0.95], body_lean_follow_start_mps 2.5, body_lean_follow_full_mps 8. Для обеих пар скоростей начало [0,15], максимум выше начала до 20.
- stamina_hud_offset_x/y и show_equipment_v2, show_local_player_mesh_v2 из копии не читаются этой DLL. Сохранить без интерпретации.
