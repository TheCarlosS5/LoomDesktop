#pragma once

#include "loom/m3e/render/painter.h"
#include "loom/m3e/text/type_engine.h"

#include <dwrite_3.h>
#include <wrl/client.h>

#include <string>
#include <vector>

namespace loom::m3e {

struct RichTextColors {
    ColorRgba text;
    ColorRgba subtext;      // list bullets, quote bars
    ColorRgba code_bg;      // fenced code blocks
    ColorRgba code_text;
};

/// The subset of Markdown chat models write (ii's MessageTextBlock/MessageCodeBlock):
/// paragraphs, # headings, - / 1. lists, > quotes, ``` fenced code, **bold**, *italic*,
/// `inline code`, [links](url) (shown as their text). Lays out with DirectWrite once per
/// text/width change.
class RichText {
public:
    void SetMarkdown(std::wstring_view markdown);
    [[nodiscard]] const std::wstring& Source() const noexcept { return source_; }
    /// Lays out for `width` and returns the height in DIPs.
    float Layout(float width, float base_size);
    void Draw(Painter& p, float x, float y, const RichTextColors& colors) const;

    /// Plain text (markers stripped) of the fenced code block under (x, y) relative to the
    /// origin passed to Draw, for copy buttons; empty if none.
    [[nodiscard]] std::wstring CodeAt(float x, float y) const;

private:
    enum class Kind { Paragraph, Heading, ListItem, Quote, Code };
    struct Span { UINT32 start, length; enum { Bold, Italic, Code } style; };
    struct Block {
        Kind kind = Kind::Paragraph;
        int level = 0;          // heading level, list depth
        std::wstring marker;    // list bullet/number
        std::wstring text;
        std::wstring lang;
        std::vector<Span> spans;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        float x = 0, y = 0, w = 0, h = 0;  // block box (code blocks include padding)
    };

    std::wstring source_;
    std::vector<Block> blocks_;
    float width_ = -1.0f;
    float size_ = 0.0f;
    float height_ = 0.0f;
};

} // namespace loom::m3e
