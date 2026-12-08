#pragma once
// Easter egg (Settings → Extras, or /nieve in the search): snow falls over the desktop and
// heaps up on the top edges of the windows and along the bottom of the screen, as xsnow did
// on X11. Design ideas from RainProject (heaps that grow per column and slide, crystal flakes
// that spin, noise-driven drift); the code is Loom's own.

#include "loom/m3e/render/dcomp_window.h"

#include <functional>
#include <random>
#include <vector>

namespace loom::shell {

class Snowfall final : public m3e::DCompWindow {
public:
    bool Init();
    void SetEnabled(bool on);
    [[nodiscard]] bool Enabled() const { return enabled_; }
    /// A full-screen app is in front: stop until it leaves.
    void SetSuspended(bool suspended);
    /// Optional provider for Loom's Dock pill rect (screen px) so snow piles on it without
    /// turning the dock into a regular app window.
    std::function<RECT()> dock_ledge;

protected:
    void OnTimer(UINT_PTR id) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    struct Ledge {
        HWND hwnd;
        RECT rect;  // screen px
    };
    struct Flake {
        float x = 0, y = 0;    // screen px
        float vx = 0, vy = 0;  // px/s
        float size = 0;        // radius, px
        float angle = 0, spin = 0;
        bool crystal = false;
    };
    /// Snow heaped on a window's top edge (or the ground when hwnd is null): one height per column.
    struct Cap {
        HWND hwnd = nullptr;
        RECT rect{};
        std::vector<float> h;        // px above the edge
        std::vector<uint8_t> shown;  // column still in sight (no window over it)
    };

    void Apply();
    void Place();
    void Step(float dt);
    void RefreshLedges();
    void Spawn(Flake& f, bool anywhere);
    /// Whether screen point (x, y) shows window `index` (no window above it covers it).
    [[nodiscard]] bool Visible(size_t index, float x, float y) const;
    Cap& CapFor(const Ledge& ledge);
    void Deposit(Cap& cap, int col, float amount, float max_h);
    void Shake(Cap& cap, int from, int to);  // snow that loses its support falls again

    bool enabled_ = false;
    bool suspended_ = false;
    RECT screen_{};
    int ground_ = 0;  // work area bottom, px
    int col_w_ = 4;   // heap column width, px
    std::vector<Ledge> ledges_;  // z-order, front first
    float ledge_age_ = 1.0f;
    std::vector<Flake> falling_;
    std::vector<Cap> caps_;
    std::mt19937 rng_{12345};
    float time_ = 0.0f;
    ULONGLONG last_step_ = 0;
};

} // namespace loom::shell
