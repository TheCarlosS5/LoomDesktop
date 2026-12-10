#pragma once

#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/window_tracker.h"

#include <wrl/client.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace loom::shell {

/// Native GPU window transition effects (Open, Close, Minimize, Unminimize, Maximize, Restore)
/// rendered on a click-through DirectComposition overlay (0% CPU / 0 MB VRAM when idle).
/// Uses out-of-context SetWinEventHook (no DLL injection) + fast PrintWindow capture +
/// temporary LWA_ALPHA=0 cloaking with 2-frame seamless handoff + physical Dock icon bounce.
class WindowFX final : public m3e::DCompWindow {
public:
    enum class Style { None, Android, MacOs, M3E, Hypr };

    WindowFX() = default;
    ~WindowFX() override;

    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark);
    void SetStyle(const std::string& id);
    void SetSuspended(bool suspended);
    /// Which transitions play, and apps (.exe names, comma-separated) that never animate.
    void SetFilters(bool open_close, bool minimize, bool maximize, const std::wstring& exclude);
    void NoteForeground(HWND hwnd);

    /// Resolves the screen-pixel Dock icon rect for a window (used as target for Minimize/Unminimize/Open/Close).
    std::function<RECT(HWND)> dock_icon_rect;
    /// Resolves cached high-res app icon pixels for `hwnd` (used by Android app-morph crossfade).
    std::function<std::shared_ptr<const sys::IconPixels>(HWND)> dock_icon_pixels;
    /// Triggers a physical spring bounce on the Dock icon when a window arrives into or launches from it.
    std::function<void(HWND, int fallback_screen_x, float strength)> on_dock_bounce;

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class AnimKind { Open, Close, Minimize, Unminimize, Maximize, Restore };

    static constexpr UINT_PTR kSafetyTimer = 11;

    struct CapturedImage {
        int width = 0;
        int height = 0;
        std::vector<uint8_t> pixels;  // premultiplied BGRA
    };

    struct TrackedWin {
        RECT rect{};
        RECT last_dock_rect{};
        bool zoomed = false;
        bool minimized = false;
        ULONGLONG last_anim_at = 0;
        ULONGLONG last_snap_at = 0;
        ULONGLONG minimized_at = 0;
        CapturedImage snap;
        std::shared_ptr<const sys::IconPixels> icon;
        int excluded = -1;  // -1 unknown, 0 animate, 1 excluded by the user
    };

    struct HiddenWin {
        LONG_PTR orig_ex = 0;
        bool added_layered = false;
        BYTE orig_alpha = 255;
        ULONGLONG hidden_at = 0;
    };

    struct Anim {
        HWND hwnd = nullptr;
        AnimKind kind = AnimKind::Open;
        Style style = Style::Android;
        D2D1_RECT_F from{};       // overlay DIPs
        D2D1_RECT_F to{};         // overlay DIPs
        RECT capture_px{};        // screen px for optional late recapture on Open
        int dock_cx_px = -1;      // screen px center of target Dock icon (for bounce after Close)
        float elapsed = 0.0f;
        float duration = 0.34f;
        bool cloaked = false;
        bool uncloaked = false;
        bool recaptured = false;
        bool bounced = false;
        int hold_frames = 0;      // keep final opaque frame 2 ticks after Uncloak so DWM swaps seamlessly
        CapturedImage image;
        std::shared_ptr<const sys::IconPixels> icon;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> icon_bitmap;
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
    void RefreshCachedSnap(HWND hwnd, TrackedWin& tw);
    void PruneSnapCache();
    bool Excluded(HWND hwnd, TrackedWin* tw);
    void SaveGuard();

    bool CloakWindow(HWND hwnd);
    void UncloakWindow(HWND hwnd);
    void UncloakAll();

    bool CaptureWindow(HWND hwnd, const RECT& rect_px, CapturedImage& out, int max_side = 1080) const;
    ID2D1Bitmap1* EnsureBitmap(ID2D1DeviceContext5* ctx, Anim& a);
    ID2D1Bitmap1* EnsureIconBitmap(ID2D1DeviceContext5* ctx, Anim& a);
    D2D1_RECT_F ScreenToOverlayDip(const RECT& px) const;
    RECT ResolveDockRect(HWND hwnd, const TrackedWin* tw = nullptr) const;
    void StartAnim(HWND hwnd, AnimKind kind, const RECT& from_px, const RECT& to_px, const RECT& capture_px,
                   const CapturedImage* pre_captured = nullptr, std::shared_ptr<const sys::IconPixels> icon = nullptr,
                   int dock_cx_px = -1);

    void DrawMacOsGenie(m3e::Painter& p, Anim& a, ID2D1Bitmap1* bmp, float t, bool reverse);
    void DrawAndroidMorph(m3e::Painter& p, Anim& a, ID2D1Bitmap1* bmp, ID2D1Bitmap1* icon_bmp, float t, bool closing);
    void DrawCardRect(m3e::Painter& p, ID2D1Bitmap1* bmp, D2D1_RECT_F r, float radius, float alpha, float glow,
                      bool shadow = true, bool glass_rim = false);

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    Style style_ = Style::Android;
    bool suspended_ = false;
    bool hooks_installed_ = false;
    bool min_anim_saved_ = false;
    int orig_min_animate_ = 1;
    bool min_anim_disabled_ = false;
    bool fx_open_close_ = true;
    bool fx_minimize_ = true;
    bool fx_maximize_ = true;
    std::vector<std::wstring> exclude_;  // lower-case exe file names

    RECT monitor_{};
    std::vector<HWINEVENTHOOK> hooks_;
    std::unordered_map<HWND, TrackedWin> tracked_;
    std::unordered_map<HWND, HiddenWin> hidden_;
    std::vector<Anim> anims_;
};

} // namespace loom::shell
