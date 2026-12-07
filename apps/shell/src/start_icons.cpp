#include "start_icons.h"

namespace loom::shell {
namespace {

#include "start_icon_paths.inc"

} // namespace

const std::vector<StartIcon>& StartIcons() {
    static const std::vector<StartIcon> icons = {
        {"apps", L"Apps (ii)", L"Apps (ii)", L"apps", nullptr},
        {"windows", L"Windows", L"Windows", nullptr, kWindows},
        {"apple", L"macOS", L"macOS", nullptr, kApple},
        {"linux", L"Linux", L"Linux", nullptr, kLinux},
        {"chrome", L"ChromeOS", L"ChromeOS", nullptr, kChrome},
        {"android", L"Android", L"Android", nullptr, kAndroid},
        {"ubuntu", L"Ubuntu", L"Ubuntu", nullptr, kUbuntu},
        {"arch", L"Arch", L"Arch", nullptr, kArch},
        {"fedora", L"Fedora", L"Fedora", nullptr, kFedora},
        {"debian", L"Debian", L"Debian", nullptr, kDebian},
        {"mint", L"Mint", L"Mint", nullptr, kMint},
        {"grid", L"Grid", L"Cuadrícula", L"grid_view", nullptr},
        {"spark", L"Spark", L"Destello", L"auto_awesome", nullptr},
        {"rocket", L"Rocket", L"Cohete", L"rocket_launch", nullptr},
        {"home", L"Home", L"Casa", L"home", nullptr},
        {"pets", L"Paw", L"Huella", L"pets", nullptr},
        {"heart", L"Heart", L"Corazón", L"favorite", nullptr},
        {"star", L"Star", L"Estrella", L"star", nullptr},
    };
    return icons;
}

const StartIcon& FindStartIcon(std::string_view id) {
    for (const StartIcon& icon : StartIcons()) {
        if (id == icon.id) return icon;
    }
    return StartIcons().front();
}

void DrawStartIcon(m3e::Painter& p, std::string_view id, float cx, float cy, float size, const m3e::ColorRgba& c) {
    const StartIcon& icon = FindStartIcon(id);
    if (icon.svg) {
        // Material glyphs fill about 5/6 of their em box; logos fill the whole 24x24 view.
        const float s = size * 0.8f;
        p.SvgPath(icon.svg, D2D1::RectF(cx - s * 0.5f, cy - s * 0.5f, cx + s * 0.5f, cy + s * 0.5f), c);
    } else {
        p.Icon(icon.symbol, cx, cy, size, c, 1.0f);
    }
}

} // namespace loom::shell
