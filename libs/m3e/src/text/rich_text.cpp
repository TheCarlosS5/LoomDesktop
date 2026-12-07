#include "loom/m3e/text/rich_text.h"

#include <algorithm>
#include <cwctype>

namespace loom::m3e {

namespace {

constexpr wchar_t kMono[] = L"Cascadia Mono";
constexpr wchar_t kMonoFallback[] = L"Consolas";

std::wstring_view TrimLeft(std::wstring_view s) {
    size_t i = 0;
    while (i < s.size() && (s[i] == L' ' || s[i] == L'\t')) ++i;
    return s.substr(i);
}

/// Strips inline markers from `in`, recording styled ranges in the output text.
template <typename SpanT>
std::wstring ParseInline(std::wstring_view in, std::vector<SpanT>& spans) {
    std::wstring out;
    out.reserve(in.size());
    size_t bold_start = SIZE_MAX, italic_start = SIZE_MAX;
    wchar_t italic_char = 0;
    for (size_t i = 0; i < in.size(); ++i) {
        const wchar_t c = in[i];
        if (c == L'\\' && i + 1 < in.size() && std::wcschr(L"\\`*_[]()#>-", in[i + 1])) {
            out += in[++i];
            continue;
        }
        if (c == L'`') {
            const size_t end = in.find(L'`', i + 1);
            if (end != std::wstring_view::npos) {
                const auto start = static_cast<UINT32>(out.size());
                out.append(in.substr(i + 1, end - i - 1));
                spans.push_back({start, static_cast<UINT32>(end - i - 1), SpanT::Code});
                i = end;
                continue;
            }
        }
        if ((c == L'*' || c == L'_') && i + 1 < in.size() && in[i + 1] == c) {
            if (bold_start == SIZE_MAX) {
                bold_start = out.size();
            } else {
                spans.push_back({static_cast<UINT32>(bold_start), static_cast<UINT32>(out.size() - bold_start), SpanT::Bold});
                bold_start = SIZE_MAX;
            }
            ++i;
            continue;
        }
        if (c == L'*' || (c == L'_' && (i == 0 || !std::iswalnum(in[i - 1])))) {
            const bool closes = italic_start != SIZE_MAX && italic_char == c;
            const bool opens = !closes && i + 1 < in.size() && in[i + 1] != L' ' &&
                               in.find(c, i + 1) != std::wstring_view::npos;
            if (closes) {
                spans.push_back({static_cast<UINT32>(italic_start), static_cast<UINT32>(out.size() - italic_start), SpanT::Italic});
                italic_start = SIZE_MAX;
                continue;
            }
            if (opens) {
                italic_start = out.size();
                italic_char = c;
                continue;
            }
        }
        if (c == L'[') {
            const size_t close = in.find(L"](", i);
            const size_t paren = close == std::wstring_view::npos ? close : in.find(L')', close);
            if (close != std::wstring_view::npos && paren != std::wstring_view::npos && in.substr(i, close - i).find(L'\n') == std::wstring_view::npos) {
                out.append(in.substr(i + 1, close - i - 1));
                i = paren;
                continue;
            }
        }
        out += c;
    }
    return out;
}

} // namespace

void RichText::SetMarkdown(std::wstring_view md) {
    if (md == source_) return;
    source_.assign(md);
    blocks_.clear();
    width_ = -1.0f;

    Block para;
    auto flush = [&] {
        if (!para.text.empty()) {
            while (!para.text.empty() && para.text.back() == L'\n') para.text.pop_back();
            std::wstring raw = std::move(para.text);
            para.text = ParseInline(raw, para.spans);
            blocks_.push_back(std::move(para));
        }
        para = Block{};
    };

    size_t pos = 0;
    while (pos <= source_.size()) {
        size_t end = source_.find(L'\n', pos);
        if (end == std::wstring::npos) end = source_.size();
        std::wstring_view line(source_.data() + pos, end - pos);
        if (!line.empty() && line.back() == L'\r') line.remove_suffix(1);
        const std::wstring_view t = TrimLeft(line);
        const size_t indent = line.size() - t.size();

        if (t.rfind(L"```", 0) == 0) {
            flush();
            Block code;
            code.kind = Kind::Code;
            code.lang = std::wstring(t.substr(3));
            pos = end + 1;
            // Until the closing fence (or the end, while a reply is still streaming).
            while (pos <= source_.size()) {
                size_t e = source_.find(L'\n', pos);
                if (e == std::wstring::npos) e = source_.size();
                std::wstring_view l(source_.data() + pos, e - pos);
                if (!l.empty() && l.back() == L'\r') l.remove_suffix(1);
                pos = e + 1;
                if (TrimLeft(l).rfind(L"```", 0) == 0) break;
                if (!code.text.empty()) code.text += L'\n';
                code.text.append(l);
            }
            blocks_.push_back(std::move(code));
            continue;
        }

        if (t.empty()) {
            flush();
        } else if (t[0] == L'#') {
            flush();
            size_t level = 0;
            while (level < t.size() && t[level] == L'#') ++level;
            Block h;
            h.kind = Kind::Heading;
            h.level = static_cast<int>(std::min<size_t>(level, 4));
            h.text = ParseInline(TrimLeft(t.substr(level)), h.spans);
            blocks_.push_back(std::move(h));
        } else if ((t[0] == L'-' || t[0] == L'*' || t[0] == L'+') && t.size() > 1 && t[1] == L' ') {
            flush();
            Block li;
            li.kind = Kind::ListItem;
            li.level = static_cast<int>(indent / 2);
            li.marker = li.level == 0 ? L"•" : L"◦";
            li.text = ParseInline(t.substr(2), li.spans);
            blocks_.push_back(std::move(li));
        } else if (std::iswdigit(t[0])) {
            size_t d = 0;
            while (d < t.size() && std::iswdigit(t[d])) ++d;
            if (d < t.size() - 1 && (t[d] == L'.' || t[d] == L')') && t[d + 1] == L' ') {
                flush();
                Block li;
                li.kind = Kind::ListItem;
                li.level = static_cast<int>(indent / 2);
                li.marker = std::wstring(t.substr(0, d + 1));
                li.text = ParseInline(t.substr(d + 2), li.spans);
                blocks_.push_back(std::move(li));
            } else {
                para.text.append(line).append(L"\n");
            }
        } else if (t[0] == L'>') {
            flush();
            Block q;
            q.kind = Kind::Quote;
            q.text = ParseInline(TrimLeft(t.substr(1)), q.spans);
            blocks_.push_back(std::move(q));
        } else {
            para.text.append(line).append(L"\n");
        }
        if (end >= source_.size()) break;
        pos = end + 1;
    }
    flush();
}

float RichText::Layout(float width, float base_size) {
    if (width == width_ && base_size == size_) return height_;
    width_ = width;
    size_ = base_size;
    auto& engine = TypeEngine::Get();
    const wchar_t* mono = engine.HasFamily(kMono) ? kMono : kMonoFallback;
    const float gap = base_size * 0.55f;
    float y = 0.0f;
    for (size_t i = 0; i < blocks_.size(); ++i) {
        Block& b = blocks_[i];
        float x = 0.0f, w = width;
        FontSpec font{fonts::kMain, base_size, 400.0f, -1.0f};
        float pad = 0.0f;
        switch (b.kind) {
            case Kind::Heading:
                font.size = base_size * (b.level <= 1 ? 1.35f : b.level == 2 ? 1.2f : 1.08f);
                font.weight = 650.0f;
                break;
            case Kind::ListItem:
                x = 14.0f + b.level * 14.0f;
                w = width - x;
                break;
            case Kind::Quote:
                x = 12.0f;
                w = width - x;
                break;
            case Kind::Code:
                font.family = mono;
                font.size = base_size * 0.9f;
                pad = 10.0f;
                break;
            case Kind::Paragraph:
                break;
        }
        b.layout = engine.WrapLayout(b.text, font, std::max(1.0f, w - 2 * pad));
        if (!b.layout) continue;
        for (const Span& s : b.spans) {
            const DWRITE_TEXT_RANGE r{s.start, s.length};
            if (s.style == Span::Bold) b.layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, r);
            else if (s.style == Span::Italic) b.layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, r);
            else b.layout->SetFontFamilyName(mono, r);
        }
        DWRITE_TEXT_METRICS m{};
        b.layout->GetMetrics(&m);
        if (i > 0) y += (b.kind == Kind::ListItem && blocks_[i - 1].kind == Kind::ListItem) ? base_size * 0.2f : gap;
        b.x = x;
        b.y = y;
        b.w = w;
        b.h = m.height + 2 * pad;
        y += b.h;
    }
    height_ = y;
    return height_;
}

void RichText::Draw(Painter& p, float x, float y, const RichTextColors& c) const {
    for (const Block& b : blocks_) {
        if (!b.layout) continue;
        const float bx = x + b.x, by = y + b.y;
        switch (b.kind) {
            case Kind::Code:
                p.FillRoundRect(D2D1::RectF(bx, by, bx + b.w, by + b.h), 8.0f, c.code_bg);
                p.DrawLayout(b.layout.Get(), bx + 10.0f, by + 10.0f, c.code_text);
                break;
            case Kind::ListItem:
                p.Text(b.marker, D2D1::RectF(bx - 14.0f, by, bx - 2.0f, by + size_ * 1.35f), c.subtext,
                       FontSpec{fonts::kMain, size_, 500.0f, -1.0f}, DWRITE_TEXT_ALIGNMENT_TRAILING);
                p.DrawLayout(b.layout.Get(), bx, by, c.text);
                break;
            case Kind::Quote:
                p.FillRoundRect(D2D1::RectF(bx - 12.0f, by, bx - 9.0f, by + b.h), 2.0f, c.subtext);
                p.DrawLayout(b.layout.Get(), bx, by, c.subtext);
                break;
            default:
                p.DrawLayout(b.layout.Get(), bx, by, c.text);
        }
    }
}

std::wstring RichText::CodeAt(float x, float y) const {
    for (const Block& b : blocks_) {
        if (b.kind == Kind::Code && x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h) return b.text;
    }
    return {};
}

} // namespace loom::m3e
