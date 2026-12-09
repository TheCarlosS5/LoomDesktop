#pragma once

#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"

#include <wrl/client.h>

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace loom::shell {

/// Native GPU window transition effects (Open, Minimize, Unminimize, Maximize, Restore)
/// rendered on a click-through DirectComposition overlay (0% CPU / 0 MB VRAM when idle).
/// Uses out-of-context SetWinEventHook (no DLL injection) + fast PrintWindow capture +
/// temporary LWA_ALPHA=0 cloaking with 2-frame seamless handoff so real windows never pop
/// in prematurely before the animation finishes.
class WindowFX final : public m3e::DCompWindow {
public:
    enum class Style { None, Genie, M3E, Hypr, Fade };

    WindowFX() = default;
    ~WindowFX() override;

    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark);
    void SetStyle(const std::string& id);
    void SetSuspended(bool suspended);
    void NoteForeground(HWND hwnd);

    /// Resolves the screen-pixel Dock icon rect for a window (used as target for Minimize/Unminimize).
    std::function<RECT(HWND)> dock_icon_rect;

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class AnimKind { Open, Minimize, Unminimize, Maximize, Restore };

    static constexpr UINT_PTR kSafetyTimer = 11;

    struct TrackedWin {
        RECT rect{};
        bool zoomed = false;
        bool minimized = false;
        ULONGLONG last_anim_at = 0;
    };

    struct HiddenWin {
        LONG_PTR orig_ex = 0;
        bool added_layered = false;
        BYTE orig_alpha = 255;
        ULONGLONG hidden_at = 0;
    };

    struct CapturedImage {
        int width = 0;
        int height = 0;
        std::vector<uint8_t> pixels;  // premultiplied BGRA
    };

    struct Anim {
        HWND hwnd = nullptr;
        AnimKind kind = AnimKind::Open;
        Style style = Style::Genie;
        D2D1_RECT_F from{};   // overlay DIPs
        D2D1_RECT_F to{};     // overlay DIPs
        RECT capture_px{};    // screen px for optional late recapture on Open
        float elapsed = 0.0f;
        float duration = 0.34f;
        bool cloaked = false;
        bool uncloaked = false;
        bool recaptured = false;
        int hold_frames = 0;  // keep final opaque frame 2 ticks after Uncloak so DWM swaps seamlessly
        CapturedImage image;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t generation = 0;
    };

    static void CALLBACK WinEventProc(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG id_object, LONG id_child,
                                      DWORD thread, DWORD time);
    void HandleWinEvent(DWORD event, HWND hwnd);
    void SeedExistingWindows();
    void InstallHooks();
    void RemoveHooks();
    void ApplySystemMinAnimate();
    void RestoreSystemMinAnimate();
    void RepositionOverlay();

    bool CloakWindow(HWND hwnd);
    void UncloakWindow(HWND hwnd);
    void UncloakAll();

    bool CaptureWindow(HWND hwnd, const RECT& rect_px, CapturedImage& out) const;
    ID2D1Bitmap1* EnsureBitmap(ID2D1DeviceContext5* ctx, Anim& a);
    D2D1_RECT_F ScreenToOverlayDip(const RECT& px) const;
    void StartAnim(HWND hwnd, AnimKind kind, const RECT& from_px, const RECT& to_px, const RECT& capture_px);

    void DrawGenie(m3e::Painter& p, Anim& a, ID2D1Bitmap1* bmp, float t, bool reverse);
    void DrawCardRect(m3e::Painter& p, ID2D1Bitmap1* bmp, D2D1_RECT_F r, float radius, float alpha, float glow,
                      bool shadow = true);

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    Style style_ = Style::Genie;
    bool suspended_ = false;
    bool hooks_installed_ = false;
    bool min_anim_saved_ = false;
    int orig_min_animate_ = 1;
    bool min_anim_disabled_ = false;

    RECT monitor_{};
    std::vector<HWINEVENTHOOK> hooks_;
    std::unordered_map<HWND, TrackedWin> tracked_;
    std::unordered_map<HWND, HiddenWin> hidden_;
    std::vector<Anim> anims_;
};

} // namespace loom::shell
