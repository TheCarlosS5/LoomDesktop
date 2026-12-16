#pragma once

#include <dwrite_3.h>
#include <wrl/client.h>

#include <map>
#include <string>
#include <string_view>
#include <tuple>

namespace loom::m3e {

namespace fonts {
/// ii's default UI family (SIL OFL), loaded privately from assets/fonts.
inline constexpr wchar_t kMain[] = L"Google Sans Flex";
/// Icon font: each icon is drawn by writing its name, e.g. L"music_note" (ligatures).
inline constexpr wchar_t kIcons[] = L"Material Symbols Rounded";
/// Used when the bundled fonts are missing.
inline constexpr wchar_t kFallback[] = L"Segoe UI Variable Text";
} // namespace fonts

struct FontSpec {
    const wchar_t* family = fonts::kMain;
    float size = 15.0f;
    float weight = 400.0f;  // wght axis / DWRITE_FONT_WEIGHT
    float fill = -1.0f;     // Material Symbols FILL axis (0..1); < 0 leaves it unset
};

/// Process-wide DirectWrite text formats over a font collection made of the bundled
/// variable fonts plus every system font. UI thread only.
class TypeEngine {
public:
    static TypeEngine& Get();

    /// Loads every .ttf/.otf in `dir`. Safe to call once at startup; returns false if
    /// DirectWrite 1903+ is unavailable (the system collection is then used alone).
    bool LoadFontsFrom(const std::wstring& dir);
    [[nodiscard]] bool HasFamily(const wchar_t* family) const;
    /// A face of `family` from Loom's fonts or the system's, for glyph outlines. On variable fonts
    /// the weight (and width, when not 100) axes are set. Null when the family is missing.
    [[nodiscard]] Microsoft::WRL::ComPtr<IDWriteFontFace> FontFace(const wchar_t* family, float weight,
                                                                   float width_percent = 100.0f) const;

    /// Overrides the active UI font used whenever FontSpec asks for `fonts::kMain`.
    /// Clears cached text formats so every window repaints with the new family immediately.
    void SetMainFamily(std::wstring family);
    [[nodiscard]] const std::wstring& MainFamily() const noexcept { return main_family_; }

    /// Single-line text format (no wrap, vertically centered, ellipsis on overflow). Cached.
    IDWriteTextFormat* Format(const FontSpec& spec, DWRITE_TEXT_ALIGNMENT align);

    /// Lays out `text` in a box of max_width x height.
    Microsoft::WRL::ComPtr<IDWriteTextLayout> Layout(
        std::wstring_view text, const FontSpec& spec, float max_width, float height,
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);

    /// Multi-line layout wrapped at `width`, top-aligned, no trimming. Height is unbounded:
    /// read it from GetMetrics().
    Microsoft::WRL::ComPtr<IDWriteTextLayout> WrapLayout(
        std::wstring_view text, const FontSpec& spec, float width,
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);

    /// Wrapped layout showing at most `max_lines` whole lines; text beyond them ends in "…".
    /// `height` receives the height of the lines shown (never a half line).
    Microsoft::WRL::ComPtr<IDWriteTextLayout> ClampedLayout(
        std::wstring_view text, const FontSpec& spec, float width, int max_lines, float* height = nullptr,
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);

    /// Advance width of a single line of text.
    float MeasureWidth(std::wstring_view text, const FontSpec& spec);

private:
    TypeEngine() = default;
    const wchar_t* Resolve(const wchar_t* family) const;

    Microsoft::WRL::ComPtr<IDWriteFactory6> factory_;
    Microsoft::WRL::ComPtr<IDWriteFontCollection2> collection_;
    Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis_;
    bool has_main_ = false;
    bool has_icons_ = false;
    std::wstring main_family_;
    std::map<std::tuple<std::wstring, int, int, int, int>, Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats_;
};

} // namespace loom::m3e
