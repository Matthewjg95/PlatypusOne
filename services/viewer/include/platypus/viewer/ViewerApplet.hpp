// 3D VIEWER: turns the STL files of a folder around on the device (#51).
//
// Drag to turn, buttons for the next model, the standard views and the zoom.
// Board button A shows the next model, B the next standard view. While the
// view moves it is drawn at half size, so a slow board keeps up with the
// finger; it sharpens when the finger rests.
#pragma once

#include <platypus/appfw/IApp.hpp>
#include <platypus/renderer/Renderer.hpp>
#include <platypus/viewer/MeshView.hpp>
#include <platypus/viewer/Stl.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace platypus::viewer {

struct ViewerDeps {
    std::filesystem::path models = "models";  ///< *.stl directly in this folder
    std::uint8_t buttonNext = 1;              ///< board button A
    std::uint8_t buttonView = 2;              ///< board button B
};

/// The *.stl files directly in `dir`, by name, at most 200.
[[nodiscard]] std::vector<std::filesystem::path> findModels(const std::filesystem::path& dir);

/// Shown when the folder has no models: a 40 x 20 x 25 stepped block. It is
/// built in and labelled as an example, never as a scan.
[[nodiscard]] geometry::Mesh exampleMesh();

class ViewerApplet final : public appfw::IApp {
   public:
    explicit ViewerApplet(ViewerDeps deps);
    [[nodiscard]] const appfw::AppManifest& manifest() const noexcept override { return manifest_; }
    void onStart(appfw::AppContext& ctx) override;
    void onStop() override;
    void onFrame(appfw::AppContext& ctx, std::chrono::milliseconds dt) override;
    void onTouch(const hal::TouchEvent& event) override;
    void onButton(const hal::ButtonEvent& event) override;

    enum Button : std::size_t { kNext, kView, kZoomOut, kZoomIn, kButtons };
    struct Layout {
        renderer::Rect view, panel;
        std::array<renderer::Rect, kButtons> buttons;
        std::int32_t scale = 1;
    };
    [[nodiscard]] static Layout computeLayout(const renderer::Rect& area,
                                              const hal::DisplayInfo& display);

    [[nodiscard]] const Layout& layout() const noexcept { return layout_; }
    [[nodiscard]] const Camera& camera() const noexcept { return camera_; }
    [[nodiscard]] const std::string& name() const noexcept { return name_; }
    [[nodiscard]] const std::string& error() const noexcept { return error_; }
    [[nodiscard]] const Bounds& bounds() const noexcept { return bounds_; }
    /// Size of the last drawn picture: half the view while it moves.
    [[nodiscard]] const View& picture() const noexcept { return picture_; }

   private:
    void show(std::size_t index);
    void press(Button b);
    void changed();

    appfw::AppManifest manifest_;
    ViewerDeps deps_;
    Layout layout_;
    std::vector<std::filesystem::path> files_;
    std::size_t index_ = 0, preset_ = 0;
    geometry::Mesh mesh_;
    Bounds bounds_;
    std::string name_, error_;
    Camera camera_;
    View picture_;
    bool dragging_ = false, dirty_ = true, coarse_ = false;
    std::int32_t lastX_ = 0, lastY_ = 0;
    std::chrono::milliseconds rest_{0};
};

}  // namespace platypus::viewer
