#pragma once

#include "loom/m3e/render/painter.h"
#include "loom/m3e/text/type_engine.h"

#include <windows.h>
#include <dwrite_3.h>
#include <wrl/client.h>

#include <string>

namespace loom::m3e {

/// Multi-line, word-wrapped text input (ii's StyledTextArea): caret, selection, clipboard,
/// word jumps. Not a window: the owner forwards keyboard and pointer input in its own DIP
/// coordinates and draws it into a box. The caret does not blink, so an idle field costs
/// no frames.
class TextField {
public:
    enum class Action { None, Changed, CaretMoved, Submit, Escape, Up, Down, Tab };

    void SetFont(const FontSpec& font) { font_ = font; layout_.Reset(); }
    void SetText(std::wstring text);
    [[nodiscard]] const std::wstring& Text() const noexcept { return text_; }
    void SelectAll();
    /// Password entry: shows bullets and refuses copy/cut.
    void SetMasked(bool masked) { masked_ = masked; layout_.Reset(); }

    /// WM_CHAR (includes Ctrl+letter control codes, Backspace, Enter).
    Action OnChar(wchar_t ch);
    /// WM_KEYDOWN for navigation and Delete (Shift/Ctrl read from the keyboard state).
    Action OnKeyDown(UINT vk);
    /// Pointer in the owner's DIPs; Down starts a selection, Drag extends it.
    void OnPointerDown(float x, float y);
    void OnPointerDrag(float x, float y);

    /// Height of the wrapped text at `width` (at least one line).
    float Measure(float width);
    /// Draws the text (or `placeholder` when empty), selection and caret into `box`,
    /// scrolling vertically to keep the caret visible.
    void Render(Painter& p, D2D1_RECT_F box, const ColorRgba& text_color, const ColorRgba& placeholder_color,
                const ColorRgba& selection_color, const ColorRgba& caret_color, std::wstring_view placeholder, bool focused);

private:
    void Insert(std::wstring_view s);
    void EraseSelection();
    [[nodiscard]] bool HasSelection() const noexcept { return anchor_ != caret_; }
    [[nodiscard]] size_t SelStart() const noexcept { return std::min(anchor_, caret_); }
    [[nodiscard]] size_t SelEnd() const noexcept { return std::max(anchor_, caret_); }
    void MoveCaret(size_t pos, bool extend);
    [[nodiscard]] size_t WordLeft(size_t pos) const;
    [[nodiscard]] size_t WordRight(size_t pos) const;
    [[nodiscard]] size_t PrevChar(size_t pos) const;
    [[nodiscard]] size_t NextChar(size_t pos) const;
    IDWriteTextLayout* EnsureLayout(float width);
    size_t HitTest(float x, float y);
    bool VerticalMove(int dir, bool extend);

    std::wstring text_;
    size_t caret_ = 0;
    size_t anchor_ = 0;
    FontSpec font_{};
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout_;
    float layout_width_ = -1.0f;
    D2D1_RECT_F box_{};
    float scroll_ = 0.0f;
    bool masked_ = false;
};

/// Clipboard text helpers (UTF-16).
std::wstring ClipboardText(HWND owner = nullptr);
void SetClipboardText(std::wstring_view text, HWND owner = nullptr);

} // namespace loom::m3e
