// PlatypusOS HAL — a stream of ToF frames, as an applet sees it.
//
// The same stream carries the trigger and the IMU (protocol 2): they share the
// sensor's Qwiic bus and the MCU sketch, so whoever holds the ToF holds them.
//
// The device implements it with TofMonitorClient (the UNO Q MCU sketch over
// arduino-router's Monitor); hosts and tests use FakeTofSource. start()/stop()
// bracket ownership: the Monitor serves one client well, so an applet holds
// the stream only while it is open.
#pragma once

#include <platypus/hal/tof/TofProtocol.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace platypus::hal::tof {

/// Frames arrive at about 5 Hz; older than this is not a live picture.
inline constexpr std::chrono::milliseconds kFrameStaleAfter{1500};
/// IMU samples arrive at 10 Hz; older than this is not the capture's moment.
inline constexpr std::chrono::milliseconds kImuStaleAfter{500};
/// |a| further than this from 1 g: the device was moving, tilt is unreliable.
inline constexpr double kImuStillToleranceMg = 100.0;
/// The sketch sends a heartbeat every 5 s, so this long without any line means
/// it is stuck (a blocked Qwiic bus can hold it for a minute) or the link is dead.
inline constexpr std::chrono::milliseconds kSilentAfter{12000};

/// What the sketch's heartbeat and bring-up events say about a part on the bus.
/// Unknown covers both "no heartbeat yet" and a sketch too old to report it.
enum class PartState { Unknown, Ok, Off };

struct TofSnapshot {
    bool connected = false;
    std::optional<Frame> frame;
    std::chrono::steady_clock::time_point frameArrived{};
    double hz = 0.0;  ///< from MCU frame-ready times
    std::uint64_t frames = 0;
    std::uint64_t rejects = 0;  ///< CRC/format failures since start()
    char lastLevel = 0;         ///< level of the newest EVT
    std::string lastEvent;      ///< code of the newest EVT
    std::string lastError;      ///< newest EVT at level E, or the connect error
    // Trigger and IMU (protocol 2):
    std::uint64_t triggerPresses = 0;  ///< press edges received since start()
    bool triggerDown = false;
    std::optional<ImuSample> imu;  ///< newest IMU record
    std::chrono::steady_clock::time_point imuArrived{};
    // What the sketch reports about itself on this connection:
    std::chrono::steady_clock::time_point lineArrived{};  ///< newest good line, or the connect
    bool heartbeat = false;                               ///< a heartbeat arrived
    std::string sketchState;                              ///< e.g. RANGING, ERROR
    std::string tofError;                                 ///< the ToF's last error, empty for none
    PartState triggerPart = PartState::Unknown;  ///< the button board, not the switch on it
    PartState imuPart = PartState::Unknown;
};

/// Forgets what only the previous connection knew; counters and the newest
/// samples stay (their arrival times say how old they are).
void beginConnection(TofSnapshot& s, std::chrono::steady_clock::time_point now);

/// Applies one received line. Portable, so host tests run the same bookkeeping
/// the device client does.
void applyLine(TofSnapshot& s, std::string_view line, std::chrono::steady_clock::time_point now);

class ITofSource {
   public:
    virtual ~ITofSource() = default;
    virtual void start() = 0;
    virtual void stop() = 0;
    [[nodiscard]] virtual TofSnapshot snapshot() const = 0;
    [[nodiscard]] virtual std::string endpoint() const = 0;
};

/// A connected source serving one fixed frame: a tilted wall at ~214..233 mm
/// with a block at ~150 mm and an invalid corner, as recorded on the bench.
class FakeTofSource final : public ITofSource {
   public:
    FakeTofSource();
    void start() override {
        running_ = true;
        presses_ = 0;  // counted since start(), like the device client
    }
    void stop() override { running_ = false; }
    /// Test/demo controls: a trigger press, and the IMU sample to serve.
    void pressTrigger() noexcept { ++presses_; }
    void setImu(std::optional<ImuSample> s) { imu_ = std::move(s); }
    [[nodiscard]] TofSnapshot snapshot() const override;
    [[nodiscard]] std::string endpoint() const override { return "fake"; }
    [[nodiscard]] bool running() const noexcept { return running_; }

   private:
    Frame frame_;
    bool running_ = false;
    std::uint64_t presses_ = 0;
    std::optional<ImuSample> imu_;
};

}  // namespace platypus::hal::tof
