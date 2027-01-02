# Dependency-free assert-based tests for now; migrate to Catch2 in
# third_party once vendoring policy is decided (ROADMAP: infra/test-framework).
add_executable(platypus_tests
    test_app_registry.cpp
    test_applets.cpp
    test_bayer.cpp
    test_capture_to_step.cpp
    test_event_queue.cpp
    test_export.cpp
    test_fastener_classifier.cpp
    test_inspect.cpp
    test_kms_helpers.cpp
    test_linked_display.cpp
    test_mcu_framing.cpp
    test_observation.cpp
    test_outline.cpp
    test_presentation_framing.cpp
    test_renderer.cpp
    test_rim_glint.cpp
    test_scout_analyzer.cpp
    test_scout_capture.cpp
    test_scout_card.cpp
    test_scout_validation.cpp
    test_session.cpp
    test_settings_store.cpp
    test_shell.cpp
    test_straight_photo.cpp
    test_tof.cpp
    test_viewer.cpp)

target_link_libraries(platypus_tests PRIVATE
    platypus::ai
    platypus::camera_bayer
    platypus::capture_to_step
    platypus::app_engineering_scout
    platypus::appfw
    platypus::display_kms
    platypus::export
    platypus::display_linked
    platypus::observation
    platypus::renderer
    platypus::scout_kiosk_core
    platypus::scout_validation
    platypus::session
    platypus::shell
    platypus::tof
    platypus::viewer
    platypus::vision)

platypus_set_warnings(platypus_tests)

# The tests are assert-based, and Release configs define NDEBUG, which
# compiles every assert out — a Release test run would pass while verifying
# nothing. Undefine it for the test target only (target options come after
# the per-config /DNDEBUG, so the -U/ /U wins).
if(MSVC)
    target_compile_options(platypus_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(platypus_tests PRIVATE -UNDEBUG)
endif()

# The stored washer photo is real evidence, read where it is kept.
target_compile_definitions(platypus_tests PRIVATE
    PLATYPUS_WASHER_CAPTURE="${PROJECT_SOURCE_DIR}/docs/hardware/evidence/scout-2026-10-02-washer/scan-0053")

add_test(NAME platypus_tests COMMAND platypus_tests)
add_test(NAME capture_to_step_example
    COMMAND capture_to_step --example --out ${CMAKE_CURRENT_BINARY_DIR}/example_plate.step)
