// PlatypusOS shell — the standard applet set and the applets the shell owns.
//
// The home carousel shows these cards in this order. Applets that need the
// device (camera, ToF) or are not built yet register a PreviewApplet on hosts
// where they cannot run, so the card and the screen say so instead of
// pretending (issue #51 tracks each one).
#pragma once

#include <platypus/appfw/AppRegistry.hpp>
#include <platypus/appfw/IApp.hpp>
#include <platypus/hal/tof/ITofSource.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace platypus::shell {

namespace ids {
inline constexpr const char* kScout = "one.platypus.scout";
inline constexpr const char* kDepth = "one.platypus.depth";
inline constexpr const char* kShadowScan = "one.platypus.shadowscan";
inline constexpr const char* kRoomScan = "one.platypus.roomscan";
inline constexpr const char* kViewer3d = "one.platypus.viewer3d";
inline constexpr const char* kSystem = "one.platypus.system";
}  // namespace ids

/// The six standard cards, in carousel order. `preview` is true for every
/// applet not built yet; a device host clears it for the ones it provides.
[[nodiscard]] std::vector<appfw::AppManifest> standardManifests();

/// What an unavailable applet will do, and where the work is tracked.
[[nodiscard]] std::vector<std::string> previewNotes(const std::string& appId);

/// Says what the applet will be, what it needs, and that it is not built.
class PreviewApplet final : public appfw::IApp {
   public:
    PreviewApplet(appfw::AppManifest manifest, std::vector<std::string> notes);
    [[nodiscard]] const appfw::AppManifest& manifest() const noexcept override { return manifest_; }
    void onStart(appfw::AppContext&) override {}
    void onStop() override {}
    void onFrame(appfw::AppContext& ctx, std::chrono::milliseconds dt) override;

   private:
    appfw::AppManifest manifest_;
    std::vector<std::string> notes_;
};

inline constexpr const char* kShellVersion = "0.1.0";

/// One line of the SYSTEM screen. Good is only ever something received now.
struct StatusRow {
    enum class Level { Good, Warn, Info };
    std::string label;
    std::string value;
    Level level = Level::Info;
};

/// The TOF, IMU and TRIGGER lines for what the sensor stream says at `now`.
/// An old sample is never shown as a current value.
[[nodiscard]] std::vector<StatusRow> sensorRows(const hal::tof::TofSnapshot& snap,
                                                std::chrono::steady_clock::time_point now);

/// Device status: shell version, display, board and camera from the context,
/// and the ToF, IMU and trigger live from the sensor stream. Like the depth
/// view it holds the stream only while it is open. Without a stream (`tof`
/// null) the lines say so. The battery has no gauge yet (#50).
class SystemApplet final : public appfw::IApp {
   public:
    explicit SystemApplet(appfw::AppManifest manifest, hal::tof::ITofSource* tof = nullptr);
    ~SystemApplet() override;
    [[nodiscard]] const appfw::AppManifest& manifest() const noexcept override { return manifest_; }
    void onStart(appfw::AppContext&) override;
    void onStop() override;
    void onFrame(appfw::AppContext& ctx, std::chrono::milliseconds dt) override;

   private:
    appfw::AppManifest manifest_;
    hal::tof::ITofSource* tof_;
    bool holding_ = false;
};

/// The SYSTEM applet on this sensor stream, for a host to provide. The source
/// must outlive the applet.
[[nodiscard]] std::unique_ptr<appfw::IApp> makeSystemApplet(hal::tof::ITofSource* tof);

/// Registers every standard card: the given factories where a host provides
/// the real applet, a PreviewApplet otherwise, and the SystemApplet.
struct ProvidedApplet {
    std::string id;
    appfw::AppFactory factory;
};
void registerStandardApplets(appfw::AppRegistry& registry,
                             const std::vector<ProvidedApplet>& provided = {});

}  // namespace platypus::shell
