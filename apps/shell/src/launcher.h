#pragma once

#include "ii_bar.h"

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/m3e/widgets/text_field.h"
#include "loom/sys/app_catalog.h"

#include <map>
#include <string>
#include <vector>

namespace loom::shell {

/// ii's overview search ("Search, calculate or run") opened with Alt+Space (the Win key
/// stays with Start): apps from Windows' All-apps list, a calculator, run-a-command, web
/// search and a few "/" actions. ii prefixes: ">" apps, "=" math, "$" command, "?" web,
/// "/" actions.
class Launcher final : public m3e::DCompWindow {
public:
    explicit Launcher(IiBar& bar);
    ~Launcher() override;

    bool Init(const m3e::ii::Colors& colors);
    void Toggle();
    void Open();
    void Dismiss();
    void SetColors(const m3e::ii::Colors& colors);
    [[nodiscard]] bool HotkeyRegistered() const noexcept { return hotkey_; }
    /// Settings: register or release Alt+Space.
    void SetHotkeyEnabled(bool enabled);
    /// "/personalize": Loom's settings panel.
    std::function<void()> on_settings;

    /// "/todo" and other actions that belong to another panel.
    std::function<void()> on_right_sidebar;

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
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class Kind { App, Math, Command, Web, Action };
    struct Result {
        Kind kind = Kind::App;
        std::wstring name;    // big line
        std::wstring type;    // small line above ("App", "Math result"...)
        std::wstring verb;    // shown on the selected row ("Open", "Copy"...)
        std::wstring symbol;  // Material Symbol when there is no app icon
        std::wstring target;  // app id, text to copy, command, query, action key
    };
    struct IconSlot {
        std::shared_ptr<const sys::IconPixels> pixels;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t generation = 0;
        bool requested = false;
    };

    void Reposition();
    void UpdateResults();
    void Activate(size_t index);
    void RecordUse(const std::wstring& id);
    void LoadUsage();
    void SaveUsage() const;
    void EnsureIcon(const std::wstring& id);
    ID2D1Bitmap1* IconBitmap(ID2D1DeviceContext5* ctx, const std::wstring& id);
    void ScrollToSelection();
    [[nodiscard]] float ListHeight() const;
    [[nodiscard]] int RowAt(float x, float y) const;

    IiBar& bar_;
    sys::AppCatalog catalog_;
    std::vector<sys::CatalogApp> apps_;
    bool catalog_loading_ = false;
    ULONGLONG catalog_time_ = 0;
    std::map<std::wstring, int> usage_;
    std::map<std::wstring, IconSlot> icons_;

    m3e::ii::Colors colors_{};
    bool open_ = false;
    bool hotkey_ = false;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue width_{0.0f, m3e::ii::motion::kElementMove, 0.3f};
    m3e::SpringValue height_{0.0f, m3e::ii::motion::kElementMove, 0.3f};
    m3e::SpringValue scroll_{0.0f, m3e::springs::kFastSpatial, 0.3f};
    m3e::SpringValue highlight_y_{0.0f, m3e::ii::motion::kElementMoveFast, 0.3f};

    m3e::TextField field_;
    std::wstring query_;
    std::vector<Result> results_;
    size_t selected_ = 0;
    int hover_row_ = -1;
    int pressed_row_ = -1;
    bool pointer_moved_ = false;  // the selection follows the mouse only after it moves

    // Layout of the last frame (DIPs), for hit testing.
    D2D1_RECT_F content_{};
    D2D1_RECT_F field_rect_{};
    D2D1_RECT_F list_rect_{};
};

} // namespace loom::shell
