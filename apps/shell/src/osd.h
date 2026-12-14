#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/audio.h"
#include "loom/sys/network.h"
#include "loom/sys/radios.h"
#include "loom/sys/system_info.h"

#include <string>

namespace loom::shell {

/// Top-center M3E Dynamic-Island-style OSD & system status pill under the top bar.
/// Shows:
///  - Volume / brightness bar when adjusted from Loom (Expect* avoids doubling Windows' flyout).
///  - OEM-style hardware & system status banners: AC power plug/unplug, battery saver, Wi-Fi,
///    Bluetooth, Ethernet, Caps/Num/Scroll Lock (via Raw Input), speaker/mic mute, dark mode.
/// Drops smoothly out from beneath the top bar and retracts upward into it like an iOS banner.
class Osd final : public m3e::DCompWindow {
public:
    enum class Tone { Active, Muted, Alert };

    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark = true);

    /// Seeds initial hardware/system states at startup so no spurious pills appear on launch.
    void SeedState(const sys::BatteryState& battery, const sys::NetworkState& network, const sys::AudioState& audio);

    /// Loom is about to change volume/brightness: the next value update shows the progress pill.
    void ExpectVolume();
    void ExpectBrightness();
    void OnAudio(const sys::AudioState& audio);
    void OnBrightness(float value);

    /// Event-driven system state notifications (all ignore their initial baseline).
    void OnBattery(const sys::BatteryState& battery);
    void OnRadio(const sys::RadioState& radio);
    void OnNetwork(const sys::NetworkState& network);
    void OnDarkMode(bool dark);
    void OnGameMode(bool on);

    /// Displays an expressive retracting status pill beneath the top bar.
    void ShowStatus(const wchar_t* icon, const std::wstring& title, const std::wstring& badge, Tone tone, UINT timeout_ms = 1750);

    /// Registers/unregisters keyboard Raw Input (RIDEV_INPUTSINK) for lock-key OSD.
    /// Must be disabled while StartBlocker's WH_KEYBOARD_LL hook is active in the same process:
    /// Windows skips a foreground process's own WH_KEYBOARD_LL hook when it also registers keyboard Raw Input.
    void SetRawKeyboardWatch(bool enabled);

protected:
    void OnCreated() override;
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class Mode { Value, Status };

    void PresentValue(const wchar_t* icon, const std::wstring& name, float value);
    void OpenOrMorph(float target_width, UINT timeout_ms, bool pulse);
    void CheckLockKeys();
    void Reposition();

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    ULONGLONG expect_volume_until_ = 0;
    ULONGLONG expect_brightness_until_ = 0;
    ULONGLONG last_wifi_radio_at_ = 0;

    // Active pill payload
    Mode mode_ = Mode::Value;
    Tone tone_ = Tone::Active;
    const wchar_t* icon_ = L"volume_up";
    std::wstring title_;
    std::wstring badge_;

    // Motion
    m3e::SpringValue value_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue reveal_{0.0f, m3e::SpringSpec{440.0f, 0.76f}, 0.001f};
    m3e::SpringValue pill_w_{212.0f, m3e::SpringSpec{520.0f, 0.86f}, 0.25f};
    m3e::SpringValue bump_{0.0f, m3e::SpringSpec{620.0f, 0.62f}, 0.002f};
    bool shown_ = false;

    // Cached baselines (prevent false pills on startup)
    bool has_battery_ = false;
    sys::BatteryState last_battery_{};
    bool has_radio_ = false;
    sys::RadioState last_radio_{};
    bool has_network_ = false;
    sys::NetworkState last_network_{};
    bool has_audio_ = false;
    sys::AudioState last_audio_{};

    // Keyboard lock baselines (Caps / Num / Scroll)
    bool caps_on_ = false;
    bool num_on_ = false;
    bool scroll_on_ = false;
    bool raw_keyboard_registered_ = false;
};

} // namespace loom::shell
