#include "loom/m3e/widgets/text_field.h"

#include <algorithm>
#include <cwctype>
#include <vector>

namespace loom::m3e {

namespace {
bool KeyDown(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }
bool IsWordChar(wchar_t c) { return std::iswalnum(c) || c == L'_'; }
} // namespace

std::wstring ClipboardText(HWND owner) {
    std::wstring out;
    if (!OpenClipboard(owner)) return out;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* text = static_cast<const wchar_t*>(GlobalLock(data))) {
            out = text;
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return out;
}

void SetClipboardText(std::wstring_view text, HWND owner) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (auto* dst = static_cast<wchar_t*>(GlobalLock(mem))) {
            std::copy(text.begin(), text.end(), dst);
            dst[text.size()] = L'\0';
            GlobalUnlock(mem);
            if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
}

void TextField::SetText(std::wstring text) {
    text_ = std::move(text);
    caret_ = anchor_ = text_.size();
    layout_.Reset();
}

void TextField::SelectAll() {
    anchor_ = 0;
    caret_ = text_.size();
}

size_t TextField::PrevChar(size_t pos) const {
    if (pos == 0) return 0;
    --pos;
    if (pos > 0 && IS_LOW_SURROGATE(text_[pos]) && IS_HIGH_SURROGATE(text_[pos - 1])) --pos;
    return pos;
}

size_t TextField::NextChar(size_t pos) const {
    if (pos >= text_.size()) return text_.size();
    ++pos;
    if (pos < text_.size() && IS_LOW_SURROGATE(text_[pos]) && IS_HIGH_SURROGATE(text_[pos - 1])) ++pos;
    return pos;
}

size_t TextField::WordLeft(size_t pos) const {
    while (pos > 0 && !IsWordChar(text_[pos - 1])) --pos;
    while (pos > 0 && IsWordChar(text_[pos - 1])) --pos;
    return pos;
}

size_t TextField::WordRight(size_t pos) const {
    while (pos < text_.size() && !IsWordChar(text_[pos])) ++pos;
    while (pos < text_.size() && IsWordChar(text_[pos])) ++pos;
    return pos;
}

void TextField::EraseSelection() {
    if (!HasSelection()) return;
    const size_t start = SelStart();
    text_.erase(start, SelEnd() - start);
    caret_ = anchor_ = start;
    layout_.Reset();
}

void TextField::Insert(std::wstring_view s) {
    EraseSelection();
    std::wstring clean;
    clean.reserve(s.size());
    for (wchar_t c : s) {
        if (c == L'\r') continue;  // CRLF from the clipboard
        if (c == L'\t') c = L' ';
        if (c < 0x20 && c != L'\n') continue;
        clean += c;
    }
    text_.insert(caret_, clean);
    caret_ += clean.size();
    anchor_ = caret_;
    layout_.Reset();
}

void TextField::MoveCaret(size_t pos, bool extend) {
    caret_ = std::min(pos, text_.size());
    if (!extend) anchor_ = caret_;
}

TextField::Action TextField::OnChar(wchar_t ch) {
    const bool ctrl = KeyDown(VK_CONTROL);
    switch (ch) {
        case 1:  // Ctrl+A
            SelectAll();
            return Action::CaretMoved;
        case 3:  // Ctrl+C
            if (masked_) return Action::None;  // a password is never copied out
            if (HasSelection()) SetClipboardText(std::wstring_view(text_).substr(SelStart(), SelEnd() - SelStart()));
            return Action::None;
        case 24:  // Ctrl+X
            if (!HasSelection() || masked_) return Action::None;
            SetClipboardText(std::wstring_view(text_).substr(SelStart(), SelEnd() - SelStart()));
            EraseSelection();
            return Action::Changed;
        case 22:  // Ctrl+V
            Insert(ClipboardText());
            return Action::Changed;
        case 27:
            return Action::Escape;
        case L'\t':
            return Action::Tab;
        case L'\r':
        case L'\n':
            if (KeyDown(VK_SHIFT)) {
                Insert(L"\n");
                return Action::Changed;
            }
            return Action::Submit;
        case 8:  // Backspace
        case 127: {  // Ctrl+Backspace
            if (HasSelection()) {
                EraseSelection();
                return Action::Changed;
            }
            if (caret_ == 0) return Action::None;
            const size_t from = (ch == 127 || ctrl) ? WordLeft(caret_) : PrevChar(caret_);
            text_.erase(from, caret_ - from);
            caret_ = anchor_ = from;
            layout_.Reset();
            return Action::Changed;
        }
        default:
            if (ch < 0x20) return Action::None;
            Insert(std::wstring_view(&ch, 1));
            return Action::Changed;
    }
}

TextField::Action TextField::OnKeyDown(UINT vk) {
    const bool shift = KeyDown(VK_SHIFT);
    const bool ctrl = KeyDown(VK_CONTROL);
    switch (vk) {
        case VK_LEFT:
            if (HasSelection() && !shift) MoveCaret(SelStart(), false);
            else MoveCaret(ctrl ? WordLeft(caret_) : PrevChar(caret_), shift);
            return Action::CaretMoved;
        case VK_RIGHT:
            if (HasSelection() && !shift) MoveCaret(SelEnd(), false);
            else MoveCaret(ctrl ? WordRight(caret_) : NextChar(caret_), shift);
            return Action::CaretMoved;
        case VK_HOME: {
            size_t line = text_.rfind(L'\n', caret_ ? caret_ - 1 : 0);
            line = (line == std::wstring::npos || caret_ == 0) ? 0 : line + 1;
            MoveCaret(ctrl ? 0 : line, shift);
            return Action::CaretMoved;
        }
        case VK_END: {
            const size_t line = text_.find(L'\n', caret_);
            MoveCaret(ctrl || line == std::wstring::npos ? text_.size() : line, shift);
            return Action::CaretMoved;
        }
        case VK_UP:
            return VerticalMove(-1, shift) ? Action::CaretMoved : Action::Up;
        case VK_DOWN:
            return VerticalMove(1, shift) ? Action::CaretMoved : Action::Down;
        case VK_DELETE:
            if (HasSelection()) {
                EraseSelection();
            } else if (caret_ < text_.size()) {
                const size_t to = ctrl ? WordRight(caret_) : NextChar(caret_);
                text_.erase(caret_, to - caret_);
                layout_.Reset();
            } else {
                return Action::None;
            }
            return Action::Changed;
        default:
            return Action::None;
    }
}

IDWriteTextLayout* TextField::EnsureLayout(float width) {
    if (!layout_ || width != layout_width_) {
        // A trailing newline needs a glyph to give the empty last line its height.
        // Masked: one bullet per UTF-16 unit, so caret positions map 1:1 onto the text.
        const std::wstring shown = masked_ ? std::wstring(text_.size(), L'•') : text_;
        layout_ = TypeEngine::Get().WrapLayout(shown + L"​", font_, std::max(1.0f, width));
        layout_width_ = width;
    }
    return layout_.Get();
}

float TextField::Measure(float width) {
    IDWriteTextLayout* layout = EnsureLayout(width);
    if (!layout) return font_.size * 1.4f;
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return std::max(m.height, font_.size * 1.3f);
}

size_t TextField::HitTest(float x, float y) {
    IDWriteTextLayout* layout = EnsureLayout(box_.right - box_.left);
    if (!layout) return caret_;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    layout->HitTestPoint(x - box_.left, y - box_.top + scroll_, &trailing, &inside, &m);
    return std::min<size_t>(m.textPosition + (trailing ? m.length : 0), text_.size());
}

bool TextField::VerticalMove(int dir, bool extend) {
    IDWriteTextLayout* layout = EnsureLayout(box_.right - box_.left);
    if (!layout) return false;
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    layout->HitTestTextPosition(static_cast<UINT32>(caret_), FALSE, &x, &y, &m);
    const float target = dir < 0 ? y - m.height * 0.5f : y + m.height * 1.5f;
    DWRITE_TEXT_METRICS tm{};
    layout->GetMetrics(&tm);
    if (target < 0 || target > tm.height) return false;  // first/last line: let the owner use it
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS hm{};
    layout->HitTestPoint(x, target, &trailing, &inside, &hm);
    MoveCaret(std::min<size_t>(hm.textPosition + (trailing ? hm.length : 0), text_.size()), extend);
    return true;
}

void TextField::OnPointerDown(float x, float y) {
    MoveCaret(HitTest(x, y), KeyDown(VK_SHIFT));
}

void TextField::OnPointerDrag(float x, float y) {
    MoveCaret(HitTest(x, y), true);
}

void TextField::Render(Painter& p, D2D1_RECT_F box, const ColorRgba& text_color, const ColorRgba& placeholder_color,
                       const ColorRgba& selection_color, const ColorRgba& caret_color, std::wstring_view placeholder,
                       bool focused) {
    box_ = box;
    const float width = box.right - box.left;
    p.Ctx()->PushAxisAlignedClip(box, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (text_.empty()) {
        auto ph = TypeEngine::Get().WrapLayout(placeholder, font_, width);
        p.DrawLayout(ph.Get(), box.left, box.top, placeholder_color);
    }
    IDWriteTextLayout* layout = EnsureLayout(width);
    if (layout) {
        // Keep the caret inside the visible box.
        float cx = 0, cy = 0;
        DWRITE_HIT_TEST_METRICS cm{};
        layout->HitTestTextPosition(static_cast<UINT32>(caret_), FALSE, &cx, &cy, &cm);
        const float visible = box.bottom - box.top;
        if (cy - scroll_ < 0) scroll_ = cy;
        if (cy + cm.height - scroll_ > visible) scroll_ = cy + cm.height - visible;
        DWRITE_TEXT_METRICS tm{};
        layout->GetMetrics(&tm);
        scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, tm.height - visible));
        const float ox = box.left, oy = box.top - scroll_;

        if (HasSelection()) {
            UINT32 count = 0;
            layout->HitTestTextRange(static_cast<UINT32>(SelStart()), static_cast<UINT32>(SelEnd() - SelStart()), ox, oy,
                                     nullptr, 0, &count);
            std::vector<DWRITE_HIT_TEST_METRICS> ranges(count);
            if (count && SUCCEEDED(layout->HitTestTextRange(static_cast<UINT32>(SelStart()),
                                                            static_cast<UINT32>(SelEnd() - SelStart()), ox, oy,
                                                            ranges.data(), count, &count))) {
                for (const auto& r : ranges) {
                    p.FillRect(D2D1::RectF(r.left, r.top, r.left + std::max(r.width, 3.0f), r.top + r.height), selection_color);
                }
            }
        }
        if (!text_.empty()) p.DrawLayout(layout, ox, oy, text_color);
        if (focused) p.FillRect(D2D1::RectF(ox + cx, oy + cy, ox + cx + 1.5f, oy + cy + cm.height), caret_color);
    }
    p.Ctx()->PopAxisAlignedClip();
}

} // namespace loom::m3e
