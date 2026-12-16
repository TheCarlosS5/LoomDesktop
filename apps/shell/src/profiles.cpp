#include "profiles.h"

#include "loom/core/json.h"

#include <algorithm>
#include <cmath>

namespace loom::shell {
namespace {

using core::Json;

/// Not part of a look, personal, or a change to Windows itself: never exported nor imported.
constexpr std::string_view kPrivateKeys[] = {
    "setupDone",       "wallpaperDir",   "gameMode",        "lyrics",          "notifySound",  "notifySoundCustom",
    "notifySoundOriginal", "notifySoundSaved", "hideTaskbar", "launcherHotkey", "replaceStart", "replaceAltTab",
    "winShellKeys",    "fxExclude",      "updateAuto",      "updateAutoInstall", "updateBeta", "updateSkip",
    // The size fits this screen (and changing it restarts Loom); Loom's notifications replace Windows'.
    "uiScale",         "notificationsEnabled",
};

void Write(const Json& v, std::string& out, int indent);

void Newline(std::string& out, int indent) {
    out += '\n';
    out.append(static_cast<size_t>(indent) * 2, ' ');
}

void Write(const Json& v, std::string& out, int indent) {
    switch (v.type()) {
        case Json::Type::Null: out += "null"; break;
        case Json::Type::Bool: out += v.boolean() ? "true" : "false"; break;
        case Json::Type::Number: out += v.str("0"); break;
        case Json::Type::String: out += core::JsonQuote(v.str()); break;
        case Json::Type::Array: {
            out += '[';
            bool first = true;
            for (const Json& item : v.items()) {
                if (!first) out += ',';
                first = false;
                Newline(out, indent + 1);
                Write(item, out, indent + 1);
            }
            if (!first) Newline(out, indent);
            out += ']';
            break;
        }
        case Json::Type::Object: {
            out += '{';
            bool first = true;
            for (const auto& [key, item] : v.members()) {
                if (!first) out += ',';
                first = false;
                Newline(out, indent + 1);
                out += core::JsonQuote(key) + ": ";
                Write(item, out, indent + 1);
            }
            if (!first) Newline(out, indent);
            out += '}';
            break;
        }
    }
}

/// One widget as widgets.json writes it, with its position scaled by (sx, sy).
std::string WidgetLine(const Json& item, double sx, double sy, bool keep_path) {
    const auto coord = [](const Json& c, double k) {
        const double v = c.num(-2147483648.0);
        // INT_MIN means "not placed yet": the widget finds its own spot.
        return v <= -2147483648.0 ? std::string("-2147483648") : std::to_string(static_cast<long long>(std::lround(v * k)));
    };
    char scale[16]{};
    std::snprintf(scale, sizeof(scale), "%.2f", std::clamp(item["scale"].num(1.0), 0.6, 2.0));
    return "{\"type\":" + core::JsonQuote(item["type"].str()) + ",\"x\":" + coord(item["x"], sx) + ",\"y\":" + coord(item["y"], sy) +
           ",\"style\":" + std::to_string(static_cast<long long>(item["style"].num(0))) + ",\"scale\":" + scale +
           ",\"path\":" + core::JsonQuote(keep_path ? item["path"].str() : std::string()) + "}";
}

std::string WidgetsText(const Json& list, double sx, double sy, bool keep_path) {
    std::string out = "[";
    bool first = true;
    for (const Json& item : list.items()) {
        if (!item.IsObject() || item["type"].str().empty()) continue;
        out += first ? "\n  " : ",\n  ";
        first = false;
        out += WidgetLine(item, sx, sy, keep_path);
    }
    out += "\n]\n";
    return out;
}

}  // namespace

bool IsProfileKey(std::string_view key) {
    return std::find(std::begin(kPrivateKeys), std::end(kPrivateKeys), key) == std::end(kPrivateKeys);
}

std::string ExportProfile(const LoomSettings& settings, std::string_view widgets_json, const std::wstring& name, int screen_w,
                          int screen_h) {
    const Json all = Json::Parse(SerializeSettings(settings));
    std::string out = "{\n  \"loomProfile\": " + std::to_string(kProfileVersion) + ",\n  \"name\": " + core::JsonQuote(name) +
                      ",\n  \"screen\": [" + std::to_string(screen_w) + ", " + std::to_string(screen_h) + "],\n  \"settings\": {";
    bool first = true;
    for (const auto& [key, value] : all.members()) {
        if (!IsProfileKey(key)) continue;
        // A custom sticker is a file on this PC.
        if (key == "sticker" && value.str() == "custom") continue;
        out += first ? "\n    " : ",\n    ";
        first = false;
        out += core::JsonQuote(key) + ": ";
        Write(value, out, 2);
    }
    out += "\n  },\n  \"widgets\": ";
    // Re-indent the widget list inside the profile.
    std::string widgets = WidgetsText(Json::Parse(widgets_json), 1.0, 1.0, false);
    while (!widgets.empty() && widgets.back() == '\n') widgets.pop_back();
    for (size_t at = 0; (at = widgets.find('\n', at)) != std::string::npos; at += 3) widgets.replace(at, 1, "\n  ");
    out += widgets + "\n}\n";
    return out;
}

bool ImportProfile(std::string_view text, const LoomSettings& current, int screen_w, int screen_h, ImportedProfile& out) {
    const Json profile = Json::Parse(text);
    const double version = profile["loomProfile"].num(0.0);
    if (!profile.IsObject() || version < 1.0 || version > kProfileVersion || !profile["settings"].IsObject()) return false;

    // The current settings with the profile's allowed keys on top, read back through ParseSettings
    // so every value is validated and clamped as if it came from settings.json.
    const Json now = Json::Parse(SerializeSettings(current));
    const Json& incoming = profile["settings"];
    std::string merged = "{";
    bool first = true;
    for (const auto& [key, value] : now.members()) {
        const Json& theirs = incoming[key];
        const bool take = IsProfileKey(key) && !theirs.IsNull() && !(key == "sticker" && theirs.str() == "custom");
        merged += first ? "\n  " : ",\n  ";
        first = false;
        merged += core::JsonQuote(key) + ": ";
        Write(take ? theirs : value, merged, 1);
    }
    merged += "\n}\n";
    out.settings = ParseSettings(merged);
    out.name = profile["name"].wstr();

    out.widgets_json.clear();
    const Json& widgets = profile["widgets"];
    if (widgets.IsArray()) {
        const double from_w = profile["screen"][0].num(0.0), from_h = profile["screen"][1].num(0.0);
        const double sx = from_w > 0 && screen_w > 0 ? screen_w / from_w : 1.0;
        const double sy = from_h > 0 && screen_h > 0 ? screen_h / from_h : 1.0;
        out.widgets_json = WidgetsText(widgets, sx, sy, false);
    }
    return true;
}

} // namespace loom::shell
