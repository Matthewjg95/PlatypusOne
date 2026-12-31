# Offline UI render harness — see main.cpp. Not an app: one-shot CLI.
add_executable(ui_preview
    main.cpp)

target_link_libraries(ui_preview PRIVATE
    platypus::ai
    platypus::app_engineering_scout
    platypus::camera_bayer
    platypus::capture_to_step
    platypus::renderer
    platypus::scout_kiosk_core
    platypus::shell
    platypus::viewer
    platypus::vision)

platypus_set_warnings(ui_preview)
