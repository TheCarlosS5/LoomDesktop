#pragma once

#include "ii_bar.h"
#include "lyrics.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/audio.h"
#include "loom/sys/image_decode.h"
#include "loom/sys/media.h"
#include "loom/sys/power.h"
#include "loom/sys/system_info.h"

#include <wrl/client.h>

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

/// Top-center Material 3 Expressive Hub dropdown beneath the bar.
/// Opens when clicking the clock, date, music or resource meters in the top bar.
/// Three expressive tabs: Dashboard (Bento), Media Studio, and Live Performance.
class TopHub final : public m3e::DCompWindow {
public:
    enum class Tab { Dashboard = 0, Media = 1, Performance = 2 };

    explicit TopHub(Services& services);

    bool Init(const m3e::ii::Colors& colors, bool dark);
    void Toggle(Tab tab);
    void Open(Tab tab);
    void Dismiss();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

    void SetColors(const m3e::ii::Colors& colors, bool dark);
    void SetMacOsMode(bool on);
    void SetClock24h(bool on);
    void SetMedia(const sys::MediaState& media);
    void SetResources(const sys::ResourceState& res);
    void SetAudio(const sys::AudioState& audio);
    void ReloadArt();

    std::function<void()> on_open_wallpapers;
    std::function<void()> on_open_settings;

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnWheel(float delta, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class HotId {
        None, Tab, Wallpapers, Settings, Prev, Play, Next, Mute, LyricsToggle,
        CalPrev, CalNext, CalToday, GoPerf, GoMedia, ArtPick, ArtClear
    };
    struct Hot {
        D2D1_RECT_F rect{};
        HotId id = HotId::None;
        int a = 0;
    };

    void Reposition();
    void SetTab(Tab tab);
    void LoadUserProfile();
    void LoadArt();
    void StartArtTimer();
    void PickArt();
    void ClearArt();
    void DrawArt(m3e::Painter& p, D2D1_RECT_F box);
    void RequestLyrics();
    const Hot* HitTest(float x, float y) const;
    [[nodiscard]] bool IsHover(HotId id, int a = 0) const { return hover_.id == id && hover_.a == a; }
    void AddHot(D2D1_RECT_F r, HotId id, int a = 0) { hots_.push_back({r, id, a}); }

    ID2D1Bitmap1* CoverBitmap(ID2D1DeviceContext5* ctx);
    ID2D1Bitmap1* BannerBitmap(ID2D1DeviceContext5* ctx);
    ID2D1Bitmap1* AvatarBitmap(ID2D1DeviceContext5* ctx);

    void DrawHeader(m3e::Painter& p, D2D1_RECT_F r);
    void DrawDashboard(m3e::Painter& p, D2D1_RECT_F r);
    void DrawMediaTab(m3e::Painter& p, D2D1_RECT_F r);
    void DrawPerformanceTab(m3e::Painter& p, D2D1_RECT_F r);
    void DrawWavyProgress(m3e::Painter& p, D2D1_RECT_F track, float fraction, float phase, const m3e::ColorRgba& played,
                          const m3e::ColorRgba& rest);

    Services& services_;
    m3e::ii::Colors colors_{};
    bool dark_ = true;
    bool macos_mode_ = false;
    bool clock_24h_ = true;
    bool open_ = false;
    Tab tab_ = Tab::Dashboard;
    int cal_offset_ = 0;

    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMove, 0.002f};
    m3e::SpringValue tab_pos_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};

    sys::MediaState media_{};
    sys::ResourceState resources_{};
    sys::AudioState audio_{};
    std::deque<float> cpu_hist_;
    std::deque<float> ram_hist_;

    // Profile info (loaded once on init)
    std::wstring user_name_;
    std::wstring user_login_;
    std::shared_ptr<sys::Animation> avatar_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> avatar_bmp_;
    uint64_t avatar_gen_ = 0;

    // Media cover & 10x10 soft-blurred banner
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> cover_bmp_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> banner_bmp_;
    const void* cover_key_ = nullptr;
    uint64_t cover_gen_ = 0;
    std::vector<uint8_t> banner_pixels_;

    // Customizable transparent GIF / image showcase for the Overview tab
    std::shared_ptr<sys::Animation> art_;
    std::vector<Microsoft::WRL::ComPtr<ID2D1Bitmap1>> art_bitmaps_;
    size_t art_frame_ = 0;
    uint64_t art_gen_ = 0;
    bool art_custom_ = false;
    bool picking_ = false;

    // Live lyrics for the Media tab (LRCLIB, cached per session)
    LyricsService lyrics_service_;
    bool lyrics_enabled_ = true;
    bool lyrics_loading_ = false;
    std::wstring lyrics_song_;
    std::shared_ptr<const Lyrics> lyrics_;
    m3e::SpringValue lyrics_scroll_{0.0f, m3e::springs::kDefaultSpatial, 0.25f};
    m3e::SpringValue lyric_hl_y_{0.0f, m3e::springs::kDefaultSpatial, 0.25f};
    m3e::SpringValue lyric_hl_alpha_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    std::vector<float> lyric_focus_;
    int last_lyric_active_ = -1;
    float media_phase_ = 0.0f;
    float lyrics_max_scroll_ = 0.0f;
    ULONGLONG lyrics_manual_until_ = 0;
    D2D1_RECT_F lyrics_box_{};
    D2D1_RECT_F vol_box_{};

    std::vector<Hot> hots_;
    Hot hover_{};
    Hot pressed_{};
};

} // namespace loom::shell
