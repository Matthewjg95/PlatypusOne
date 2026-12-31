// 3D viewer: STL reading (good and damaged files), the projection against
// hand-worked sizes, and the applet through the shell.
#include <platypus/appfw/AppRegistry.hpp>
#include <platypus/filesystem/ProjectStore.hpp>
#include <platypus/shell/Applets.hpp>
#include <platypus/shell/Shell.hpp>
#include <platypus/viewer/MeshView.hpp>
#include <platypus/viewer/Stl.hpp>
#include <platypus/viewer/ViewerApplet.hpp>

#include <algorithm>
#include <bit>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace platypus;
using namespace std::chrono_literals;
using viewer::parseStl;

std::vector<std::byte> bytesOf(const std::string& s) {
    std::vector<std::byte> b;
    for (const char c : s)
        b.push_back(static_cast<std::byte>(c));
    return b;
}

void put32(std::vector<std::byte>& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        b.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFF));
}

/// Binary STL; the header starts with "solid", as many real exporters write.
std::vector<std::byte> binaryStl(const geometry::Mesh& m) {
    auto b = bytesOf("solid but binary");
    b.resize(80);
    put32(b, static_cast<std::uint32_t>(m.triangles.size()));
    for (const auto& t : m.triangles) {
        for (int i = 0; i < 3; ++i)
            put32(b, 0);  // no normal: the viewer computes its own
        for (const auto i : t)
            for (const float f : {m.vertices[i].x, m.vertices[i].y, m.vertices[i].z})
                put32(b, std::bit_cast<std::uint32_t>(f));
        b.resize(b.size() + 2);
    }
    return b;
}

const std::string kFacet =
    "facet normal 0 0 1\n outer loop\n vertex 0 0 0\n vertex 1.5e1 0 +0\n vertex 0 -2 0.25\n"
    " endloop\nendfacet\n";

void test_stl() {
    const auto block = viewer::exampleMesh();
    const auto good = binaryStl(block);
    const auto r = parseStl(good);
    assert(r.ok() && r.mesh.triangles.size() == block.triangles.size());
    const auto size = viewer::boundsOf(r.mesh).size();
    assert(size.x == 40 && size.y == 20 && size.z == 25);

    // ASCII, with a name that contains keywords, Windows line ends and two solids.
    const auto two = parseStl(bytesOf("solid my facet vertex\r\n" + kFacet + "endsolid my facet\n" +
                                      "solid b\n" + kFacet + "endsolid b\n"));
    assert(two.ok() && two.mesh.triangles.size() == 2);
    assert(two.mesh.vertices[1].x == 15 && two.mesh.vertices[2].z == 0.25f);

    // Every cut of a binary file is refused, never drawn in part.
    for (std::size_t n = 0; n < good.size(); n += 7)
        assert(!parseStl(std::span(good).first(n)).ok());
    auto longer = good;
    longer.push_back(std::byte{0});
    assert(!parseStl(longer).ok());

    // A count that does not fit the file must not lead to an allocation.
    auto lying = good;
    for (std::size_t i = 80; i < 84; ++i)
        lying[i] = std::byte{0xFF};
    assert(!parseStl(lying).ok());

    // Not-a-number and absurd coordinates.
    for (const float bad :
         {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 1e30f}) {
        auto m = block;
        m.vertices[0].x = bad;
        assert(!parseStl(binaryStl(m)).ok());
    }
    for (const std::string& text :
         {std::string{}, std::string{"solid"}, std::string{"hello"},
          "solid a\n" + kFacet,                             // no end
          std::string{"solid a\nendsolid a facet\n"},       // nothing in it
          "solid a\nvertex 1 2 3\n" + kFacet + "endsolid",  // vertex outside a facet
          std::string{"solid a\nfacet normal 0 0 1\nvertex 0 0 0\nvertex 1 0 0\nendfacet\n"
                      "endsolid a\n"},
          std::string{"solid a\nfacet normal 0 0 1\nvertex 0 0 nan\nvertex 1 0 0\n"
                      "vertex 1 1 0\nendfacet\nendsolid a\n"},
          std::string{"solid a\nfacet normal 0 0 1\nvertex 0 0 1,5\nvertex 1 0 0\n"
                      "vertex 1 1 0\nendfacet\nendsolid a\n"}})
        assert(!parseStl(bytesOf(text)).ok());
    std::puts("test_viewer_stl: OK");
}

struct Seen {
    int w = 0, h = 0, pixels = 0;
};
Seen seen(const viewer::View& v) {
    int x0 = v.width, x1 = -1, y0 = v.height, y1 = -1, n = 0;
    for (int y = 0; y < v.height; ++y)
        for (int x = 0; x < v.width; ++x)
            if (std::isfinite(v.depth[static_cast<std::size_t>(y * v.width + x)])) {
                x0 = std::min(x0, x), x1 = std::max(x1, x);
                y0 = std::min(y0, y), y1 = std::max(y1, y);
                ++n;
            }
    return {x1 - x0 + 1, y1 - y0 + 1, n};
}

void test_projection() {
    const auto m = viewer::exampleMesh();
    const auto b = viewer::boundsOf(m);
    viewer::View v;
    const auto near = [](double a, double e, double tol) { return std::abs(a - e) <= tol; };

    // 40 x 20 x 25 has a diagonal of sqrt(2625) = 51.235; 0.94 * 400 / that.
    viewer::drawMesh(m, b, {0, 0, 1}, 600, 400, v);
    const double k = v.pixelsPerUnit;
    assert(near(k, 7.3387, 0.001));
    // From the front: 40 wide, 25 high, and the L leaves 625 of 1000 mm2.
    auto s = seen(v);
    assert(near(s.w, 40 * k, 1.5) && near(s.h, 25 * k, 1.5));
    assert(near(s.pixels / (k * k), 625, 8));
    // The step is open at the upper right and solid at the upper left.
    const auto at = [&](double xMm, double zMm) {  // model x, z -> picture
        const auto px = static_cast<int>(300 + (xMm - 20) * k);
        const auto py = static_cast<int>(200 - (zMm - 12.5) * k);
        return v.depth[static_cast<std::size_t>(py * v.width + px)];
    };
    assert(std::isfinite(at(5, 20)) && std::isinf(at(30, 20)));
    assert(near(at(5, 20), -10, 0.01));  // the front face is the nearer one

    viewer::drawMesh(m, b, {90, 0, 1}, 600, 400, v);  // right: 20 wide, 25 high
    s = seen(v);
    assert(near(s.w, 20 * k, 1.5) && near(s.h, 25 * k, 1.5));
    viewer::drawMesh(m, b, {0, 90, 1}, 600, 400, v);  // top: 40 wide, 20 high
    s = seen(v);
    assert(near(s.w, 40 * k, 1.5) && near(s.h, 20 * k, 1.5));

    // Fits from every side, and has no pinholes: each row of the front face
    // is one unbroken run.
    for (int yaw = 0; yaw < 360; yaw += 30)
        for (int pitch = -90; pitch <= 90; pitch += 30) {
            viewer::drawMesh(m, b, {static_cast<float>(yaw), static_cast<float>(pitch), 1}, 120, 80,
                             v);
            for (int i = 0; i < 120; ++i)
                assert(std::isinf(v.depth[static_cast<std::size_t>(i)]) &&
                       std::isinf(v.depth[static_cast<std::size_t>(79 * 120 + i)]));
        }
    viewer::drawMesh(m, b, {0, 0, 1}, 600, 400, v);
    for (int y = 0; y < v.height; ++y) {
        int runs = 0;
        bool was = false;
        for (int x = 0; x < v.width; ++x) {
            const bool is = std::isfinite(v.depth[static_cast<std::size_t>(y * v.width + x)]);
            runs += is && !was;
            was = is;
        }
        assert(runs <= 1);
    }

    // No visible face is lost against the background in the opening view.
    viewer::drawMesh(m, b, {35, 25, 1}, 200, 150, v);
    for (std::size_t i = 0; i < v.depth.size(); ++i)
        if (std::isfinite(v.depth[i])) assert(v.rgb[i * 3 + 1] >= 45);  // background: 14

    // Flipped triangles look the same; nothing to draw is only background.
    auto flipped = m;
    for (auto& t : flipped.triangles)
        std::swap(t[1], t[2]);
    viewer::View f;
    viewer::drawMesh(m, b, {35, 25, 1}, 200, 150, v);
    viewer::drawMesh(flipped, b, {35, 25, 1}, 200, 150, f);
    int differ = 0;
    for (std::size_t i = 0; i < v.rgb.size(); ++i)
        differ += std::abs(int{v.rgb[i]} - int{f.rgb[i]}) > 1;
    assert(differ < static_cast<int>(v.rgb.size()) / 200);  // edge pixels may fall either way
    viewer::drawMesh({}, {}, {}, 50, 40, v);
    assert(seen(v).pixels == 0 && v.rgb.size() == 50u * 40u * 3u);
    viewer::drawMesh(m, b, {}, 0, 0, v);
    // Zoomed far in: clipped to the picture, not written outside it.
    viewer::drawMesh(m, b, {35, 25, 12}, 90, 70, v);
    assert(v.rgb.size() == 90u * 70u * 3u && seen(v).pixels > 0);
    std::puts("test_viewer_projection: OK");
}

class ViewerDisplay final : public hal::IDisplay {
   public:
    explicit ViewerDisplay(hal::DisplayInfo info) : info_(info) {}
    hal::DisplayInfo info() const noexcept override { return info_; }
    hal::Status setBacklight(float) override { return {}; }
    hal::Status present(std::span<const std::byte>) override { return {}; }
    hal::Status onTouch(std::function<void(const hal::TouchEvent&)>) override { return {}; }
    hal::Status onButton(std::function<void(const hal::ButtonEvent&)>) override { return {}; }

   private:
    hal::DisplayInfo info_;
};

hal::TouchEvent touch(hal::TouchEvent::Type t, int x, int y) {
    return {t, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(y)};
}

void write(const std::filesystem::path& p, const std::vector<std::byte>& b) {
    std::ofstream(p, std::ios::binary)
        .write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

void test_applet() {
    namespace fs = std::filesystem;
    using T = hal::TouchEvent::Type;
    using V = viewer::ViewerApplet;
    const fs::path dir = fs::temp_directory_path() / "platypus_test_viewer";
    std::error_code ec;
    fs::remove_all(dir, ec);

    auto display = std::make_shared<ViewerDisplay>(hal::DisplayInfo{800, 480, 16});
    renderer::Renderer r(display);
    shell::MinimalBoard board(display);
    filesystem::ProjectStore projects(nullptr);
    appfw::AppContext ctx{board, r, projects, {}};
    ctx.contentArea = {0, 37, 800, 443};

    // No folder: the example block, labelled as such.
    V v({dir});
    v.onStart(ctx);
    v.onFrame(ctx, 16ms);
    assert(v.name() == "EXAMPLE BLOCK" && v.error().empty());
    v.onButton({1, true});  // nothing to go on to
    assert(v.name() == "EXAMPLE BLOCK");
    v.onStop();

    fs::create_directories(dir / "folder.stl");  // a folder is not a model
    write(dir / "a.STL", binaryStl(viewer::exampleMesh()));
    write(dir / "b_cut.stl", bytesOf("solid cut\nfacet"));
    write(dir / "notes.txt", bytesOf("solid"));
    assert(viewer::findModels(dir).size() == 2);

    v.onStart(ctx);
    v.onFrame(ctx, 16ms);
    assert(v.name() == "a.STL" && v.bounds().size().x == 40);
    const auto& view = v.layout().view;
    assert(v.picture().width == view.w && v.picture().height == view.h);

    // Dragging right by 100 px turns by 50 degrees, at half size until the
    // finger has rested; the lift itself may be lost over the shell bar.
    const auto yaw = v.camera().yawDeg;
    v.onTouch(touch(T::Down, 200, 200));
    v.onTouch(touch(T::Move, 300, 200));
    v.onFrame(ctx, 16ms);
    assert(std::abs(v.camera().yawDeg - (yaw - 50)) < 0.01f);
    assert(v.picture().width == view.w / 2);
    for (int i = 0; i < 20; ++i)
        v.onFrame(ctx, 16ms);
    assert(v.picture().width == view.w);
    v.onTouch(touch(T::Move, 300, 5000));  // pitch stops at straight down
    assert(v.camera().pitchDeg == 90);
    v.onTouch(touch(T::Up, 300, 5000));
    const auto held = v.camera().yawDeg;
    v.onTouch(touch(T::Move, 100, 100));  // no finger down: nothing turns
    assert(v.camera().yawDeg == held);

    // The buttons are inside the panel and apart from each other and the view.
    const auto tap = [&](V::Button b) {
        const auto& q = v.layout().buttons[b];
        v.onTouch(touch(T::Down, q.x + q.w / 2, q.y + q.h / 2));
        v.onTouch(touch(T::Up, q.x + q.w / 2, q.y + q.h / 2));
    };
    tap(V::kZoomIn);
    assert(v.camera().zoom == 1.25f);
    for (int i = 0; i < 50; ++i)
        tap(V::kZoomOut);
    assert(v.camera().zoom == 0.5f);
    tap(V::kView);
    assert(v.camera().yawDeg == 0 && v.camera().pitchDeg == 0);
    tap(V::kNext);  // the damaged file says so and draws nothing
    v.onFrame(ctx, 16ms);
    assert(v.name() == "b_cut.stl" && !v.error().empty() && seen(v.picture()).pixels == 0);
    v.onButton({1, true});  // and board button A goes on to the first again
    v.onFrame(ctx, 16ms);
    assert(v.name() == "a.STL" && v.error().empty() && seen(v.picture()).pixels > 0);
    fs::remove(dir / "b_cut.stl");
    fs::remove(dir / "a.STL");  // removed while listed
    v.onButton({1, true});
    v.onFrame(ctx, 16ms);
    assert(!v.error().empty());
    v.onStop();

    // Landscape and portrait panels: everything inside, nothing overlapping.
    for (const auto& [w, h] : {std::pair{800, 480}, {480, 800}, {320, 240}}) {
        const hal::DisplayInfo info{static_cast<std::uint16_t>(w), static_cast<std::uint16_t>(h),
                                    16};
        const renderer::Rect area{0, 37, w, h - 37};
        const auto l = V::computeLayout(area, info);
        for (std::size_t i = 0; i < V::kButtons; ++i) {
            const auto& q = l.buttons[i];
            assert(q.x >= l.panel.x && q.x + q.w <= l.panel.x + l.panel.w);
            assert(q.y >= l.panel.y && q.y + q.h <= area.y + area.h && q.w > 40 && q.h >= 24);
        }
        assert(l.view.w * l.view.h + l.panel.w * l.panel.h == area.w * area.h);
    }

    // Through the shell: a ready card, opened and closed.
    appfw::AppRegistry reg;
    shell::registerStandardApplets(reg,
                                   {{shell::ids::kViewer3d, [&]() -> std::unique_ptr<appfw::IApp> {
                                         return std::make_unique<V>(viewer::ViewerDeps{dir});
                                     }}});
    for (const auto& m : reg.manifests())
        if (m.id == shell::ids::kViewer3d) assert(!m.preview);
    shell::Shell sh(reg, appfw::AppContext{board, r, projects, {}});
    sh.skipSplash();
    sh.open(shell::ids::kViewer3d);
    sh.frame(16ms);
    assert(sh.activeAppId() == shell::ids::kViewer3d);
    sh.onTouch(touch(T::Down, 10, 10));
    sh.frame(16ms);
    assert(sh.state() == shell::Shell::State::Home);
    fs::remove_all(dir, ec);
    std::puts("test_viewer_applet: OK");
}

}  // namespace

void test_viewer() {
    test_stl();
    test_projection();
    test_applet();
}
