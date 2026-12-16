#include "loom/m3e/text/type_engine.h"
#include "loom/m3e/render/gpu.h"
#include "loom/core/log.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

namespace loom::m3e {
namespace {

constexpr DWRITE_FONT_AXIS_TAG kAxisWeight = DWRITE_FONT_AXIS_TAG_WEIGHT;
constexpr DWRITE_FONT_AXIS_TAG kAxisOpticalSize = DWRITE_FONT_AXIS_TAG_OPTICAL_SIZE;
constexpr DWRITE_FONT_AXIS_TAG kAxisFill = DWRITE_MAKE_FONT_AXIS_TAG('F', 'I', 'L', 'L');

bool FamilyExists(IDWriteFontCollection2* collection, const wchar_t* family) {
    if (!collection) return false;
    UINT32 index = 0;
    BOOL exists = FALSE;
    return SUCCEEDED(collection->FindFamilyName(family, &index, &exists)) && exists;
}

} // namespace

TypeEngine& TypeEngine::Get() {
    static TypeEngine instance;
    return instance;
}

bool TypeEngine::LoadFontsFrom(const std::wstring& dir) {
    auto* base = GpuContext::Get().DWrite();
    if (!base || FAILED(base->QueryInterface(IID_PPV_ARGS(&factory_)))) {
        loom::core::LogWarn(L"IDWriteFactory6 unavailable; using system fonts only");
        return false;
    }

    Microsoft::WRL::ComPtr<IDWriteFontSetBuilder2> builder;
    if (FAILED(factory_->CreateFontSetBuilder(&builder))) return false;

    int loaded = 0;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const auto ext = entry.path().extension().wstring();
        if (_wcsicmp(ext.c_str(), L".ttf") != 0 && _wcsicmp(ext.c_str(), L".otf") != 0) continue;
        // AddFontFile registers the file's faces *and* its variable axes, so any
        // weight/FILL/opsz value can be requested, not only the named instances.
        if (SUCCEEDED(builder->AddFontFile(entry.path().c_str()))) {
            ++loaded;
        } else {
            loom::core::LogWarn(L"Could not load font " + entry.path().wstring());
        }
    }

    Microsoft::WRL::ComPtr<IDWriteFontSet1> system_set;
    if (SUCCEEDED(factory_->GetSystemFontSet(FALSE, &system_set))) {
        builder->AddFontSet(system_set.Get());
    }

    Microsoft::WRL::ComPtr<IDWriteFontSet> merged;
    Microsoft::WRL::ComPtr<IDWriteFontSet1> merged1;
    if (FAILED(builder->CreateFontSet(&merged)) || FAILED(merged.As(&merged1)) ||
        FAILED(factory_->CreateFontCollectionFromFontSet(
            merged1.Get(), DWRITE_FONT_FAMILY_MODEL_TYPOGRAPHIC, &collection_))) {
        loom::core::LogWarn(L"Private font collection creation failed");
        collection_.Reset();
        return false;
    }

    has_main_ = FamilyExists(collection_.Get(), fonts::kMain);
    has_icons_ = FamilyExists(collection_.Get(), fonts::kIcons);
    loom::core::LogInfo(L"Fonts loaded: " + std::to_wstring(loaded) +
                        L" file(s); Google Sans Flex=" + (has_main_ ? L"yes" : L"no") +
                        L", Material Symbols=" + (has_icons_ ? L"yes" : L"no"));
    formats_.clear();
    return has_main_ && has_icons_;
}

bool TypeEngine::HasFamily(const wchar_t* family) const {
    return FamilyExists(collection_.Get(), family);
}

Microsoft::WRL::ComPtr<IDWriteFontFace> TypeEngine::FontFace(const wchar_t* family, float weight, float width_percent) const {
    Microsoft::WRL::ComPtr<IDWriteFontFace> face;
    if (!collection_ || !HasFamily(family)) return face;
    DWRITE_FONT_AXIS_VALUE axes[2] = {{kAxisWeight, weight}, {DWRITE_FONT_AXIS_TAG_WIDTH, width_percent}};
    const UINT32 count = width_percent == 100.0f ? 1u : 2u;
    Microsoft::WRL::ComPtr<IDWriteFontList2> list;
    if (FAILED(collection_->GetMatchingFonts(family, axes, count, &list)) || list->GetFontCount() == 0) return face;
    // The reference carries the requested axis values, so a variable font gives that instance.
    Microsoft::WRL::ComPtr<IDWriteFontFaceReference> ref;
    Microsoft::WRL::ComPtr<IDWriteFontFace3> face3;
    if (FAILED(list->GetFontFaceReference(0, &ref)) || FAILED(ref->CreateFontFace(&face3))) return face;
    face3.As(&face);
    return face;
}

void TypeEngine::SetMainFamily(std::wstring family) {
    if (family == main_family_) return;
    main_family_ = std::move(family);
    formats_.clear();
    ellipsis_.Reset();
}

const wchar_t* TypeEngine::Resolve(const wchar_t* family) const {
    if (family == fonts::kMain || wcscmp(family, fonts::kMain) == 0) {
        if (!main_family_.empty() && HasFamily(main_family_.c_str())) return main_family_.c_str();
        return has_main_ ? fonts::kMain : fonts::kFallback;
    }
    if (!HasFamily(family) && wcscmp(family, fonts::kIcons) != 0) {
        return has_main_ ? fonts::kMain : fonts::kFallback;
    }
    return family;
}

IDWriteTextFormat* TypeEngine::Format(const FontSpec& spec, DWRITE_TEXT_ALIGNMENT align) {
    const wchar_t* family = Resolve(spec.family);
    const auto key = std::make_tuple(
        std::wstring(family),
        static_cast<int>(std::lround(spec.size * 100.0f)),
        static_cast<int>(std::lround(spec.weight)),
        static_cast<int>(std::lround(spec.fill * 100.0f)),
        static_cast<int>(align));
    if (auto it = formats_.find(key); it != formats_.end()) return it->second.Get();

    Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    if (factory_ && collection_) {
        std::vector<DWRITE_FONT_AXIS_VALUE> axes;
        axes.push_back({kAxisWeight, spec.weight});
        if (wcscmp(family, fonts::kIcons) == 0) {
            // Material Symbols' optical size axis spans 20..48: match the drawn size.
            axes.push_back({kAxisOpticalSize, std::clamp(spec.size, 20.0f, 48.0f)});
            axes.push_back({kAxisFill, spec.fill < 0.0f ? 0.0f : spec.fill});
        } else if (spec.fill >= 0.0f) {
            axes.push_back({kAxisFill, spec.fill});
        }
        Microsoft::WRL::ComPtr<IDWriteTextFormat3> format3;
        if (SUCCEEDED(factory_->CreateTextFormat(
                family, collection_.Get(), axes.data(), static_cast<UINT32>(axes.size()),
                spec.size, L"", &format3))) {
            format = format3;
        }
    }
    if (!format) {
        auto* base = GpuContext::Get().DWrite();
        if (!base || FAILED(base->CreateTextFormat(
                family, nullptr, static_cast<DWRITE_FONT_WEIGHT>(std::lround(spec.weight)),
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, spec.size, L"", &format))) {
            return nullptr;
        }
    }

    format->SetTextAlignment(align);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    if (!ellipsis_) {
        GpuContext::Get().DWrite()->CreateEllipsisTrimmingSign(format.Get(), &ellipsis_);
    }
    DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    format->SetTrimming(&trimming, ellipsis_.Get());

    auto* raw = format.Get();
    formats_.emplace(key, std::move(format));
    return raw;
}

Microsoft::WRL::ComPtr<IDWriteTextLayout> TypeEngine::Layout(
    std::wstring_view text, const FontSpec& spec, float max_width, float height, DWRITE_TEXT_ALIGNMENT align) {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    auto* format = Format(spec, align);
    auto* dwrite = GpuContext::Get().DWrite();
    if (!format || !dwrite) return layout;
    dwrite->CreateTextLayout(
        text.data(), static_cast<UINT32>(text.size()), format,
        std::max(0.0f, max_width), std::max(0.0f, height), &layout);
    return layout;
}

Microsoft::WRL::ComPtr<IDWriteTextLayout> TypeEngine::WrapLayout(
    std::wstring_view text, const FontSpec& spec, float width, DWRITE_TEXT_ALIGNMENT align) {
    auto layout = Layout(text, spec, width, 100000.0f, align);
    if (!layout) return layout;
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_EMERGENCY_BREAK);
    layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    DWRITE_TRIMMING none{DWRITE_TRIMMING_GRANULARITY_NONE, 0, 0};
    layout->SetTrimming(&none, nullptr);
    return layout;
}

Microsoft::WRL::ComPtr<IDWriteTextLayout> TypeEngine::ClampedLayout(
    std::wstring_view text, const FontSpec& spec, float width, int max_lines, float* height, DWRITE_TEXT_ALIGNMENT align) {
    auto layout = WrapLayout(text, spec, width, align);
    if (height) *height = 0.0f;
    if (!layout) return layout;
    UINT32 count = 0;
    layout->GetLineMetrics(nullptr, 0, &count);
    std::vector<DWRITE_LINE_METRICS> lines(count);
    if (count == 0 || FAILED(layout->GetLineMetrics(lines.data(), count, &count))) return layout;
    const UINT32 shown = std::min<UINT32>(count, static_cast<UINT32>(std::max(1, max_lines)));
    float h = 0.0f;
    for (UINT32 i = 0; i < shown; ++i) h += lines[i].height;
    if (height) *height = h;
    if (shown < count) {
        // Cut after the last whole line and end it with an ellipsis.
        layout->SetMaxHeight(h + 0.5f);
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        Microsoft::WRL::ComPtr<IDWriteInlineObject> sign;
        if (factory_) factory_->CreateEllipsisTrimmingSign(layout.Get(), &sign);
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_WORD, 0, 0};
        layout->SetTrimming(&trim, sign.Get());
    }
    return layout;
}

float TypeEngine::MeasureWidth(std::wstring_view text, const FontSpec& spec) {
    auto layout = Layout(text, spec, 100000.0f, spec.size * 2.0f);
    if (!layout) return 0.0f;
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    return metrics.widthIncludingTrailingWhitespace;
}

} // namespace loom::m3e
