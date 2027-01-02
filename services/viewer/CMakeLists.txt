# 3D viewer: STL loading, a z-buffer rasterizer and the shell applet (#51).
# Portable, so host CI tests it and tools/ui_preview renders it.
add_library(platypus_viewer STATIC
    src/MeshView.cpp
    src/Stl.cpp
    src/ViewerApplet.cpp)
add_library(platypus::viewer ALIAS platypus_viewer)

target_include_directories(platypus_viewer PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(platypus_viewer PUBLIC
    platypus::appfw
    platypus::geometry
    platypus::renderer
    platypus::shell)

platypus_set_warnings(platypus_viewer)
