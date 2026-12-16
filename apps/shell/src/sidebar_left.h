#pragma once

#include "booru.h"
#include "gemini.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/text/rich_text.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/m3e/widgets/text_field.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

/// ii's left sidebar: "Intelligence" (Gemini chat) and "Anime" (booru browser) tabs.
/// Opens from the bar's left side, takes keyboard focus, closes on Escape or when focus
/// moves elsewhere. Ctrl+O widens it, Ctrl+PageUp/PageDown switch tabs.
class SidebarLeft final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    void Toggle();
    void Open();
    void Dismiss();
    /// Win+V: opens on the clipboard history in "paste" mode, as Windows' own: picking an entry
    /// (click, or its number 1-9) closes the panel and pastes it into the app that was in front.
    void ToggleClipboard();
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark) { macos_mode_ = on; dark_ = dark; if (IsVisible()) RequestFrame(); }
    /// Panel width in % of ii's 460 DIP (Loom settings).
    void SetWidthPercent(int percent);
    /// Custom tool tab order (comma-separated: "ai,images,notes,calc,clips,timer").
    void SetTabOrder(const std::string& order_csv);
    std::function<void(const std::string& order_csv)> on_tabs_changed;
    /// Reposition if open when the pinned dock's reserved band or width changes.
    void OnDockLayoutChanged();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnWheel(float delta, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    void OnChar(wchar_t ch) override;
    void OnTimer(UINT_PTR id) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class Tab { Ai = 0, Anime = 1, Notes = 2, Calc = 3, Clips = 4, Timer = 5 };
    static constexpr int kTabCount = 6;
    enum class HotId {
        None, Tab, TabEditToggle, TabMoveLeft, TabMoveRight, TabResetOrder,
        Send, Suggestion, ModelChip, ClearChip, CopyMessage, Image, NextPage, ToBottom, Field, NsfwChip, SiteChip, SetWallpaper,
        NoteCopy, NoteDelete, NoteClear,
        CalcCopy, CalcChip, CalcClear,
        ClipCopy, ClipDelete, ClipClear,
        TimerPreset, TimerToggle, TimerReset
    };
    struct Hot {
        D2D1_RECT_F rect;
        HotId id;
        int a = 0, b = 0;  // indices (tab, message, response/image)
    };
    struct Suggestion {
        std::wstring name;         // inserted text
        std::wstring label;
        std::wstring description;
    };
    struct Page {
        m3e::TextField field;
        m3e::SpringValue scroll{0.0f, m3e::springs::kFastSpatial, 0.3f};
        float content_h = 0.0f;
        float view_h = 0.0f;
        bool stick_bottom = true;
        int suggestion = 0;
        std::vector<Suggestion> suggestions;
    };

    struct AiMessage {
        enum class Role { User, Model, Interface } role = Role::User;
        std::wstring text;
        std::wstring model;
        bool pending = false;
        bool error = false;
        m3e::RichText rich;
    };

    struct BooruItem {
        BooruImage data;
        std::shared_ptr<sys::ImagePixels> pixels;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t generation = 0;
        bool failed = false;
        D2D1_RECT_F rect{};
    };
    struct BooruResponse {
        std::wstring provider;
        std::wstring provider_name;
        std::wstring tags;
        int page = 1;
        bool loading = true;
        std::wstring message;
        std::vector<BooruItem> images;
    };

    // geometry
    void Reposition();
    void ApplyHitRegion();
    [[nodiscard]] float PanelWidth() const;
    float base_width_ = 460.0f;
    int hit_right_px_ = 0;
    int hit_height_px_ = 0;
    [[nodiscard]] float ExtendedWidth() const { return base_width_ + 290.0f; }
    Page& Current() {
        switch (tab_) {
            case Tab::Ai: return ai_page_;
            case Tab::Anime: return anime_page_;
            case Tab::Notes: return notes_page_;
            case Tab::Calc: return calc_page_;
            case Tab::Clips: return clips_page_;
            default: return timer_page_;
        }
    }

    // input
    void Submit();
    void UpdateSuggestions();
    void AcceptSuggestion();
    void ScrollBy(Page& page, float delta);
    void ScrollToBottom(Page& page);
    const Hot* HitTest(float x, float y) const;

    // AI
    void LoadAiSettings();
    void SaveAiSettings() const;
    void AiCommand(const std::wstring& text);
    void AiSend(const std::wstring& text);
    void AiNote(std::wstring text);
    void RefreshModels(bool announce);
    [[nodiscard]] std::wstring ModelName(const std::wstring& id) const;

    // Anime
    void BooruCommand(const std::wstring& text);
    void BooruSearch(const std::wstring& tags, int page);
    void BooruNote(std::wstring text);
    void TrimBooru();

    // drawing
    void DrawToolbar(m3e::Painter& p, D2D1_RECT_F r);
    void DrawTabOrderEditor(m3e::Painter& p, D2D1_RECT_F r);
    void DrawAiPage(m3e::Painter& p, D2D1_RECT_F r);
    void DrawAnimePage(m3e::Painter& p, D2D1_RECT_F r);
    void DrawNotesPage(m3e::Painter& p, D2D1_RECT_F r);
    void DrawCalcPage(m3e::Painter& p, D2D1_RECT_F r);
    void DrawClipsPage(m3e::Painter& p, D2D1_RECT_F r);
    void DrawTimerPage(m3e::Painter& p, D2D1_RECT_F r);

    // tools helpers
    void LoadNotes();
    void SaveNotes() const;
    void CaptureClipboard();
    [[nodiscard]] int TimerRemainingMs() const;
    [[nodiscard]] std::string SerializeTabOrder() const;
    void EmitTabOrder();
    float DrawInput(m3e::Painter& p, D2D1_RECT_F area, Page& page, std::wstring_view placeholder, bool ai);
    void DrawPlaceholder(m3e::Painter& p, D2D1_RECT_F r, const wchar_t* icon, std::wstring_view title,
                         std::wstring_view description);
    void DrawStatusPill(m3e::Painter& p, float cx, float top, const std::vector<std::pair<std::wstring, std::wstring>>& items);
    ID2D1Bitmap1* BitmapFor(ID2D1DeviceContext5* ctx, BooruItem& item);
    void PushHotClip(D2D1_RECT_F r);
    void PopHotClip();
    void AddHot(D2D1_RECT_F r, HotId id, int a = 0, int b = 0);
    [[nodiscard]] bool IsHover(HotId id, int a = 0, int b = 0) const;

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    bool open_ = false;
    bool extended_ = false;
    Tab tab_ = Tab::Ai;
    std::vector<Tab> tab_order_{Tab::Ai, Tab::Anime, Tab::Notes, Tab::Calc, Tab::Clips, Tab::Timer};
    bool edit_tabs_ = false;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMove, 0.002f};
    m3e::SpringValue width_{460.0f, m3e::ii::motion::kElementMove, 0.3f};
    m3e::SpringValue tab_x_{0.0f, m3e::ii::motion::kElementMoveFast, 0.1f};
    m3e::SpringValue tab_w_{0.0f, m3e::ii::motion::kElementMoveFast, 0.1f};
    std::vector<Hot> hots_;
    std::vector<D2D1_RECT_F> hot_clips_;
    Hot hover_{};
    Hot pressed_{};
    bool selecting_ = false;
    D2D1_RECT_F field_rect_{};

    Page ai_page_;
    Page anime_page_;
    Page notes_page_;
    Page calc_page_;
    Page clips_page_;
    Page timer_page_;

    // Quick tools state
    std::vector<std::wstring> notes_;
    struct CalcEntry { std::wstring expr; std::wstring result; };
    std::vector<CalcEntry> calc_history_;
    std::vector<std::wstring> clips_;
    bool paste_mode_ = false;        // opened by Win+V
    bool paste_after_hide_ = false;  // Ctrl+V once the app in front has the focus back
    HWND paste_target_ = nullptr;    // the app in front when Win+V was pressed
    void PickClip(size_t index);
    bool clipboard_listening_ = false;
    int timer_total_ms_ = 25 * 60 * 1000;
    int timer_left_ms_ = 25 * 60 * 1000;
    bool timer_running_ = false;
    ULONGLONG timer_end_ = 0;

    // AI state
    std::vector<std::unique_ptr<AiMessage>> messages_;
    std::vector<GeminiClient::ModelInfo> models_;
    std::wstring model_;
    std::wstring system_prompt_;
    float temperature_ = 0.5f;
    int tokens_in_ = 0, tokens_out_ = 0;
    std::shared_ptr<sys::HttpCall> stream_;
    bool models_requested_ = false;

    // Anime state
    std::vector<std::unique_ptr<BooruResponse>> booru_;
    std::wstring provider_ = L"yandere";
    uint64_t booru_epoch_ = 0;
    bool nsfw_ = false;  // adult posts too (/nsfw); saved in booru-nsfw.txt
    void SetNsfw(bool on);
    /// How to get and save the current site's key.
    std::wstring KeyHelp(const BooruProvider& p) const;
};

} // namespace loom::shell
