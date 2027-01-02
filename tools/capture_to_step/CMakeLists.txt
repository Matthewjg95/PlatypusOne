# Stored capture -> editable STEP file (README.md). The library is separate so
# that the tests run the same code; ui_preview shares its capture reader.
add_library(platypus_capture_to_step STATIC
    CaptureFile.cpp
    CaptureToStep.cpp)
add_library(platypus::capture_to_step ALIAS platypus_capture_to_step)
target_include_directories(platypus_capture_to_step PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(platypus_capture_to_step
    PUBLIC platypus::camera platypus::export
    PRIVATE platypus::camera_bayer platypus::observation platypus::vision)
platypus_set_warnings(platypus_capture_to_step)

add_executable(capture_to_step main.cpp)
target_link_libraries(capture_to_step PRIVATE platypus::capture_to_step)
platypus_set_warnings(capture_to_step)
