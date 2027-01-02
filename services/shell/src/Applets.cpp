#include <platypus/hal/IDisplay.hpp>
#include <platypus/shell/Applets.hpp>
#include <platypus/shell/Shell.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace platypus::shell {

namespace {

using renderer::Color;
using renderer::Rect;
using Renderer = renderer::Renderer;

constexpr Color kBackground{12, 14, 18};
constexpr Color kText{230, 232, 236};
constexpr Color kMuted{140, 146, 158};
constexpr Color kAccent{255, 196, 0};
constexpr Color kGood{80, 200, 120};
constexpr Color kWarn{255, 110, 90};

Rect contentOf(appfw::AppContext& ctx) {
    if (ctx.contentArea.w > 0) return ctx.contentArea;
    const auto info = ctx.renderer.displayInfo();
    return {0, 0, info.width, info.height};
}

std::int32_t scaleOf(appfw::AppContext& ctx) {
    const auto info = ctx.renderer.displayInfo();
    return std::max(1, std::min<std::int32_t>(info.width, info.height) / 240);
}

/// Word-wrapped lines from (x, y) within width w; returns the y below.
std::int32_t paragraph(Renderer& r, std::int32_t x, std::int32_t y, std::int32_t w,
                       const std::string& text, Color c, std::int32_t s) {
    std::string line;
    std::size_t i = 0;
    const auto flush = [&] {
        if (line.empty()) return;
        r.drawText(x, y, line, c, s);
        y += Renderer::textHeight(s) + 3 * s;
        line.clear();
    };
    while (i <= text.size()) {
        const auto sp = text.find(' ', i);
        const std::string word =
            text.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (!line.empty() && Renderer::textWidth(candidate, s) > w) flush();
        line = line.empty() ? word : line + " " + word;
        if (sp == std::string::npos) break;
        i = sp + 1;
    }
    flush();
    return y;
}

template <std::size_t I>
std::unique_ptr<appfw::IApp> makePreview() {
    const auto all = standardManifests();
    return std::make_unique<PreviewApplet>(all[I], previewNotes(all[I].id));
}

std::unique_ptr<appfw::IApp> makeSystem() {
    return makeSystemApplet(nullptr);
}

std::string format(const char* pattern, double a, double b = 0.0, double c = 0.0) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), pattern, a, b, c);
    return buf;
}

double secondsSince(std::chrono::steady_clock::time_point then,
                    std::chrono::steady_clock::time_point now) {
    return std::chrono::duration<double>(now - then).count();
}

/// Rounded to 0.1, and never the "-0.0" a level board would flicker to.
double tenths(double v) {
    return std::round(v * 10.0) / 10.0 + 0.0;
}

using Level = StatusRow::Level;

StatusRow tofRow(const hal::tof::TofSnapshot& s, std::chrono::steady_clock::time_point now) {
    if (s.frame && now - s.frameArrived <= hal::tof::kFrameStaleAfter) {
        const auto& zones = s.frame->zones;
        const auto valid = std::count_if(zones.begin(), zones.end(), [](const hal::tof::Zone& z) {
            return hal::tof::isValid(z.status);
        });
        const auto mm = hal::tof::centralMedianMm(*s.frame);
        std::string text = mm ? format("%.0f mm centre", *mm) : "no valid centre";
        text += ", " + std::to_string(valid) + "/" + std::to_string(zones.size()) + " zones";
        if (s.hz > 0) text += format(", %.1f Hz", s.hz);
        return {"TOF", text, valid > 0 ? Level::Good : Level::Warn};
    }
    // An error the sketch has since recovered from is history, not status.
    if (s.sketchState == "ERROR")
        return {"TOF", "sensor error " + (s.tofError.empty() ? "(no code)" : s.tofError),
                Level::Warn};
    if (s.frame)
        return {"TOF", format("no frame for %.0f s", secondsSince(s.frameArrived, now)),
                Level::Warn};
    return {"TOF", s.heartbeat ? "connected, no frames (" + s.sketchState + ")" : "starting",
            s.heartbeat ? Level::Warn : Level::Info};
}

/// For a part without live data: what the sketch last said about it.
StatusRow partRow(const char* label, const hal::tof::TofSnapshot& s, hal::tof::PartState part) {
    if (part == hal::tof::PartState::Off) return {label, "board does not answer", Level::Warn};
    if (s.heartbeat && part == hal::tof::PartState::Unknown)
        return {label, "this MCU sketch does not read it", Level::Warn};
    return {label, "starting", Level::Info};
}

StatusRow imuRow(const hal::tof::TofSnapshot& s, std::chrono::steady_clock::time_point now) {
    if (s.imuPart == hal::tof::PartState::Off) return partRow("IMU", s, s.imuPart);
    if (!s.imu) return partRow("IMU", s, s.imuPart);
    if (now - s.imuArrived > hal::tof::kImuStaleAfter)
        return {"IMU", format("no sample for %.1f s", secondsSince(s.imuArrived, now)),
                Level::Warn};
    const double mag = hal::tof::accelMagnitudeMg(*s.imu);
    const auto tilt = hal::tof::gravityTilt(*s.imu);
    if (!tilt) return {"IMU", format("%.0f mg, no gravity direction", mag), Level::Warn};
    if (std::abs(mag - 1000.0) > hal::tof::kImuStillToleranceMg)
        return {"IMU", format("moving, %.0f mg", mag), Level::Info};
    return {"IMU",
            format("roll %.1f pitch %.1f deg, %.0f mg", tenths(tilt->rollDeg),
                   tenths(tilt->pitchDeg), mag),
            Level::Good};
}

StatusRow triggerRow(const hal::tof::TofSnapshot& s) {
    if (s.triggerPart != hal::tof::PartState::Ok) return partRow("TRIGGER", s, s.triggerPart);
    if (s.triggerDown) return {"TRIGGER", "PRESSED", Level::Good};
    // The button board answers with no switch soldered to it, so only a press
    // proves the trigger.
    if (s.triggerPresses == 0) return {"TRIGGER", "board answers, press it to test", Level::Info};
    return {"TRIGGER", "works, pressed " + std::to_string(s.triggerPresses) + "x", Level::Good};
}

}  // namespace

std::vector<appfw::AppManifest> standardManifests() {
    const auto card = [](const char* id, const char* name, const char* tagline, const char* icon,
                         bool camera, bool sensors, bool preview) {
        appfw::AppManifest m;
        m.id = id;
        m.name = name;
        m.version = kShellVersion;
        m.requiresCamera = camera;
        m.requiresSensors = sensors;
        m.tagline = tagline;
        m.icon = icon;
        m.preview = preview;
        return m;
    };
    return {
        card(ids::kScout, "SCOUT", "Measure a part on the card; sessions export CAD.", "scout",
             true, false, true),
        card(ids::kDepth, "DEPTH", "Camera and ToF depth, side by side and together.", "depth",
             true, true, true),
        card(ids::kShadowScan, "SHADOWSCAN", "Silhouette to engineering sketch.", "shadowscan",
             true, false, true),
        card(ids::kRoomScan, "ROOM SCAN", "Walls, openings and objects from depth.", "roomscan",
             true, true, true),
        card(ids::kViewer3d, "3D VIEWER", "Inspect models and scans in 3D.", "viewer3d", false,
             false, true),
        card(ids::kSystem, "SYSTEM", "Camera, ToF, IMU, battery and build status.", "system", false,
             false, false),
    };
}

std::vector<std::string> previewNotes(const std::string& id) {
    if (id == ids::kScout)
        return {"Runs on the device: the kiosk's capture, session and CAD export flow.",
                "Needs the CSI camera. Moving into the shell is stage 2 of #51."};
    if (id == ids::kDepth)
        return {"Runs on the device: live camera, the VL53L8CX 8x8 grid and the overlay.",
                "Needs the camera and the ToF sketch (PR #49). Built on claude/kiosk-depth-view."};
    if (id == ids::kShadowScan)
        return {"Turns a part's silhouette into a reviewable engineering sketch.",
                "Consumes ShadowScan Mobile and Platypus Lab outputs; Lab owns the experiment "
                "(#37, #51)."};
    if (id == ids::kRoomScan)
        return {"Maps walls, openings and objects from paired camera and depth evidence.",
                "Consumes Platypus Lab's room-mapping contract; waits on ToF Gate E (#16, #51)."};
    if (id == ids::kViewer3d)
        return {"Turns the STL files of a folder around on the device.",
                "Built (services/viewer), but this host does not provide it (#51)."};
    return {"Not built yet (#51)."};
}

PreviewApplet::PreviewApplet(appfw::AppManifest manifest, std::vector<std::string> notes)
    : manifest_(std::move(manifest)), notes_(std::move(notes)) {}

void PreviewApplet::onFrame(appfw::AppContext& ctx, std::chrono::milliseconds) {
    auto& r = ctx.renderer;
    const Rect c = contentOf(ctx);
    const std::int32_t s = scaleOf(ctx);
    const std::int32_t m = std::max(8, c.h / 20);
    r.fillRect(c, kBackground);
    const std::int32_t icon = c.h * 45 / 100;
    drawAppIcon(r, {c.x + m, c.y + m, icon, icon}, manifest_.icon);
    const std::int32_t tx = c.x + 2 * m + icon;
    const std::int32_t tw = c.x + c.w - m - tx;
    std::int32_t y = c.y + m;
    r.drawText(tx, y, manifest_.name, kText, s + 2);
    y += Renderer::textHeight(s + 2) + 4 * s;
    y = paragraph(r, tx, y, tw, manifest_.tagline, kMuted, s);
    y += 4 * s;
    r.drawText(tx, y, "NOT AVAILABLE HERE YET", kAccent, s);
    y += Renderer::textHeight(s) + 6 * s;
    y = std::max(y, c.y + m + icon + m);
    for (const auto& n : notes_)
        y = paragraph(r, c.x + m, y, c.w - 2 * m, n, kText, s) + 2 * s;
}

std::vector<StatusRow> sensorRows(const hal::tof::TofSnapshot& s,
                                  std::chrono::steady_clock::time_point now) {
    if (!s.connected) {
        const std::string why = s.lastError.empty() ? "connecting" : s.lastError;
        return {{"TOF", why, s.lastError.empty() ? Level::Info : Level::Warn},
                {"IMU", "needs the same link as the ToF", Level::Info},
                {"TRIGGER", "needs the same link as the ToF", Level::Info}};
    }
    if (now - s.lineArrived > hal::tof::kSilentAfter) {
        std::string text = format("MCU silent for %.0f s", secondsSince(s.lineArrived, now));
        if (s.rejects > 0) text += ", " + std::to_string(s.rejects) + " damaged lines";
        return {{"TOF", text, Level::Warn},
                {"IMU", "unknown, MCU silent", Level::Warn},
                {"TRIGGER", "unknown, MCU silent", Level::Warn}};
    }
    return {tofRow(s, now), imuRow(s, now), triggerRow(s)};
}

std::unique_ptr<appfw::IApp> makeSystemApplet(hal::tof::ITofSource* tof) {
    for (auto& m : standardManifests())
        if (m.id == ids::kSystem) return std::make_unique<SystemApplet>(m, tof);
    return nullptr;
}

SystemApplet::SystemApplet(appfw::AppManifest manifest, hal::tof::ITofSource* tof)
    : manifest_(std::move(manifest)), tof_(tof) {}

SystemApplet::~SystemApplet() {
    onStop();
}

void SystemApplet::onStart(appfw::AppContext&) {
    if (!tof_ || holding_) return;
    tof_->start();
    holding_ = true;
}

void SystemApplet::onStop() {
    if (!holding_) return;
    tof_->stop();
    holding_ = false;
}

void SystemApplet::onFrame(appfw::AppContext& ctx, std::chrono::milliseconds) {
    auto& r = ctx.renderer;
    const Rect c = contentOf(ctx);
    const std::int32_t s = scaleOf(ctx);
    const std::int32_t m = std::max(8, c.h / 20);
    r.fillRect(c, kBackground);
    const auto info = r.displayInfo();
    std::int32_t y = c.y + m;
    const auto row = [&](const std::string& label, const std::string& value, Color vc) {
        r.drawText(c.x + m, y, label, kMuted, s);
        const std::int32_t vx = m + Renderer::textWidth("XXXXXXXXXX", s);
        y = paragraph(r, c.x + vx, y, c.w - vx - m, value, vc, s) + 2 * s;
    };
    r.drawText(c.x + m, y, "SYSTEM", kAccent, s + 1);
    y += Renderer::textHeight(s + 1) + 6 * s;
    row("SHELL", std::string("v") + kShellVersion, kText);
    row("BOARD", std::string(ctx.board.id()), kText);
    row("DISPLAY", std::to_string(info.width) + " x " + std::to_string(info.height), kText);
    row("CAMERA", ctx.board.camera() ? "present" : "not on this board",
        ctx.board.camera() ? kGood : kMuted);
    if (tof_) {
        for (const auto& line : sensorRows(tof_->snapshot(), std::chrono::steady_clock::now()))
            row(line.label, line.value,
                line.level == Level::Good ? kGood : (line.level == Level::Warn ? kWarn : kText));
    } else {
        for (const char* label : {"TOF", "IMU", "TRIGGER"})
            row(label, "no sensor link on this host", kMuted);
    }
    row("BATTERY", "no gauge on this device yet (#50)", kMuted);
}

void registerStandardApplets(appfw::AppRegistry& registry,
                             const std::vector<ProvidedApplet>& provided) {
    static constexpr std::unique_ptr<appfw::IApp> (*kPreview[])() = {
        makePreview<0>, makePreview<1>, makePreview<2>, makePreview<3>, makePreview<4>};
    auto manifests = standardManifests();
    for (std::size_t i = 0; i < manifests.size(); ++i) {
        auto m = manifests[i];
        const auto it = std::find_if(provided.begin(), provided.end(),
                                     [&](const ProvidedApplet& p) { return p.id == m.id; });
        if (it != provided.end() && it->factory) {
            m.preview = false;
            registry.add(std::move(m), it->factory);
        } else if (m.id == ids::kSystem) {
            registry.add(std::move(m), makeSystem);
        } else if (i < std::size(kPreview)) {
            registry.add(std::move(m), kPreview[i]);
        }
    }
}

}  // namespace platypus::shell
