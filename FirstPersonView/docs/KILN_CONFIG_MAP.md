# Карта настроек

ID в Library и в профиле — first_person_view. Имя C++ и единственный ключ настроек — FirstPersonView. Kiln создаёт mods.FirstPersonView.active=true только при отсутствии записи у разрешённого профильного мода. Ранее заданный false сохраняется. В пакет не включён shroudtopia.default для другого ID. Включение в профиле и active в JSON независимы.

Установка определяется installs/*.active.json, дополнительно путь к применённому kiln/profile.json указывает выбранную игру. Для native профиль хранит profiles/<id>/config/shroudtopia/shroudtopia.json. Для copy следует читать действующий configDir в игре. Пользовательские настройки хранятся отдельно от Library. По meta.json редактор проверяет ID профиля и состав модов. Файл состояния игры нужен только для диагностики. В обычной установке файл лежит рядом с EXE. Схема 2. Ниже источник в обоих случаях — mods.FirstPersonView в файле контекста. При наличии основного ключа он имеет приоритет.

|Параметр|Внутренний ключ|Тип|По умолчанию|Источник чтения|
|---|---|---|---|---|
|active|enabled|boolean|true|active|
|toggle_key|key|string|"INSERT"|toggle_key|
|show_equipment|gear|boolean|true|show_equipment|
|show_local_player_mesh|mesh|boolean|true|show_local_player_mesh|
|hide_head|head|boolean|true|hide_head|
|stamina_hud_pin_left_enabled|hud|boolean|true|stamina_hud_pin_left_enabled или stamina_hud_pin_enabled|
|stamina_hud_position_x|x|number|700|stamina_hud_position_x или stamina_hud_x|
|stamina_hud_position_y|y|number|634|stamina_hud_position_y или stamina_hud_y|
|body_turn_to_camera_enabled|turn|boolean|true|body_turn_to_camera_enabled|
|body_turn_start_threshold_degrees|threshold|number|45|body_turn_start_threshold_degrees|
|body_turn_max_degrees_per_second|rate|number|300|body_turn_max_degrees_per_second|
|camera_pivot_distance|pivot|number|0|camera_pivot_distance|
|camera_eye_forward_offset|forward|number|-0.2|camera_eye_forward_offset или eye_forward_offset|
|camera_eye_height_offset|height|number|-0.1|camera_eye_height_offset или eye_height_offset|
|vertical_compensation_enabled|vertical|boolean|true|vertical_compensation_enabled|
|vertical_target_gap_m|gap|number|1.75|vertical_target_gap_m или vertical_target_gap|
|vertical_max_correction_m|limit|number|0.35|vertical_max_correction_m или vertical_max_correction|
|swim_camera_forward_m|swimReach|number|0.85|swim_camera_forward_m|
|swim_camera_lowering_m|swimDrop|number|0.08|swim_camera_lowering_m|
|swim_camera_side_m|swimSide|number|0|swim_camera_side_m|
|dive_camera_forward_m|diveReach|number|0.95|dive_camera_forward_m|
|dive_camera_lowering_m|diveDrop|number|0.78|dive_camera_lowering_m|
|dive_camera_side_m|diveSide|number|0|dive_camera_side_m|
|attack_camera_lowering_m|attackDrop|number|0.1|attack_camera_lowering_m|
|attack_look_down_lowering_m|lookDrop|number|0.22|attack_look_down_lowering_m|
|attack_look_down_forward_m|lookReach|number|0.15|attack_look_down_forward_m|
|crouch_camera_lowering_m|lower|number|0.35|crouch_camera_lowering_m или crouch_camera_lowering|
|crouch_eye_height_offset_m|crouchTrim|number|-0.05|crouch_eye_height_offset_m|
|crouch_camera_ease_time_s|ease|number|0.12|crouch_camera_ease_time_s или crouch_camera_ease_time|
|crouch_camera_forward_offset_m|lean|number|0.5|crouch_camera_forward_offset_m или crouch_forward_offset|
|crouch_camera_walk_forward_offset_m|walk|number|0.15|crouch_camera_walk_forward_offset_m или crouch_walk_forward_offset|
|crouch_camera_pitch_degrees|pitch|number|2|crouch_camera_pitch_degrees или crouch_camera_pitch|
|run_camera_pitch_degrees|run|number|1.5|run_camera_pitch_degrees или run_camera_pitch|
|movement_follow_compensation_enabled|follow|boolean|true|movement_follow_compensation_enabled или movement_compensation_enabled|
|movement_follow_max_correction_m|radius|number|0.1|movement_follow_max_correction_m или movement_max_correction|
|backward_walk_forward_m|backWalk|number|0.05|backward_walk_forward_m|
|backward_run_forward_m|backRun|number|0.1|backward_run_forward_m|
|backward_run_lowering_m|backDrop|number|0.03|backward_run_lowering_m|
|sprint_vertical_lift_enabled|lift|boolean|true|sprint_vertical_lift_enabled|
|sprint_vertical_lift_max_m|rise|number|0.15|sprint_vertical_lift_max_m|
|sprint_speed_start_mps|start|number|5.5|sprint_speed_start_mps|
|sprint_speed_full_mps|full|number|8|sprint_speed_full_mps|
|body_lean_follow_enabled|track|boolean|true|body_lean_follow_enabled|
|body_root_forward_follow_max_m_v2|travel|number|0.45|body_root_forward_follow_max_m_v2|
|body_root_vertical_drop_ratio_v3|drop|number|0.95|body_root_vertical_drop_ratio_v3|
|body_lean_follow_start_mps|slow|number|2.5|body_lean_follow_start_mps|
|body_lean_follow_full_mps|fast|number|8|body_lean_follow_full_mps|

В Kiln при отсутствии toggle_key используется DELETE. hide_head всегда включён.
