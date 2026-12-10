#pragma once

#include "ii_bar.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/audio.h"

#include <functional>
#include <memory>

namespace loom::shell {

class SidebarRight;

/// An invisible 1-pixel strip on a screen edge that reports the pointer touching it.
class EdgeStrip final : public m3e::DCompWindow {
public:
    std::function<void()> on_touch;

protected:
    void OnRender(ID2D1DeviceContext5*, float, float) override {}
    void OnPointerMove(float, float) override {
        if (on_touch) on_touch();
    }
};

/// Caelestia's edge OSD: touching the middle of the right screen edge slides in a tall volume
/// slider; the left edge, a brightness one. Drag or scroll them; a click on
/// a slider's icon mutes. Leaves when the pointer does.
class EdgeSliders final : public m3e::DCompWindow {
public:
    EdgeSliders(Services& services, SidebarRight& right);
    ~EdgeSliders() override;

    bool Init(const m3e::ii::Colors& colors, const sys::AudioState& audio);
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark) {
        if (macos_mode_ == on && dark_ == dark) return;
        macos_mode_ = on;
        dark_ = dark;
        if (IsVisible()) RequestFrame();
    }
    void SetAudio(const sys::AudioState& audio);
    void OnBrightness(float value);
    void SetEnabled(bool enabled);
    /// A full-screen app is in front: the edges belong to it.
    void SetSuspended(bool suspended);

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnWheel(float delta, float x, float y) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum Kind { kVolume = 0, kMic = 1, kBrightness = 2 };
    struct Row {
        Kind kind;
        D2D1_RECT_F track;
    };

    void Touch(int side);
    void Dismiss();
    void PlaceStrips();
    void Reposition();
    void UpdateStrips();
    std::vector<Kind> Kinds() const;
    float ValueOf(Kind kind) const;
    void Apply(Kind kind, float value);
    int RowAt(float x, float y) const;

    Services& services_;
    SidebarRight& right_;
    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    sys::AudioState audio_{};
    float brightness_ = 0.5f;
    EdgeStrip strips_[2];  // left, right
    bool strips_ok_ = false;
    bool enabled_ = true;
    bool suspended_ = false;

    int side_ = 1;  // 0 left, 1 right
    bool open_ = false;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    int outside_ticks_ = 0;

    std::vector<Row> rows_;
    int hover_ = -1;
    int drag_ = -1;
    bool drag_moved_ = false;
    bool press_on_icon_ = false;
    float press_y_ = 0.0f;
    float drag_value_ = 0.0f;
};

} // namespace loom::shell
