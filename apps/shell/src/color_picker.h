#pragma once
// Screen color picker (hyprpicker's idea): a magnifier follows the pointer over the whole screen;
// a click copies the color under it as #RRGGBB. Esc or a right click cancels.

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/tokens/ii_theme.h"

#include <cstdint>
#include <string>

namespace loom::shell {

class ColorPicker final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors) { colors_ = colors; }
    void SetMacOsMode(bool on, bool dark) { macos_mode_ = on; dark_ = dark; }
    void Start();

protected:
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    static constexpr int kGrid = 11;  // pixels sampled around the pointer
    void Sample();
    void Finish(bool copy);
    [[nodiscard]] std::wstring Hex() const;

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    bool active_ = false;
    bool copied_ = false;
    POINT cursor_{};
    RECT screen_{};
    uint32_t pixels_[kGrid * kGrid]{};  // 0x00RRGGBB
};

} // namespace loom::shell
