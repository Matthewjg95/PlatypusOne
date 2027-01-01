// Device shell: carousel motion, splash -> home -> applet -> home, and the
// standard applet set.
#include <platypus/appfw/AppRegistry.hpp>
#include <platypus/filesystem/ProjectStore.hpp>
#include <platypus/hal/tof/ITofSource.hpp>
#include <platypus/shell/Applets.hpp>
#include <platypus/shell/Carousel.hpp>
#include <platypus/shell/Shell.hpp>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace platypus;
using namespace std::chrono_literals;
using shell::Carousel;

class ShellDisplay final : public hal::IDisplay {
   public:
    hal::DisplayInfo info() const noexcept override { return {800, 480, 16}; }
    hal::Status setBacklight(float) override { return {}; }
    hal::Status present(std::span<const std::byte> pixels) override {
        frame_.assign(pixels.begin(), pixels.end());
        ++presents_;
        return {};
    }
    hal::Status onTouch(std::function<void(const hal::TouchEvent&)>) override { return {}; }
    hal::Status onButton(std::function<void(const hal::ButtonEvent&)>) override { return {}; }

    std::vector<std::byte> frame_;
    int presents_ = 0;
};

void settle(Carousel& c) {
    for (int i = 0; i < 100; ++i)
        c.tick(16ms);
}

void test_carousel_snaps_and_taps() {
    Carousel c(4);
    c.setPitch(400);

    // A short, slow drag (15 % of a card) springs back.
    c.press(500, 200);
    c.tick(400ms);
    c.drag(440, 200);
    assert(!c.release(440, 200).tap);
    settle(c);
    assert(c.page() == 0 && c.position() == 0.0);

    // Past a fifth of a card goes to the next one.
    c.press(500, 200);
    c.tick(400ms);  // slow drag: no flick
    c.drag(400, 200);
    (void)c.release(400, 200);
    settle(c);
    assert(c.page() == 1 && c.position() == 1.0);

    // A quick flick moves a page even when short.
    c.press(500, 200);
    c.tick(100ms);
    c.drag(450, 200);
    (void)c.release(450, 200);
    assert(c.page() == 2);
    settle(c);

    // Barely moving is a tap, and does not move the strip.
    c.press(400, 200);
    c.drag(405, 203);
    const auto rel = c.release(405, 203);
    assert(rel.tap && c.page() == 2);

    // Dragging past the last card gives way, then settles back.
    c.jumpTo(3);
    c.press(500, 200);
    c.drag(-500, 200);  // 2.5 cards beyond the end
    assert(c.position() > 3.0 && c.position() <= 3.25);
    (void)c.release(-500, 200);
    settle(c);
    assert(c.page() == 3 && c.position() == 3.0);

    // Buttons step and clamp.
    c.step(1);
    assert(c.page() == 3);
    c.step(-2);
    assert(c.page() == 1);
    std::puts("test_shell_carousel: OK");
}

void test_standard_applets() {
    appfw::AppRegistry reg;
    shell::registerStandardApplets(reg);
    const auto& m = reg.manifests();
    assert(m.size() == 6);
    assert(m.front().id == shell::ids::kScout && m.back().id == shell::ids::kSystem);
    for (const auto& a : m)
        assert(a.preview == (a.id != shell::ids::kSystem));  // only System is built
    for (const auto& a : m)
        assert(reg.create(a.id) != nullptr);

    // A host that provides an applet clears its preview flag.
    appfw::AppRegistry dev;
    shell::registerStandardApplets(dev,
                                   {{shell::ids::kDepth, +[]() -> std::unique_ptr<appfw::IApp> {
                                         return std::make_unique<shell::PreviewApplet>(
                                             appfw::AppManifest{}, std::vector<std::string>{});
                                     }}});
    for (const auto& a : dev.manifests())
        if (a.id == shell::ids::kDepth) assert(!a.preview);
    std::puts("test_shell_applets: OK");
}

void test_shell_flow() {
    auto display = std::make_shared<ShellDisplay>();
    renderer::Renderer r(display);
    shell::MinimalBoard board(display);
    filesystem::ProjectStore projects(nullptr);
    appfw::AppRegistry reg;
    shell::registerStandardApplets(reg);
    shell::ShellOptions opts;
    opts.splash = 1000ms;
    shell::Shell sh(reg, appfw::AppContext{board, r, projects, {}}, opts);

    assert(sh.state() == shell::Shell::State::Splash);
    sh.frame(500ms);
    assert(sh.state() == shell::Shell::State::Splash && display->presents_ == 1);
    sh.frame(600ms);
    assert(sh.state() == shell::Shell::State::Home);
    assert(sh.cards().size() == 6);

    // Button A steps through the cards, wrapping from the last to the first.
    for (int i = 0; i < 5; ++i)
        sh.onButton({1, true});
    assert(sh.carousel().page() == 5);
    sh.onButton({1, true});
    assert(sh.carousel().page() == 0);

    // Tapping the centred card opens it once the strip has settled.
    for (int i = 0; i < 60; ++i)
        sh.frame(16ms);
    const auto& card = sh.layout().card;
    const auto cx = static_cast<std::uint16_t>(card.x + card.w / 2);
    const auto cy = static_cast<std::uint16_t>(card.y + card.h / 2);
    sh.onTouch({hal::TouchEvent::Type::Down, cx, cy});
    sh.onTouch({hal::TouchEvent::Type::Up, cx, cy});
    sh.frame(16ms);
    assert(sh.state() == shell::Shell::State::App && sh.activeAppId() == shell::ids::kScout);

    // The bar's HOME returns to the carousel, on the same card.
    sh.onTouch({hal::TouchEvent::Type::Down, 10, 10});
    sh.frame(16ms);
    assert(sh.state() == shell::Shell::State::Home && sh.activeAppId().empty());
    assert(sh.carousel().page() == 0);

    // Button B opens the current card.
    sh.onButton({1, true});
    sh.onButton({2, true});
    sh.frame(16ms);
    assert(sh.activeAppId() == shell::ids::kDepth);
    std::puts("test_shell_flow: OK");
}

// --- SYSTEM: what the sensor stream says, in words.

/// A record as the sketch would send it: body plus its CRC.
std::string sealed(const std::string& body) {
    char crc[8];
    std::snprintf(crc, sizeof(crc), "*%04X", unsigned{hal::tof::crc16CcittFalse(body)});
    return "$" + body + crc;
}

std::string heartbeat(const std::string& state, const std::string& error,
                      const std::string& trigger, const std::string& imu) {
    return sealed("TOF,HB,1000,state=" + state + ",frames=0,last_error=" + error +
                  ",trigger=" + trigger + ",presses=7,imu=" + imu);
}

const shell::StatusRow& rowOf(const std::vector<shell::StatusRow>& rows, const std::string& label) {
    for (const auto& r : rows)
        if (r.label == label) return r;
    assert(false && "row missing");
    return rows.front();
}

bool says(const shell::StatusRow& r, const std::string& text) {
    return r.value.find(text) != std::string::npos;
}

void test_system_rows_follow_the_stream() {
    using Level = shell::StatusRow::Level;
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::time_point{} + 1000s;
    const auto rows = [](const hal::tof::TofSnapshot& s, Clock::time_point now) {
        auto r = shell::sensorRows(s, now);
        assert(r.size() == 3);
        return r;
    };

    // Not connected: the reason, and nothing good about any sensor.
    hal::tof::TofSnapshot s;
    s.lastError = "connect 127.0.0.1:7500: Connection refused";
    auto r = rows(s, t0);
    assert(says(rowOf(r, "TOF"), "Connection refused") && rowOf(r, "TOF").level == Level::Warn);
    for (const auto& row : r)
        assert(row.level != Level::Good);

    // Connected, nothing received yet: no claim either way.
    hal::tof::beginConnection(s, t0);
    r = rows(s, t0 + 1s);
    for (const auto& row : r)
        assert(row.value == "starting" && row.level == Level::Info);

    // The sketch is up but the ToF does not answer; trigger and IMU do.
    hal::tof::applyLine(s, heartbeat("ERROR", "NO_ACK", "ok", "ok"), t0 + 2s);
    hal::tof::applyLine(s, sealed("TOF,IMU,1,2,3,-500,0,866,0,0,0"), t0 + 2s);
    r = rows(s, t0 + 2100ms);
    assert(says(rowOf(r, "TOF"), "NO_ACK") && rowOf(r, "TOF").level == Level::Warn);
    assert(says(rowOf(r, "IMU"), "pitch 30.0") && rowOf(r, "IMU").level == Level::Good);
    // presses=7 in the heartbeat are since power-up, not seen here: not proof.
    assert(says(rowOf(r, "TRIGGER"), "press it") && rowOf(r, "TRIGGER").level == Level::Info);

    // A press shows while held, and is counted after.
    hal::tof::applyLine(s, sealed("TOF,EVT,5,I,TRIGGER,edge=press,presses=8,src=level"), t0 + 2s);
    assert(rowOf(rows(s, t0 + 2100ms), "TRIGGER").value == "PRESSED");
    hal::tof::applyLine(s, sealed("TOF,EVT,6,I,TRIGGER,edge=release,presses=8,src=level"), t0 + 2s);
    r = rows(s, t0 + 2100ms);
    assert(says(rowOf(r, "TRIGGER"), "1x") && rowOf(r, "TRIGGER").level == Level::Good);

    // Old samples stop counting as live; moving is not a tilt.
    assert(says(rowOf(rows(s, t0 + 4s), "IMU"), "no sample"));
    hal::tof::applyLine(s, sealed("TOF,IMU,1,3,4,0,0,1600,0,0,0"), t0 + 4s);
    assert(says(rowOf(rows(s, t0 + 4s), "IMU"), "moving"));

    hal::tof::applyLine(s, sealed("TOF,IMU,1,4,5,0,0,1000,0,0,0"), t0 + 4s);
    assert(says(rowOf(rows(s, t0 + 4s), "IMU"), "roll 0.0 pitch 0.0 deg"));  // not "-0.0"

    // Lost parts say so at once, even while the last sample is fresh, and a
    // trigger that vanishes while held is not held for ever.
    hal::tof::applyLine(s, sealed("TOF,EVT,7,I,TRIGGER,edge=press,presses=9,src=level"), t0 + 4s);
    hal::tof::applyLine(s, sealed("TOF,EVT,8,E,TRIGGER_LOST"), t0 + 4s);
    hal::tof::applyLine(s, sealed("TOF,EVT,8,E,IMU_LOST"), t0 + 4s);
    r = rows(s, t0 + 4s);
    for (const char* label : {"IMU", "TRIGGER"})
        assert(says(rowOf(r, label), "does not answer") && rowOf(r, label).level == Level::Warn);
    assert(!s.triggerDown);

    // A silent MCU makes everything unknown; damaged lines do not count as life.
    hal::tof::applyLine(s, "$TOF,HB,broken*0000", t0 + 16s);
    r = rows(s, t0 + 17s);
    assert(says(rowOf(r, "TOF"), "silent for 13 s") && says(rowOf(r, "TOF"), "1 damaged"));
    for (const auto& row : r)
        assert(row.level == Level::Warn);

    // A new connection does not inherit what the old one knew.
    hal::tof::beginConnection(s, t0 + 20s);
    assert(!s.heartbeat && s.triggerPart == hal::tof::PartState::Unknown && s.tofError.empty());
    assert(says(rowOf(rows(s, t0 + 20s), "TRIGGER"), "starting"));

    // The board still runs sketch 0.1.0: this is its heartbeat, verbatim from the
    // 2026-10-18 bench run. It knows no trigger or IMU, which is not "broken".
    hal::tof::applyLine(
        s,
        "$TOF,HB,471960987,state=RANGING,frames=1850,read_fail=0,timeouts=0,emit_overflow=0,last_"
        "error=none,i2c_tx=187171,i2c_retries=0,i2c_failures=0,i2c_last_fail_reg=0,i2c_last_fail_"
        "stage=0*12C0",
        t0 + 21s);
    r = rows(s, t0 + 21s);
    assert(says(rowOf(r, "TRIGGER"), "sketch does not read it"));
    assert(says(rowOf(r, "TOF"), "no frames (RANGING)"));
    std::puts("test_system_rows: OK");
}

void test_system_rows_of_a_frame() {
    using Level = shell::StatusRow::Level;
    hal::tof::FakeTofSource fake;
    fake.start();
    auto s = fake.snapshot();
    const auto now = s.frameArrived;
    // Central zones of the fake's wall and block; 62 of its 64 zones are valid.
    auto tof = shell::sensorRows(s, now)[0];
    assert(says(tof, "62/64") && says(tof, "5.0 Hz") && tof.level == Level::Good);
    assert(says(shell::sensorRows(s, now)[1], "does not answer"));  // no IMU on it

    // A live frame outranks an error the sketch has recovered from.
    s.lastError = "NO_ACK";
    assert(shell::sensorRows(s, now)[0].level == Level::Good);
    assert(says(shell::sensorRows(s, now + 2s)[0], "no frame for 2 s"));

    for (auto& z : s.frame->zones)
        z.status = 255;
    tof = shell::sensorRows(s, now)[0];
    assert(says(tof, "no valid centre") && says(tof, "0/64") && tof.level == Level::Warn);
    std::puts("test_system_rows_of_a_frame: OK");
}

void test_system_holds_the_stream_only_while_open() {
    auto display = std::make_shared<ShellDisplay>();
    renderer::Renderer r(display);
    shell::MinimalBoard board(display);
    filesystem::ProjectStore projects(nullptr);
    hal::tof::FakeTofSource tof;
    appfw::AppRegistry reg;
    shell::registerStandardApplets(
        reg, {{shell::ids::kSystem, [&] { return shell::makeSystemApplet(&tof); }}});
    {
        shell::Shell sh(reg, appfw::AppContext{board, r, projects, {}});
        sh.skipSplash();
        sh.frame(16ms);
        assert(!tof.running());
        sh.open(shell::ids::kSystem);
        sh.frame(16ms);
        assert(tof.running());
        // A press changes the picture: the screen is live.
        const auto before = display->frame_;
        tof.pressTrigger();
        sh.frame(16ms);
        assert(display->frame_ != before);
        sh.home();
        sh.frame(16ms);
        assert(!tof.running());
    }

    // Without a stream it still opens, and on the host default too.
    appfw::AppContext ctx{board, r, projects, {}};
    auto bare = shell::makeSystemApplet(nullptr);
    bare->onStart(ctx);
    bare->onFrame(ctx, 16ms);
    bare->onStop();

    // Closing it never stops a stream somebody else started.
    tof.start();
    {
        const auto unopened = shell::makeSystemApplet(&tof);
        unopened->onStop();
    }
    assert(tof.running());
    std::puts("test_system_stream_ownership: OK");
}

}  // namespace

void test_shell() {
    test_system_rows_follow_the_stream();
    test_system_rows_of_a_frame();
    test_system_holds_the_stream_only_while_open();
    test_carousel_snaps_and_taps();
    test_standard_applets();
    test_shell_flow();
}
