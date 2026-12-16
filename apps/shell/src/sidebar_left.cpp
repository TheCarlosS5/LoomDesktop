#include "sidebar_left.h"
#include "shell_layout.h"
#include "tones.h"

#include "loom/core/calc.h"
#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/secrets.h"
#include "loom/sys/system_info.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <sstream>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;
using loom::core::Json;
using loom::core::JsonQuote;

namespace {

// ii: Appearance.sizes / SidebarLeft.qml / SidebarLeftContent.qml / AiChat.qml
constexpr float kGaps = 5.0f;                       // hyprlandGapsOut
constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kPanelRadius = iis::rounding::kScreen - kGaps + 1.0f;
constexpr float kSidebarPad = 10.0f;
constexpr float kToolbarH = 56.0f;
constexpr float kToolbarPad = 8.0f;
constexpr float kTabH = 40.0f;
constexpr float kPagePad = 8.0f;
constexpr float kStatusH = 38.0f;
constexpr float kMsgSpacing = 10.0f;
constexpr float kMsgPad = 7.0f;
constexpr float kHeaderH = 34.0f;
constexpr float kImageSpacing = 5.0f;
constexpr float kMinRowHeight = 190.0f;
constexpr float kSendSize = 40.0f;
constexpr size_t kMaxBooruResponses = 6;
constexpr UINT_PTR kToolTimerTick = 41;
constexpr UINT_PTR kPasteTimer = 42;  // Win+V: Ctrl+V once the app is in front again
constexpr size_t kMaxClips = 24;
constexpr size_t kMaxCalcHistory = 20;

struct LeftTabMeta {
    const char* id;
    const wchar_t* icon;
    const wchar_t* en;
    const wchar_t* es;
};
constexpr LeftTabMeta kLeftTabMeta[6] = {
    {"ai", L"neurology", L"AI", L"IA"},
    {"images", L"photo_library", L"Images", L"Imágenes"},
    {"notes", L"sticky_note_2", L"Notes", L"Notas"},
    {"calc", L"calculate", L"Calc", L"Calc"},
    {"clips", L"content_paste", L"Clips", L"Clips"},
    {"timer", L"timer", L"Timer", L"Timer"},
};

constexpr wchar_t kSecretName[] = L"gemini";
constexpr wchar_t kDefaultPrompt[] =
    L"You are a helpful and friendly assistant in the sidebar of LoomDesktop, a desktop shell for Windows. "
    L"Reply in the language the user writes in. Be concise, and use Markdown (lists, **bold**, code blocks) "
    L"when it helps.";

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }

std::wstring Trim(std::wstring s) {
    while (!s.empty() && std::iswspace(s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::iswspace(s[i])) ++i;
    return s.substr(i);
}

std::pair<std::wstring, std::wstring> SplitCommand(const std::wstring& text) {
    const size_t space = text.find(L' ');
    if (space == std::wstring::npos) return {text.substr(1), L""};
    return {text.substr(1, space - 1), Trim(text.substr(space + 1))};
}

ColorRgba Over(const ColorRgba& c, float amount) {
    return c.WithAlpha(c.a * std::clamp(amount, 0.0f, 1.0f));
}

FontSpec Font(float size, float weight = 400.0f) {
    return FontSpec{fonts::kMain, size, weight, -1.0f};
}

float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }

} // namespace

// ======================================================================================
// lifecycle

bool SidebarLeft::Init(const iis::Colors& colors) {
    colors_ = colors;
    LoadAiSettings();
    ai_page_.field.SetFont(Font(iis::font_size::kSmall));
    anime_page_.field.SetFont(Font(iis::font_size::kSmall));
    notes_page_.field.SetFont(Font(iis::font_size::kSmall));
    calc_page_.field.SetFont(Font(iis::font_size::kSmall));
    LoadNotes();
    provider_ = sys::ReadTextFile(sys::LoomDataPath(L"booru-provider.txt"));
    if (std::none_of(BooruProviders().begin(), BooruProviders().end(),
                     [&](const BooruProvider& p) { return provider_ == p.id; })) {
        provider_ = L"yandere";
    }
    nsfw_ = sys::ReadTextFile(sys::LoomDataPath(L"booru-nsfw.txt")) == L"1";

    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    WindowOptions opts;
    opts.no_activate = false;  // the chat needs the keyboard
    if (!Create(L"LoomDesktop Left Sidebar", 0, 0, 1, 1, dpi, opts)) return false;
    clipboard_listening_ = AddClipboardFormatListener(Hwnd()) != FALSE;
    CaptureClipboard();
    return true;
}

void SidebarLeft::SetTabOrder(const std::string& order_csv) {
    std::vector<Tab> next;
    std::stringstream ss(order_csv);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        for (int i = 0; i < kTabCount; ++i) {
            if (tok == kLeftTabMeta[i].id) {
                const Tab t = static_cast<Tab>(i);
                if (std::find(next.begin(), next.end(), t) == next.end()) next.push_back(t);
                break;
            }
        }
    }
    for (int i = 0; i < kTabCount; ++i) {
        const Tab t = static_cast<Tab>(i);
        if (std::find(next.begin(), next.end(), t) == next.end()) next.push_back(t);
    }
    tab_order_ = std::move(next);
    if (!tab_order_.empty() && std::find(tab_order_.begin(), tab_order_.end(), tab_) == tab_order_.end()) {
        tab_ = tab_order_.front();
    }
    tab_w_.Snap(0.0f);
    if (IsVisible()) RequestFrame();
}

std::string SidebarLeft::SerializeTabOrder() const {
    std::string out;
    for (size_t i = 0; i < tab_order_.size(); ++i) {
        if (i) out += ',';
        out += kLeftTabMeta[static_cast<int>(tab_order_[i])].id;
    }
    return out;
}

void SidebarLeft::EmitTabOrder() {
    if (on_tabs_changed) on_tabs_changed(SerializeTabOrder());
}

void SidebarLeft::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

float SidebarLeft::PanelWidth() const {
    return (extended_ ? ExtendedWidth() : base_width_) - kGaps - kElev;
}

void SidebarLeft::SetWidthPercent(int percent) {
    base_width_ = 460.0f * static_cast<float>(std::clamp(percent, 70, 150)) / 100.0f;
    if (open_) {
        Reposition();
        RequestFrame();
    }
}

void SidebarLeft::OnDockLayoutChanged() {
    if (!open_) return;
    Reposition();
    RequestFrame();
}

void SidebarLeft::ApplyHitRegion() {
    if (!Hwnd()) return;
    RECT r{};
    GetWindowRect(Hwnd(), &r);
    const int win_w = r.right - r.left, win_h = r.bottom - r.top;
    if (win_w <= 0 || win_h <= 0) return;
    const float vis_w = std::max(width_.value, PanelWidth()) + kGaps + kElev;
    const int right = std::clamp(static_cast<int>(std::ceil(vis_w * DpiScale())) + 2, 1, win_w);
    if (right == hit_right_px_ && win_h == hit_height_px_) return;
    hit_right_px_ = right;
    hit_height_px_ = win_h;
    SetWindowRgn(Hwnd(), CreateRectRgn(0, 0, right, win_h), TRUE);
}

void SidebarLeft::Reposition() {
    const float scale = DpiScale();
    // Always as wide as the extended sidebar: widening animates inside the window.
    const int w = static_cast<int>(std::ceil((ExtendedWidth() + kElev) * scale));
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    // Down to the screen's bottom beside a pinned dock, when the dock is not under the panel.
    // Only the card counts (its shadow may run under the dock's).
    const int panel = static_cast<int>(std::ceil((PanelWidth() + kGaps) * scale));
    const RECT area = SidePanelArea(mi.rcWork.left, mi.rcWork.left + panel);
    SetBounds(area.left, area.top, w, area.bottom - area.top);
    ApplyHitRegion();
}

void SidebarLeft::Toggle() {
    open_ ? Dismiss() : Open();
}

void SidebarLeft::Open() {
    if (open_) return;
    open_ = true;
    if (!IsVisible()) width_.Snap(PanelWidth());
    Reposition();
    reveal_.SetTarget(1.0f);
    ShowActivated();
    if (!models_requested_ && !sys::LoadSecret(kSecretName).empty()) RefreshModels(false);
    RequestFrame();
}

void SidebarLeft::ToggleClipboard() {
    if (open_ && tab_ == Tab::Clips) {
        Dismiss();
        return;
    }
    tab_ = Tab::Clips;
    paste_mode_ = true;
    paste_after_hide_ = false;
    // Where the paste goes: the app in front now (not Loom itself, nor the desktop).
    paste_target_ = nullptr;
    if (const HWND fg = GetForegroundWindow()) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid != GetCurrentProcessId()) paste_target_ = fg;
    }
    if (open_) {
        RequestFrame();
        return;
    }
    Open();
}

void SidebarLeft::PickClip(size_t index) {
    if (index >= clips_.size()) return;
    SetClipboardText(clips_[index], Hwnd());
    if (!paste_mode_) return;
    // As Windows' Win+V: close and paste where the user was typing.
    paste_after_hide_ = true;
    Dismiss();
}

void SidebarLeft::Dismiss() {
    if (!open_) return;
    open_ = false;
    selecting_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

bool SidebarLeft::OnTick(float dt) {
    bool active = false;
    const bool width_moving = width_.Step(dt);
    active |= width_moving;
    for (SpringValue* s : {&reveal_, &tab_x_, &tab_w_, &ai_page_.scroll, &anime_page_.scroll,
                           &notes_page_.scroll, &calc_page_.scroll, &clips_page_.scroll, &timer_page_.scroll}) {
        active |= s->Step(dt);
    }
    if (!width_moving && IsVisible()) ApplyHitRegion();
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();  // gives the focus back to the app that had it
        ReleaseGpuSurface();
        paste_mode_ = false;
        if (paste_after_hide_) {
            paste_after_hide_ = false;
            // Still in front ourselves, so the focus can be handed back to that app. Activation
            // completes asynchronously: the paste goes a moment later (kPasteTimer).
            if (paste_target_ && IsWindow(paste_target_) && SetForegroundWindow(paste_target_)) {
                SetTimer(Hwnd(), kPasteTimer, 80, nullptr);
            } else {
                paste_target_ = nullptr;
            }
        }
        // Images come back from their CPU copies; no VRAM while closed.
        for (auto& r : booru_) for (auto& img : r->images) img.bitmap.Reset();
        return false;
    }
    return active;
}

void SidebarLeft::OnTimer(UINT_PTR id) {
    if (id == kPasteTimer) {
        KillTimer(Hwnd(), kPasteTimer);
        if (paste_target_ && GetForegroundWindow() == paste_target_) {
            INPUT keys[4]{};
            for (INPUT& k : keys) k.type = INPUT_KEYBOARD;
            keys[0].ki.wVk = VK_CONTROL;
            keys[1].ki.wVk = 'V';
            keys[2].ki.wVk = 'V';
            keys[2].ki.dwFlags = KEYEVENTF_KEYUP;
            keys[3].ki.wVk = VK_CONTROL;
            keys[3].ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(4, keys, sizeof(INPUT));
        }
        paste_target_ = nullptr;
        return;
    }
    if (id != kToolTimerTick || !timer_running_) return;
    if (TimerRemainingMs() <= 0) {
        timer_running_ = false;
        timer_left_ms_ = 0;
        KillTimer(Hwnd(), kToolTimerTick);
        PreviewSound(TonePath("bell"));
    }
    if (IsVisible() && tab_ == Tab::Timer) RequestFrame();
}

bool SidebarLeft::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
    switch (msg) {
        case WM_CLIPBOARDUPDATE:
            CaptureClipboard();
            if (IsVisible() && tab_ == Tab::Clips) RequestFrame();
            result = 0;
            return true;
        case WM_DESTROY:
            if (clipboard_listening_) {
                RemoveClipboardFormatListener(Hwnd());
                clipboard_listening_ = false;
            }
            return false;
        case WM_CLOSE:
            // Alt+F4 on a panel closes the panel; destroying the window would lose it for good.
            Dismiss();
            result = 0;
            return true;
        case WM_ACTIVATE:
            // Focus went elsewhere (a click outside, Alt+Tab): close like ii's focus grab.
            if (LOWORD(wp) == WA_INACTIVE && open_) Dismiss();
            return false;
        case WM_SETCURSOR: {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(Hwnd(), &pt);
            const float s = DpiScale();
            if (Contains(field_rect_, pt.x / s, pt.y / s)) {
                SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
                result = TRUE;
                return true;
            }
            return false;
        }
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
            if (open_) Reposition();
            return false;
        default:
            return false;
    }
}

// ======================================================================================
// settings

void SidebarLeft::LoadAiSettings() {
    const Json s = Json::Parse(core::ToUtf8(sys::ReadTextFile(sys::LoomDataPath(L"ai.json"))));
    model_ = s["model"].wstr();
    temperature_ = static_cast<float>(std::clamp(s["temperature"].num(0.5), 0.0, 2.0));
    system_prompt_ = s["prompt"].wstr(kDefaultPrompt);
}

void SidebarLeft::SaveAiSettings() const {
    std::string json = "{\"model\":" + JsonQuote(model_) + ",\"temperature\":" + std::to_string(temperature_) +
                       ",\"prompt\":" + JsonQuote(system_prompt_) + "}";
    sys::WriteTextFile(sys::LoomDataPath(L"ai.json"), core::FromUtf8(json));
}

// ======================================================================================
// AI

std::wstring SidebarLeft::ModelName(const std::wstring& id) const {
    for (const auto& m : models_) {
        if (m.id == id) return m.name;
    }
    return id.empty() ? L"Gemini" : id;
}

void SidebarLeft::AiNote(std::wstring text) {
    auto m = std::make_unique<AiMessage>();
    m->role = AiMessage::Role::Interface;
    m->text = std::move(text);
    m->rich.SetMarkdown(m->text);
    messages_.push_back(std::move(m));
    ScrollToBottom(ai_page_);
}

void SidebarLeft::RefreshModels(bool announce) {
    const std::wstring key = sys::LoadSecret(kSecretName);
    if (key.empty()) return;
    models_requested_ = true;
    GeminiClient::ListModels(Hwnd(), key, [this, announce](std::vector<GeminiClient::ModelInfo> models, std::wstring error) {
        if (!error.empty()) {
            models_requested_ = false;
            if (announce) AiNote(std::wstring(T(L"Could not list models: ", L"No se pudieron listar los modelos: ")) + error);
            RequestFrame();
            return;
        }
        models_ = std::move(models);
        const bool known = std::any_of(models_.begin(), models_.end(), [&](const auto& m) { return m.id == model_; });
        if (!known) {
            model_ = GeminiClient::PickDefault(models_);
            SaveAiSettings();
        }
        if (announce) {
            AiNote(std::wstring(T(L"Model: **", L"Modelo: **")) + ModelName(model_) +
                   T(L"**. Change it with `/model`.", L"**. Cámbialo con `/model`."));
        }
        UpdateSuggestions();
        RequestFrame();
    });
}

void SidebarLeft::AiCommand(const std::wstring& text) {
    const auto [cmd, arg] = SplitCommand(text);
    if (cmd == L"key") {
        if (arg.empty()) {
            const bool has = !sys::LoadSecret(kSecretName).empty();
            AiNote(has ? T(L"An API key is set. Replace it with `/key YOUR_KEY` or remove it with `/key clear`.",
                           L"Hay una API key guardada. Cámbiala con `/key TU_KEY` o bórrala con `/key clear`.")
                       : T(L"Get a free Gemini API key at https://aistudio.google.com/apikey and set it with `/key YOUR_KEY`. "
                           L"It is stored encrypted for your Windows user only.",
                           L"Consigue una API key gratis de Gemini en https://aistudio.google.com/apikey y guárdala con "
                           L"`/key TU_KEY`. Se guarda cifrada, solo para tu usuario de Windows."));
        } else if (arg == L"clear") {
            sys::DeleteSecret(kSecretName);
            models_.clear();
            models_requested_ = false;
            AiNote(T(L"API key removed.", L"API key borrada."));
        } else if (sys::SaveSecret(kSecretName, arg)) {
            AiNote(T(L"API key saved (encrypted).", L"API key guardada (cifrada)."));
            RefreshModels(true);
        } else {
            AiNote(T(L"Could not save the API key.", L"No se pudo guardar la API key."));
        }
    } else if (cmd == L"model") {
        if (arg.empty()) {
            std::wstring list = std::wstring(T(L"Current model: **", L"Modelo actual: **")) + ModelName(model_) + L"**";
            if (models_.empty()) {
                list += T(L"\n\nSet an API key first to list models.", L"\n\nPrimero guarda una API key para ver los modelos.");
            } else {
                list += T(L"\n\nAvailable:", L"\n\nDisponibles:");
                for (const auto& m : models_) list += L"\n- `" + m.id + L"`";
            }
            AiNote(std::move(list));
        } else {
            model_ = arg;
            SaveAiSettings();
            AiNote(std::wstring(T(L"Model set to **", L"Modelo cambiado a **")) + ModelName(model_) + L"**");
        }
    } else if (cmd == L"temp") {
        if (arg.empty()) {
            AiNote(std::wstring(T(L"Temperature: ", L"Temperatura: ")) + std::to_wstring(temperature_).substr(0, 4) +
                   T(L" (0 to 2)", L" (de 0 a 2)"));
        } else {
            temperature_ = static_cast<float>(std::clamp(std::wcstod(arg.c_str(), nullptr), 0.0, 2.0));
            SaveAiSettings();
            AiNote(std::wstring(T(L"Temperature set to ", L"Temperatura: ")) + std::to_wstring(temperature_).substr(0, 4));
        }
    } else if (cmd == L"prompt") {
        if (arg.empty()) {
            AiNote(std::wstring(T(L"Current system prompt:\n\n> ", L"Prompt de sistema actual:\n\n> ")) + system_prompt_);
        } else {
            system_prompt_ = arg == L"default" ? kDefaultPrompt : arg;
            SaveAiSettings();
            AiNote(T(L"System prompt updated.", L"Prompt de sistema actualizado."));
        }
    } else if (cmd == L"clear") {
        if (stream_) stream_->Cancel();
        stream_.reset();
        messages_.clear();
        tokens_in_ = tokens_out_ = 0;
        ai_page_.scroll.Snap(0.0f);
    } else {
        AiNote(std::wstring(T(L"Unknown command: ", L"Comando desconocido: ")) + cmd);
    }
}

void SidebarLeft::AiSend(const std::wstring& text) {
    const std::wstring key = sys::LoadSecret(kSecretName);
    if (key.empty()) {
        AiCommand(L"/key");
        return;
    }
    if (model_.empty()) model_ = L"gemini-2.5-flash";

    auto user = std::make_unique<AiMessage>();
    user->role = AiMessage::Role::User;
    user->text = text;
    user->rich.SetMarkdown(text);
    messages_.push_back(std::move(user));

    std::vector<GeminiClient::Turn> history;
    for (const auto& m : messages_) {
        if (m->role == AiMessage::Role::Interface || m->error) continue;
        history.push_back({m->role == AiMessage::Role::User, m->text});
    }

    auto reply = std::make_unique<AiMessage>();
    reply->role = AiMessage::Role::Model;
    reply->model = model_;
    reply->pending = true;
    AiMessage* target = reply.get();
    messages_.push_back(std::move(reply));
    ScrollToBottom(ai_page_);

    stream_ = GeminiClient::Stream(
        Hwnd(), key, model_, system_prompt_, temperature_, history,
        [this, target](std::wstring piece) {
            // The message may be gone (/clear): only touch it if still listed.
            if (std::none_of(messages_.begin(), messages_.end(), [&](const auto& m) { return m.get() == target; })) return;
            target->text += piece;
            target->rich.SetMarkdown(target->text);
            if (ai_page_.stick_bottom) ScrollToBottom(ai_page_);
            RequestFrame();
        },
        [this, target](GeminiClient::Usage usage, std::wstring error) {
            stream_.reset();
            if (std::none_of(messages_.begin(), messages_.end(), [&](const auto& m) { return m.get() == target; })) return;
            target->pending = false;
            if (!error.empty() && error != L"cancelled") {
                target->error = true;
                target->text += (target->text.empty() ? L"" : L"\n\n") + std::wstring(L"**Error:** ") + error;
                target->rich.SetMarkdown(target->text);
            }
            tokens_in_ += usage.input;
            tokens_out_ += usage.output;
            if (ai_page_.stick_bottom) ScrollToBottom(ai_page_);
            RequestFrame();
        });
}

// ======================================================================================
// Anime

void SidebarLeft::BooruNote(std::wstring text) {
    auto r = std::make_unique<BooruResponse>();
    r->provider_name = T(L"System", L"Sistema");
    r->loading = false;
    r->message = std::move(text);
    booru_.push_back(std::move(r));
    TrimBooru();
    ScrollToBottom(anime_page_);
}

void SidebarLeft::TrimBooru() {
    while (booru_.size() > kMaxBooruResponses) booru_.erase(booru_.begin());
}

std::wstring SidebarLeft::KeyHelp(const BooruProvider& p) const {
    std::wstring s = p.key_pair ? T(L"Get your API key and user id at ", L"Consigue tu API key y tu id de usuario en ")
                                : T(L"Get a free API key at ", L"Consigue una API key gratis en ");
    s += p.key_url ? p.key_url : L"";
    s += p.key_pair ? T(L"\nThen type: /key <api_key> <user_id>", L"\nLuego escribe: /key <api_key> <id_de_usuario>")
                    : T(L"\nThen type: /key <your key>", L"\nLuego escribe: /key <tu key>");
    s += T(L"\nIt is saved encrypted on this computer only.", L"\nSe guarda cifrada, solo en este equipo.");
    return s;
}

void SidebarLeft::SetNsfw(bool on) {
    nsfw_ = on;
    sys::WriteTextFile(sys::LoomDataPath(L"booru-nsfw.txt"), on ? L"1" : L"0");
    const BooruProvider* p = FindBooruProvider(provider_);
    std::wstring note = on ? T(L"NSFW on: adult posts are shown too (18+).", L"NSFW activado: también se muestran imágenes para adultos (+18).")
                           : T(L"NSFW off: safe images only.", L"NSFW desactivado: solo imágenes aptas.");
    if (on && p && !p->has_nsfw) note += std::wstring(L" ") + p->name + T(L" has none; switch with /mode.", L" no tiene; cambia de sitio con /mode.");
    if (on && provider_ == L"wallhaven" && BooruKey(provider_).empty()) {
        note += T(L" Wallhaven only shows its NSFW ones with your API key (/key).", L" Wallhaven solo muestra los suyos con tu API key (/key).");
    }
    BooruNote(std::move(note));
}

void SidebarLeft::BooruCommand(const std::wstring& text) {
    const auto [cmd, arg] = SplitCommand(text);
    if (cmd == L"mode") {
        for (const auto& p : BooruProviders()) {
            if (arg == p.id) {
                provider_ = p.id;
                sys::WriteTextFile(sys::LoomDataPath(L"booru-provider.txt"), provider_);
                std::wstring note = std::wstring(T(L"Provider set to ", L"Sitio cambiado a ")) + p.name;
                if (p.key == BooruProvider::Key::Required && BooruKey(p.id).empty()) {
                    note += T(L". It needs an API key.\n", L". Necesita una API key.\n") + KeyHelp(p);
                }
                BooruNote(std::move(note));
                return;
            }
        }
        std::wstring list = T(L"Sites:", L"Sitios:");
        for (const auto& p : BooruProviders()) list += L"\n" + std::wstring(p.id) + L" — " + T(p.description, p.description_es);
        BooruNote(std::move(list));
    } else if (cmd == L"nsfw") {
        SetNsfw(arg == L"on" ? true : arg == L"off" ? false : !nsfw_);
    } else if (cmd == L"key") {
        const BooruProvider* p = FindBooruProvider(provider_);
        if (!p || p->key == BooruProvider::Key::None) {
            BooruNote(std::wstring(p ? p->name : L"") + T(L" needs no API key.", L" no necesita API key."));
        } else if (arg.empty()) {
            BooruNote((BooruKey(provider_).empty() ? std::wstring(T(L"No key saved. ", L"No hay key guardada. "))
                                                   : std::wstring(T(L"A key is saved (/key clear deletes it). ", L"Hay una key guardada (/key clear la borra). "))) +
                      KeyHelp(*p));
        } else if (arg == L"clear") {
            DeleteBooruKey(provider_);
            BooruNote(T(L"Key deleted.", L"Key borrada."));
        } else if (p->key_pair && arg.find(L' ') == std::wstring::npos) {
            BooruNote(KeyHelp(*p));
        } else if (SaveBooruKey(provider_, arg)) {
            BooruNote(std::wstring(T(L"Key saved for ", L"Key guardada para ")) + p->name + T(L". Type tags to search.", L". Escribe etiquetas para buscar."));
        } else {
            BooruNote(T(L"Couldn't save the key.", L"No se pudo guardar la key."));
        }
    } else if (cmd == L"clear") {
        ++booru_epoch_;
        booru_.clear();
        anime_page_.scroll.Snap(0.0f);
    } else if (cmd == L"next") {
        if (!booru_.empty() && !booru_.back()->provider.empty()) BooruSearch(booru_.back()->tags, booru_.back()->page + 1);
    } else {
        BooruNote(std::wstring(T(L"Unknown command: ", L"Comando desconocido: ")) + cmd);
    }
}

void SidebarLeft::BooruSearch(const std::wstring& tags, int page) {
    auto r = std::make_unique<BooruResponse>();
    r->provider = provider_;
    for (const auto& p : BooruProviders()) {
        if (provider_ == p.id) r->provider_name = p.name;
    }
    r->tags = tags;
    r->page = page;
    BooruResponse* target = r.get();
    booru_.push_back(std::move(r));
    TrimBooru();
    ScrollToBottom(anime_page_);

    const uint64_t epoch = booru_epoch_;
    const float px_width = (ExtendedWidth() - kGaps - kElev) * DpiScale();
    BooruClient::Search(Hwnd(), provider_, tags, page, nsfw_, [this, target, epoch, px_width](BooruPage result) {
        if (epoch != booru_epoch_ ||
            std::none_of(booru_.begin(), booru_.end(), [&](const auto& b) { return b.get() == target; })) {
            return;
        }
        target->loading = false;
        if (result.need_key) {
            const BooruProvider* p = FindBooruProvider(target->provider);
            target->message = std::wstring(T(L"This site needs an API key. ", L"Este sitio necesita una API key. ")) + (p ? KeyHelp(*p) : L"");
        } else if (!result.error.empty()) {
            target->message = std::wstring(T(L"That didn't work: ", L"No funcionó: ")) + result.error;
        } else if (result.images.empty()) {
            target->message = nsfw_ ? T(L"No images found. Check the tags, or type a page number.",
                                        L"No hay imágenes. Revisa las etiquetas o escribe un número de página.")
                                    : T(L"No safe images found. Check the tags, or type a page number.",
                                        L"No hay imágenes aptas. Revisa las etiquetas o escribe un número de página.");
        }
        for (auto& img : result.images) target->images.push_back(BooruItem{std::move(img)});
        for (size_t i = 0; i < target->images.size(); ++i) {
            BooruClient::FetchImage(Hwnd(), target->images[i].data.sample_url, static_cast<int>(px_width * 0.6f),
                                    [this, target, i, epoch](std::shared_ptr<sys::ImagePixels> pixels) {
                                        if (epoch != booru_epoch_ || std::none_of(booru_.begin(), booru_.end(), [&](const auto& b) {
                                                return b.get() == target;
                                            })) {
                                            return;
                                        }
                                        if (i >= target->images.size()) return;
                                        target->images[i].pixels = std::move(pixels);
                                        target->images[i].failed = !target->images[i].pixels;
                                        RequestFrame();
                                    });
        }
        RequestFrame();
    });
}

// ======================================================================================
// input

void SidebarLeft::UpdateSuggestions() {
    Page& page = Current();
    page.suggestions.clear();
    const std::wstring& text = page.field.Text();
    if (text.empty() || text[0] != L'/') return;
    const size_t space = text.find(L' ');
    if (space == std::wstring::npos) {
        struct Cmd { const wchar_t* name; const wchar_t* en; const wchar_t* es; };
        static const Cmd ai_cmds[] = {
            {L"key", L"Set API key", L"Guardar la API key"},
            {L"model", L"Choose model", L"Elegir modelo"},
            {L"temp", L"Set temperature (randomness), 0 to 2. Default is 0.5.", L"Temperatura (aleatoriedad), de 0 a 2. Por defecto 0.5."},
            {L"prompt", L"Set the system prompt (\"default\" restores it)", L"Prompt de sistema (\"default\" lo restaura)"},
            {L"clear", L"Clear chat history", L"Borrar el historial"},
        };
        static const Cmd anime_cmds[] = {
            {L"mode", L"Choose the site (boards and wallpapers)", L"Elegir el sitio (boorus y fondos)"},
            {L"nsfw", L"Show adult (18+) images too: on / off", L"Mostrar también imágenes para adultos (+18): on / off"},
            {L"key", L"API key for the current site", L"API key del sitio actual"},
            {L"next", L"Next page", L"Página siguiente"},
            {L"clear", L"Clear results", L"Borrar resultados"},
        };
        const std::wstring prefix = text.substr(1);
        auto add = [&](const Cmd& c) {
            if (std::wstring_view(c.name).rfind(prefix, 0) == 0) {
                page.suggestions.push_back({L"/" + std::wstring(c.name), L"/" + std::wstring(c.name), T(c.en, c.es)});
            }
        };
        if (tab_ == Tab::Ai) for (const auto& c : ai_cmds) add(c);
        else for (const auto& c : anime_cmds) add(c);
    } else {
        const std::wstring cmd = text.substr(0, space);
        const std::wstring arg = text.substr(space + 1);
        if (tab_ == Tab::Ai && cmd == L"/model") {
            for (const auto& m : models_) {
                if (m.id.find(arg) != std::wstring::npos) page.suggestions.push_back({L"/model " + m.id, m.id, m.name});
            }
        } else if (tab_ == Tab::Anime && cmd == L"/mode") {
            for (const auto& p : BooruProviders()) {
                if (std::wstring_view(p.id).rfind(arg, 0) == 0) {
                    page.suggestions.push_back({L"/mode " + std::wstring(p.id), p.name, T(p.description, p.description_es)});
                }
            }
        }
    }
    if (page.suggestions.size() > 10) page.suggestions.resize(10);
    page.suggestion = std::clamp(page.suggestion, 0, std::max(0, static_cast<int>(page.suggestions.size()) - 1));
}

void SidebarLeft::AcceptSuggestion() {
    Page& page = Current();
    if (page.suggestions.empty()) return;
    page.field.SetText(page.suggestions[static_cast<size_t>(page.suggestion)].name + L" ");
    page.suggestion = 0;
    UpdateSuggestions();
}

void SidebarLeft::Submit() {
    Page& page = Current();
    const std::wstring text = Trim(page.field.Text());
    if (text.empty()) return;
    // A partial command with one exact suggestion completes instead of running.
    page.field.SetText(L"");
    page.suggestions.clear();
    if (tab_ == Tab::Ai) {
        if (text[0] == L'/') AiCommand(text);
        else if (!stream_) AiSend(text);
    } else if (tab_ == Tab::Anime) {
        if (text[0] == L'/') {
            BooruCommand(text);
        } else {
            const bool number = std::all_of(text.begin(), text.end(), [](wchar_t c) { return std::iswdigit(c); });
            const std::wstring last_tags = booru_.empty() ? L"" : booru_.back()->tags;
            if (number) BooruSearch(last_tags, std::max(1, _wtoi(text.c_str())));
            else BooruSearch(text, 1);
        }
    } else if (tab_ == Tab::Notes) {
        notes_.insert(notes_.begin(), text);
        if (notes_.size() > 60) notes_.resize(60);
        SaveNotes();
        notes_page_.scroll.SetTarget(0.0f);
    } else if (tab_ == Tab::Calc) {
        if (const auto val = loom::core::EvaluateExpression(text)) {
            const std::wstring res = loom::core::FormatNumber(*val);
            calc_history_.insert(calc_history_.begin(), {text, res});
            if (calc_history_.size() > kMaxCalcHistory) calc_history_.resize(kMaxCalcHistory);
            calc_page_.scroll.SetTarget(0.0f);
        }
    }
    RequestFrame();
}

void SidebarLeft::OnChar(wchar_t ch) {
    if (!open_) return;
    Page& page = Current();
    const auto action = page.field.OnChar(ch);
    switch (action) {
        case TextField::Action::Submit:
            if (!page.suggestions.empty() && page.field.Text().find(L' ') == std::wstring::npos) AcceptSuggestion();
            else Submit();
            break;
        case TextField::Action::Escape:
            Dismiss();
            break;
        case TextField::Action::Tab:
            AcceptSuggestion();
            break;
        case TextField::Action::Changed:
            page.suggestion = 0;
            UpdateSuggestions();
            break;
        default:
            break;
    }
    RequestFrame();
}

void SidebarLeft::OnKeyDown(UINT vk) {
    if (!open_) return;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (ctrl && (vk == VK_NEXT || vk == VK_PRIOR) && !tab_order_.empty()) {
        auto it = std::find(tab_order_.begin(), tab_order_.end(), tab_);
        size_t pos = it == tab_order_.end() ? 0 : static_cast<size_t>(it - tab_order_.begin());
        const size_t n = tab_order_.size();
        pos = vk == VK_NEXT ? (pos + 1) % n : (pos + n - 1) % n;
        tab_ = tab_order_[pos];
        UpdateSuggestions();
        RequestFrame();
        return;
    }
    if (paste_mode_ && tab_ == Tab::Clips && !ctrl && vk >= '1' && vk <= '9') {
        PickClip(static_cast<size_t>(vk - '1'));
        return;
    }
    if (ctrl && vk == 'O') {
        extended_ = !extended_;
        width_.SetTarget(PanelWidth());
        Reposition();
        RequestFrame();
        return;
    }
    Page& page = Current();
    const auto action = page.field.OnKeyDown(vk);
    if (action == TextField::Action::Up || action == TextField::Action::Down) {
        if (!page.suggestions.empty()) {
            const int n = static_cast<int>(page.suggestions.size());
            page.suggestion = (page.suggestion + (action == TextField::Action::Up ? n - 1 : 1)) % n;
        } else {
            ScrollBy(page, action == TextField::Action::Up ? -60.0f : 60.0f);
        }
    } else if (action == TextField::Action::Changed) {
        UpdateSuggestions();
    }
    if (vk == VK_PRIOR) ScrollBy(page, -page.view_h * 0.8f);
    if (vk == VK_NEXT) ScrollBy(page, page.view_h * 0.8f);
    RequestFrame();
}

void SidebarLeft::ScrollBy(Page& page, float delta) {
    const float max_scroll = std::max(0.0f, page.content_h - page.view_h);
    page.scroll.SetTarget(std::clamp(page.scroll.target + delta, 0.0f, max_scroll));
    page.stick_bottom = page.scroll.target >= max_scroll - 4.0f;
    RequestFrame();
}

void SidebarLeft::ScrollToBottom(Page& page) {
    page.stick_bottom = true;
    page.scroll.SetTarget(std::max(0.0f, page.content_h - page.view_h));
    RequestFrame();
}

void SidebarLeft::OnWheel(float delta, float, float) {
    ScrollBy(Current(), -delta * 90.0f);
}

void SidebarLeft::PushHotClip(D2D1_RECT_F r) {
    if (!hot_clips_.empty()) {
        const D2D1_RECT_F& c = hot_clips_.back();
        r.left = std::max(r.left, c.left);
        r.top = std::max(r.top, c.top);
        r.right = std::min(r.right, c.right);
        r.bottom = std::min(r.bottom, c.bottom);
    }
    hot_clips_.push_back(r);
}

void SidebarLeft::PopHotClip() {
    if (!hot_clips_.empty()) hot_clips_.pop_back();
}

void SidebarLeft::AddHot(D2D1_RECT_F r, HotId id, int a, int b) {
    if (!hot_clips_.empty()) {
        const D2D1_RECT_F& c = hot_clips_.back();
        r.left = std::max(r.left, c.left);
        r.top = std::max(r.top, c.top);
        r.right = std::min(r.right, c.right);
        r.bottom = std::min(r.bottom, c.bottom);
        if (r.right <= r.left || r.bottom <= r.top) return;
    }
    hots_.push_back({r, id, a, b});
}

const SidebarLeft::Hot* SidebarLeft::HitTest(float x, float y) const {
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

bool SidebarLeft::IsHover(HotId id, int a, int b) const {
    return hover_.id == id && hover_.a == a && hover_.b == b;
}

void SidebarLeft::OnPointerMove(float x, float y) {
    if (selecting_) {
        Current().field.OnPointerDrag(x, y);
        RequestFrame();
        return;
    }
    const Hot* hot = HitTest(x, y);
    const Hot next = hot ? *hot : Hot{};
    if (next.id != hover_.id || next.a != hover_.a || next.b != hover_.b) {
        hover_ = next;
        RequestFrame();
    }
}

void SidebarLeft::OnPointerLeave() {
    hover_ = Hot{};
    RequestFrame();
}

void SidebarLeft::OnPointerDown(PointerButton button, float x, float y) {
    const Hot* hot = HitTest(x, y);
    pressed_ = hot ? *hot : Hot{};
    if (pressed_.id == HotId::Field && button == PointerButton::Left) {
        Current().field.OnPointerDown(x, y);
        selecting_ = true;
    }
    RequestFrame();
}

void SidebarLeft::OnPointerUp(PointerButton button, float x, float y) {
    selecting_ = false;
    const Hot* hot = HitTest(x, y);
    const Hot pressed = pressed_;
    pressed_ = Hot{};
    RequestFrame();
    if (!hot || hot->id != pressed.id || hot->a != pressed.a || hot->b != pressed.b) return;

    switch (hot->id) {
        case HotId::Tab:
            tab_ = static_cast<Tab>(hot->a);
            UpdateSuggestions();
            break;
        case HotId::TabEditToggle:
            edit_tabs_ = !edit_tabs_;
            break;
        case HotId::TabMoveLeft:
            if (hot->a > 0 && static_cast<size_t>(hot->a) < tab_order_.size()) {
                std::swap(tab_order_[static_cast<size_t>(hot->a)], tab_order_[static_cast<size_t>(hot->a - 1)]);
                tab_w_.Snap(0.0f);
                EmitTabOrder();
            }
            break;
        case HotId::TabMoveRight:
            if (hot->a >= 0 && static_cast<size_t>(hot->a + 1) < tab_order_.size()) {
                std::swap(tab_order_[static_cast<size_t>(hot->a)], tab_order_[static_cast<size_t>(hot->a + 1)]);
                tab_w_.Snap(0.0f);
                EmitTabOrder();
            }
            break;
        case HotId::TabResetOrder:
            tab_order_ = {Tab::Ai, Tab::Anime, Tab::Notes, Tab::Calc, Tab::Clips, Tab::Timer};
            tab_w_.Snap(0.0f);
            EmitTabOrder();
            break;
        case HotId::NoteCopy:
            if (hot->a >= 0 && static_cast<size_t>(hot->a) < notes_.size()) SetClipboardText(notes_[static_cast<size_t>(hot->a)], Hwnd());
            break;
        case HotId::NoteDelete:
            if (hot->a >= 0 && static_cast<size_t>(hot->a) < notes_.size()) {
                notes_.erase(notes_.begin() + hot->a);
                SaveNotes();
            }
            break;
        case HotId::NoteClear:
            notes_.clear();
            SaveNotes();
            break;
        case HotId::CalcCopy:
            if (hot->a >= 0 && static_cast<size_t>(hot->a) < calc_history_.size()) {
                SetClipboardText(calc_history_[static_cast<size_t>(hot->a)].result, Hwnd());
            }
            break;
        case HotId::CalcChip: {
            static constexpr const wchar_t* kExprs[] = {L"sqrt(", L"pi", L"%", L"^2", L"(", L")"};
            if (hot->a >= 0 && hot->a < 6) {
                calc_page_.field.SetText(calc_page_.field.Text() + kExprs[hot->a]);
            }
            break;
        }
        case HotId::CalcClear:
            calc_history_.clear();
            calc_page_.field.SetText(L"");
            break;
        case HotId::ClipCopy:
            if (hot->a >= 0) PickClip(static_cast<size_t>(hot->a));
            break;
        case HotId::ClipDelete:
            if (hot->a >= 0 && static_cast<size_t>(hot->a) < clips_.size()) {
                clips_.erase(clips_.begin() + hot->a);
            }
            break;
        case HotId::ClipClear:
            clips_.clear();
            break;
        case HotId::TimerPreset: {
            static constexpr int kPresetMin[] = {1, 5, 15, 25};
            const int mins = kPresetMin[std::clamp(hot->a, 0, 3)];
            timer_running_ = false;
            KillTimer(Hwnd(), kToolTimerTick);
            timer_total_ms_ = mins * 60 * 1000;
            timer_left_ms_ = timer_total_ms_;
            break;
        }
        case HotId::TimerToggle:
            if (timer_running_) {
                timer_left_ms_ = TimerRemainingMs();
                timer_running_ = false;
                KillTimer(Hwnd(), kToolTimerTick);
            } else {
                if (timer_left_ms_ <= 0) timer_left_ms_ = timer_total_ms_;
                timer_end_ = GetTickCount64() + static_cast<ULONGLONG>(timer_left_ms_);
                timer_running_ = true;
                SetTimer(Hwnd(), kToolTimerTick, 250, nullptr);
            }
            break;
        case HotId::TimerReset:
            timer_running_ = false;
            KillTimer(Hwnd(), kToolTimerTick);
            timer_left_ms_ = timer_total_ms_;
            break;
        case HotId::Send:
            if (tab_ == Tab::Ai && stream_) stream_->Cancel();
            else Submit();
            break;
        case HotId::Suggestion:
            Current().suggestion = hot->a;
            AcceptSuggestion();
            break;
        case HotId::ModelChip:
            ai_page_.field.SetText(L"/model ");
            UpdateSuggestions();
            break;
        case HotId::NsfwChip:
            SetNsfw(!nsfw_);
            break;
        case HotId::SiteChip:
            anime_page_.field.SetText(L"/mode ");
            UpdateSuggestions();
            break;
        case HotId::SetWallpaper:
            if (static_cast<size_t>(hot->a) < booru_.size() &&
                static_cast<size_t>(hot->b) < booru_[static_cast<size_t>(hot->a)]->images.size()) {
                const std::wstring url = booru_[static_cast<size_t>(hot->a)]->images[static_cast<size_t>(hot->b)].data.file_url;
                BooruNote(T(L"Downloading the wallpaper…", L"Descargando el fondo…"));
                BooruClient::SetAsWallpaper(Hwnd(), url, [this](std::wstring path) {
                    BooruNote(path.empty() ? T(L"Couldn't set that image as the wallpaper.", L"No se pudo poner esa imagen de fondo.")
                                           : T(L"Wallpaper set. Loom's colors follow it.", L"Fondo puesto. Los colores de Loom lo siguen."));
                    RequestFrame();
                });
            }
            break;
        case HotId::ClearChip:
            if (tab_ == Tab::Ai) AiCommand(L"/clear");
            else BooruCommand(L"/clear");
            break;
        case HotId::CopyMessage:
            if (hot->a >= 0 && static_cast<size_t>(hot->a) < messages_.size()) {
                SetClipboardText(messages_[static_cast<size_t>(hot->a)]->text, Hwnd());
            }
            break;
        case HotId::Image:
            if (static_cast<size_t>(hot->a) < booru_.size() &&
                static_cast<size_t>(hot->b) < booru_[static_cast<size_t>(hot->a)]->images.size()) {
                const auto& img = booru_[static_cast<size_t>(hot->a)]->images[static_cast<size_t>(hot->b)].data;
                // Left: the post page; right/middle: the full image.
                sys::LaunchShell((button == PointerButton::Left ? img.post_url : img.file_url).c_str());
            }
            break;
        case HotId::NextPage:
            BooruCommand(L"/next");
            break;
        case HotId::ToBottom:
            ScrollToBottom(Current());
            break;
        case HotId::Field:
        case HotId::None:
            break;
    }
}

// ======================================================================================
// drawing

void SidebarLeft::OnRender(ID2D1DeviceContext5* ctx, float, float h) {
    Painter p(ctx);
    hots_.clear();
    hot_clips_.clear();
    width_.SetTarget(PanelWidth());

    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float panel_w = width_.value;
    const float dx = -(panel_w + kGaps) * (1.0f - v);
    const D2D1_RECT_F panel = D2D1::RectF(kGaps + dx, kGaps, kGaps + panel_w + dx, h - kGaps);

    p.PushOpacity(std::min(1.0f, v * 1.5f));
    const float rad = macos_mode_ ? 22.0f : kPanelRadius;
    if (macos_mode_) {
        p.GlassPanel(panel, rad, colors_.layer0, dark_, 0.90f, true);
    } else {
        p.Shadow(panel, rad, ColorRgba{0, 0, 0, 0.45f});
        p.FillRoundRect(panel, rad, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(panel, rad, colors_.layer0_border, 1.0f);
    }

    const D2D1_RECT_F inner = Inset(panel, kSidebarPad, kSidebarPad);
    PushHotClip(panel);
    DrawToolbar(p, D2D1::RectF(inner.left, inner.top, inner.right, inner.top + kToolbarH));
    float page_top = inner.top + kToolbarH + kSidebarPad;
    if (edit_tabs_) {
        const float ed_h = 108.0f;
        DrawTabOrderEditor(p, D2D1::RectF(inner.left, page_top, inner.right, page_top + ed_h));
        page_top += ed_h + kSidebarPad;
    }
    const D2D1_RECT_F page = D2D1::RectF(inner.left, page_top, inner.right, inner.bottom);
    if (macos_mode_) {
        p.FillRoundRect(page, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, (dark_ ? 0.06f : 0.45f) * SurfaceOpacity()});
        p.StrokeRoundRect(page, 16.0f, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.11f : 0.65f}, 1.0f);
    } else {
        p.FillRoundRect(page, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    }
    field_rect_ = D2D1::RectF(0, 0, 0, 0);
    switch (tab_) {
        case Tab::Ai: DrawAiPage(p, page); break;
        case Tab::Anime: DrawAnimePage(p, page); break;
        case Tab::Notes: DrawNotesPage(p, page); break;
        case Tab::Calc: DrawCalcPage(p, page); break;
        case Tab::Clips: DrawClipsPage(p, page); break;
        case Tab::Timer: DrawTimerPage(p, page); break;
    }
    PopHotClip();
    p.PopLayer();
}

void SidebarLeft::DrawToolbar(Painter& p, D2D1_RECT_F r) {
    const int n = static_cast<int>(tab_order_.size());
    if (n == 0) return;

    // Right-aligned edit-order pencil button
    const float edit_sz = 36.0f;
    const D2D1_RECT_F edit_r = D2D1::RectF(r.right - edit_sz, Center(r) - edit_sz * 0.5f, r.right, Center(r) + edit_sz * 0.5f);
    p.FillRoundRect(edit_r, iis::rounding::kFull,
                    edit_tabs_ ? colors_.primary : (IsHover(HotId::TabEditToggle) ? colors_.layer1_hover : SurfaceFill(colors_.layer1)));
    p.Icon(edit_tabs_ ? L"check" : L"tune", (edit_r.left + edit_r.right) * 0.5f, Center(edit_r), 18.0f,
           edit_tabs_ ? colors_.on_primary : colors_.on_layer1);
    AddHot(edit_r, HotId::TabEditToggle);

    const float avail = std::max(140.0f, edit_r.left - 8.0f - r.left);
    const FontSpec label_font = Font(12.0f, 600.0f);
    constexpr float kGap = 3.0f;
    constexpr float kIconOnlyW = 36.0f;
    std::vector<float> widths(static_cast<size_t>(n), kIconOnlyW);
    float total = kGap * static_cast<float>(n - 1);
    int active_slot = 0;
    for (int i = 0; i < n; ++i) {
        const Tab t = tab_order_[static_cast<size_t>(i)];
        if (t == tab_) {
            active_slot = i;
            const auto& m = kLeftTabMeta[static_cast<int>(t)];
            widths[static_cast<size_t>(i)] = 10.0f + 19.0f + 5.0f + Painter::TextWidth(T(m.en, m.es), label_font) + 12.0f;
        }
        total += widths[static_cast<size_t>(i)];
    }
    float bar_w = total + 2.0f * kToolbarPad;
    if (bar_w > avail) {
        const float usable = std::max(80.0f, avail - 2.0f * kToolbarPad - kGap * static_cast<float>(n - 1));
        const float sum_w = total - kGap * static_cast<float>(n - 1);
        const float ratio = usable / std::max(1.0f, sum_w);
        for (float& w : widths) w *= ratio;
        bar_w = avail;
    }
    const float cx = (r.left + edit_r.left - 8.0f) * 0.5f;
    const D2D1_RECT_F bar = D2D1::RectF(cx - bar_w * 0.5f, r.top + 3.0f, cx + bar_w * 0.5f, r.bottom - 3.0f);
    p.FillRoundRect(bar, iis::rounding::kFull, SurfaceFill(colors_.layer1));

    float x = bar.left + kToolbarPad;
    const float top = Center(bar) - kTabH * 0.5f + 2.0f;
    const float th = kTabH - 4.0f;
    float active_x = x, active_w = widths[0];
    for (int i = 0; i < n; ++i) {
        if (i == active_slot) {
            active_x = x;
            active_w = widths[static_cast<size_t>(i)];
        }
        x += widths[static_cast<size_t>(i)] + kGap;
    }
    if (tab_w_.value <= 0.0f) {
        tab_x_.Snap(active_x - bar.left);
        tab_w_.Snap(active_w);
    }
    tab_x_.SetTarget(active_x - bar.left);
    tab_w_.SetTarget(active_w);
    p.FillRoundRect(D2D1::RectF(bar.left + tab_x_.value, top, bar.left + tab_x_.value + tab_w_.value, top + th),
                    iis::rounding::kFull, colors_.secondary_container);

    x = bar.left + kToolbarPad;
    for (int i = 0; i < n; ++i) {
        const Tab t = tab_order_[static_cast<size_t>(i)];
        const auto& m = kLeftTabMeta[static_cast<int>(t)];
        const float tw = widths[static_cast<size_t>(i)];
        const D2D1_RECT_F tr = D2D1::RectF(x, top, x + tw, top + th);
        const bool current = (i == active_slot);
        if (!current && IsHover(HotId::Tab, static_cast<int>(t))) p.FillRoundRect(tr, iis::rounding::kFull, colors_.layer1_hover);
        const ColorRgba fg = current ? colors_.on_secondary_container : colors_.on_layer1;
        if (current && tw > 52.0f) {
            p.Icon(m.icon, tr.left + 19.0f, Center(tr), 19.0f, fg, 1.0f);
            p.Text(T(m.en, m.es), D2D1::RectF(tr.left + 32.0f, tr.top, tr.right - 6.0f, tr.bottom), fg, label_font);
        } else {
            p.Icon(m.icon, (tr.left + tr.right) * 0.5f, Center(tr), 19.5f, fg, current ? 1.0f : 0.0f);
        }
        AddHot(tr, HotId::Tab, static_cast<int>(t));
        x += tw + kGap;
    }
}

void SidebarLeft::DrawTabOrderEditor(Painter& p, D2D1_RECT_F r) {
    p.FillRoundRect(r, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    p.StrokeRoundRect(r, iis::rounding::kNormal, colors_.primary.WithAlpha(0.45f), 1.0f);
    p.Text(T(L"Tool order (click arrows to reorder)", L"Orden de herramientas (pulsa las flechas)"),
           D2D1::RectF(r.left + 12.0f, r.top + 8.0f, r.right - 98.0f, r.top + 28.0f), colors_.on_layer1, Font(11.5f, 600.0f));
    const D2D1_RECT_F reset_r = D2D1::RectF(r.right - 92.0f, r.top + 6.0f, r.right - 10.0f, r.top + 28.0f);
    p.FillRoundRect(reset_r, iis::rounding::kFull, IsHover(HotId::TabResetOrder) ? colors_.layer2_hover : colors_.layer2);
    p.Text(T(L"Reset", L"Restablecer"), reset_r, colors_.on_layer2, Font(11.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    AddHot(reset_r, HotId::TabResetOrder);

    // 2 rows x 3 cols compact reorder cards so it fits cleanly even at 80% sidebar width.
    const int n = static_cast<int>(tab_order_.size());
    const float gap = 6.0f;
    const float cw = (r.right - r.left - 20.0f - gap * 2.0f) / 3.0f;
    const float ch = 31.0f;
    for (int i = 0; i < n; ++i) {
        const int row = i / 3;
        const int col = i % 3;
        const float cx0 = r.left + 10.0f + col * (cw + gap);
        const float cy0 = r.top + 34.0f + row * (ch + 6.0f);
        const D2D1_RECT_F card = D2D1::RectF(cx0, cy0, cx0 + cw, cy0 + ch);
        const auto& m = kLeftTabMeta[static_cast<int>(tab_order_[static_cast<size_t>(i)])];
        p.FillRoundRect(card, 10.0f, colors_.layer2);
        const D2D1_RECT_F left_b = D2D1::RectF(card.left + 2.0f, card.top + 3.0f, card.left + 22.0f, card.bottom - 3.0f);
        const D2D1_RECT_F right_b = D2D1::RectF(card.right - 22.0f, card.top + 3.0f, card.right - 2.0f, card.bottom - 3.0f);
        if (i > 0) {
            if (IsHover(HotId::TabMoveLeft, i)) p.FillRoundRect(left_b, 8.0f, colors_.layer2_hover);
            p.Icon(L"chevron_left", (left_b.left + left_b.right) * 0.5f, Center(left_b), 16.0f, colors_.primary);
            AddHot(left_b, HotId::TabMoveLeft, i);
        }
        if (i + 1 < n) {
            if (IsHover(HotId::TabMoveRight, i)) p.FillRoundRect(right_b, 8.0f, colors_.layer2_hover);
            p.Icon(L"chevron_right", (right_b.left + right_b.right) * 0.5f, Center(right_b), 16.0f, colors_.primary);
            AddHot(right_b, HotId::TabMoveRight, i);
        }
        p.Text(T(m.en, m.es), D2D1::RectF(left_b.right, card.top, right_b.left, card.bottom),
               colors_.on_layer2, Font(11.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

// ======================================================================================
// Quick tools (Notes, Calculator, Clipboard, Focus Timer)

void SidebarLeft::LoadNotes() {
    notes_.clear();
    const Json arr = Json::Parse(core::ToUtf8(sys::ReadTextFile(sys::LoomDataPath(L"notes.json"))));
    for (const Json& it : arr.items()) {
        const std::wstring t = it.wstr();
        if (!t.empty()) notes_.push_back(t);
    }
}

void SidebarLeft::SaveNotes() const {
    std::string out = "[";
    for (size_t i = 0; i < notes_.size(); ++i) {
        if (i) out += ",";
        out += "\n  " + JsonQuote(notes_[i]);
    }
    out += "\n]\n";
    sys::WriteTextFile(sys::LoomDataPath(L"notes.json"), core::FromUtf8(out));
}

void SidebarLeft::CaptureClipboard() {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return;
    if (!OpenClipboard(Hwnd())) return;
    std::wstring text;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* s = static_cast<const wchar_t*>(GlobalLock(h))) {
            text = s;
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    text = Trim(text);
    if (text.empty()) return;
    if (text.size() > 600) text.resize(600);
    if (!clips_.empty() && clips_.front() == text) return;
    clips_.erase(std::remove(clips_.begin(), clips_.end(), text), clips_.end());
    clips_.insert(clips_.begin(), std::move(text));
    if (clips_.size() > kMaxClips) clips_.resize(kMaxClips);
}

int SidebarLeft::TimerRemainingMs() const {
    if (!timer_running_) return timer_left_ms_;
    const ULONGLONG now = GetTickCount64();
    return now >= timer_end_ ? 0 : static_cast<int>(timer_end_ - now);
}

void SidebarLeft::DrawNotesPage(Painter& p, D2D1_RECT_F r) {
    const D2D1_RECT_F in = Inset(r, kPagePad, kPagePad);
    // Header
    const D2D1_RECT_F head = D2D1::RectF(in.left + 4.0f, in.top, in.right - 4.0f, in.top + 32.0f);
    p.Text(T(L"Quick notes", L"Notas rápidas"), D2D1::RectF(head.left, head.top, head.right - 72.0f, head.bottom),
           colors_.on_layer1, Font(14.0f, 700.0f));
    if (!notes_.empty()) {
        const D2D1_RECT_F clr = D2D1::RectF(head.right - 70.0f, head.top + 3.0f, head.right, head.bottom - 3.0f);
        p.FillRoundRect(clr, iis::rounding::kFull, IsHover(HotId::NoteClear) ? colors_.layer2_hover : colors_.layer2);
        p.Text(T(L"Clear", L"Borrar"), clr, colors_.subtext, Font(11.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(clr, HotId::NoteClear);
    }

    // Input bar at bottom
    const float input_h = 46.0f;
    const D2D1_RECT_F input_r = D2D1::RectF(in.left, in.bottom - input_h, in.right, in.bottom);
    p.FillRoundRect(input_r, 14.0f, colors_.layer2);
    p.StrokeRoundRect(input_r, 14.0f, colors_.outline_variant.WithAlpha(0.55f), 1.0f);
    const D2D1_RECT_F send_r = D2D1::RectF(input_r.right - 40.0f, input_r.top + 5.0f, input_r.right - 4.0f, input_r.bottom - 5.0f);
    field_rect_ = D2D1::RectF(input_r.left + 12.0f, input_r.top + 10.0f, send_r.left - 8.0f, input_r.bottom - 10.0f);
    notes_page_.field.Render(p, field_rect_, colors_.on_layer2, colors_.subtext, colors_.primary.WithAlpha(0.32f), colors_.primary,
                             T(L"Write a note and press Enter…", L"Escribe una nota y pulsa Enter…"), true);
    AddHot(field_rect_, HotId::Field);
    p.FillRoundRect(send_r, iis::rounding::kFull, IsHover(HotId::Send) ? colors_.primary.Mix(colors_.on_primary, 0.88f) : colors_.primary);
    p.Icon(L"add", (send_r.left + send_r.right) * 0.5f, Center(send_r), 20.0f, colors_.on_primary);
    AddHot(send_r, HotId::Send);

    const D2D1_RECT_F list = D2D1::RectF(in.left, head.bottom + 8.0f, in.right, input_r.top - 8.0f);
    notes_page_.view_h = std::max(1.0f, list.bottom - list.top);
    if (notes_.empty()) {
        notes_page_.content_h = 0.0f;
        DrawPlaceholder(p, list, L"sticky_note_2", T(L"Quick notes", L"Notas rápidas"),
                        T(L"Saved automatically. Click any note to copy it to your clipboard.",
                          L"Se guardan solas. Haz clic en cualquier nota para copiarla al portapapeles."));
        return;
    }

    p.PushRoundMask(list, 10.0f);
    PushHotClip(list);
    float y = list.top - notes_page_.scroll.value;
    float total_h = 0.0f;
    const float card_w = list.right - list.left;
    for (size_t i = 0; i < notes_.size(); ++i) {
        auto lay = TypeEngine::Get().WrapLayout(notes_[i], Font(13.0f), std::max(80.0f, card_w - 54.0f));
        DWRITE_TEXT_METRICS tm{};
        if (lay) lay->GetMetrics(&tm);
        const float ch = std::max(44.0f, tm.height + 22.0f);
        const D2D1_RECT_F card = D2D1::RectF(list.left, y, list.right, y + ch);
        if (card.bottom >= list.top - 20.0f && card.top <= list.bottom + 20.0f) {
            const bool hov = IsHover(HotId::NoteCopy, static_cast<int>(i));
            p.FillRoundRect(card, 12.0f, hov ? colors_.layer2_hover : colors_.layer2);
            if (lay) p.DrawLayout(lay.Get(), card.left + 12.0f, card.top + 11.0f, colors_.on_layer2);
            const D2D1_RECT_F del = D2D1::RectF(card.right - 34.0f, card.top + 7.0f, card.right - 6.0f, card.top + 35.0f);
            AddHot(D2D1::RectF(card.left, card.top, del.left - 2.0f, card.bottom), HotId::NoteCopy, static_cast<int>(i));
            if (IsHover(HotId::NoteDelete, static_cast<int>(i))) p.FillRoundRect(del, iis::rounding::kFull, colors_.error.WithAlpha(0.18f));
            p.Icon(L"delete", (del.left + del.right) * 0.5f, Center(del), 16.5f,
                   IsHover(HotId::NoteDelete, static_cast<int>(i)) ? colors_.error : colors_.subtext);
            AddHot(del, HotId::NoteDelete, static_cast<int>(i));
        }
        y += ch + 8.0f;
        total_h += ch + 8.0f;
    }
    notes_page_.content_h = total_h;
    PopHotClip();
    p.PopLayer();
}

void SidebarLeft::DrawCalcPage(Painter& p, D2D1_RECT_F r) {
    const D2D1_RECT_F in = Inset(r, kPagePad, kPagePad);
    const D2D1_RECT_F head = D2D1::RectF(in.left + 4.0f, in.top, in.right - 4.0f, in.top + 32.0f);
    p.Text(T(L"Calculator", L"Calculadora"), D2D1::RectF(head.left, head.top, head.right - 72.0f, head.bottom),
           colors_.on_layer1, Font(14.0f, 700.0f));
    if (!calc_history_.empty() || !calc_page_.field.Text().empty()) {
        const D2D1_RECT_F clr = D2D1::RectF(head.right - 70.0f, head.top + 3.0f, head.right, head.bottom - 3.0f);
        p.FillRoundRect(clr, iis::rounding::kFull, IsHover(HotId::CalcClear) ? colors_.layer2_hover : colors_.layer2);
        p.Text(T(L"Clear", L"Limpiar"), clr, colors_.subtext, Font(11.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(clr, HotId::CalcClear);
    }

    // Expression field + live result preview
    const D2D1_RECT_F box = D2D1::RectF(in.left, head.bottom + 6.0f, in.right, head.bottom + 94.0f);
    p.FillRoundRect(box, 16.0f, colors_.layer2);
    p.StrokeRoundRect(box, 16.0f, colors_.primary.WithAlpha(0.35f), 1.0f);
    field_rect_ = D2D1::RectF(box.left + 14.0f, box.top + 10.0f, box.right - 14.0f, box.top + 40.0f);
    calc_page_.field.Render(p, field_rect_, colors_.on_layer2, colors_.subtext, colors_.primary.WithAlpha(0.32f), colors_.primary,
                            T(L"250 * 1.19 + sqrt(144)", L"250 * 1.19 + sqrt(144)"), true);
    AddHot(field_rect_, HotId::Field);
    const std::wstring raw = Trim(calc_page_.field.Text());
    std::wstring live = L"= 0";
    if (!raw.empty()) {
        if (const auto val = loom::core::EvaluateExpression(raw)) {
            live = L"= " + loom::core::FormatNumber(*val);
        } else {
            live = T(L"…", L"…");
        }
    }
    p.Text(live, D2D1::RectF(box.left + 14.0f, box.top + 44.0f, box.right - 14.0f, box.bottom - 8.0f),
           colors_.primary, Font(22.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);

    // Quick function chips
    static constexpr const wchar_t* kChips[6] = {L"sqrt(", L"pi", L"%", L"^2", L"(", L")"};
    const float chip_y = box.bottom + 8.0f;
    const float chip_gap = 5.0f;
    const float chip_w = (in.right - in.left - chip_gap * 5.0f) / 6.0f;
    for (int i = 0; i < 6; ++i) {
        const D2D1_RECT_F cr = D2D1::RectF(in.left + i * (chip_w + chip_gap), chip_y, in.left + i * (chip_w + chip_gap) + chip_w, chip_y + 30.0f);
        p.FillRoundRect(cr, 10.0f, IsHover(HotId::CalcChip, i) ? colors_.secondary_container_hover : colors_.secondary_container);
        p.Text(kChips[i], cr, colors_.on_secondary_container, Font(12.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(cr, HotId::CalcChip, i);
    }

    const D2D1_RECT_F list = D2D1::RectF(in.left, chip_y + 40.0f, in.right, in.bottom);
    calc_page_.view_h = std::max(1.0f, list.bottom - list.top);
    if (calc_history_.empty()) {
        calc_page_.content_h = 0.0f;
        p.Text(T(L"Press Enter to save to history · Click any result to copy",
                 L"Pulsa Enter para guardar en historial · Clic en un resultado para copiar"),
               D2D1::RectF(list.left + 8.0f, list.top + 12.0f, list.right - 8.0f, list.top + 48.0f),
               colors_.subtext, Font(12.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    p.PushRoundMask(list, 10.0f);
    PushHotClip(list);
    float y = list.top - calc_page_.scroll.value;
    float total_h = 0.0f;
    for (size_t i = 0; i < calc_history_.size(); ++i) {
        const D2D1_RECT_F row = D2D1::RectF(list.left, y, list.right, y + 48.0f);
        if (row.bottom >= list.top - 10.0f && row.top <= list.bottom + 10.0f) {
            const bool hov = IsHover(HotId::CalcCopy, static_cast<int>(i));
            p.FillRoundRect(row, 12.0f, hov ? colors_.layer2_hover : colors_.layer2);
            p.Text(calc_history_[i].expr, D2D1::RectF(row.left + 12.0f, row.top + 4.0f, row.right - 12.0f, row.top + 22.0f),
                   colors_.subtext, Font(11.5f));
            p.Text(L"= " + calc_history_[i].result, D2D1::RectF(row.left + 12.0f, row.top + 22.0f, row.right - 12.0f, row.bottom - 4.0f),
                   colors_.on_layer2, Font(15.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
            AddHot(row, HotId::CalcCopy, static_cast<int>(i));
        }
        y += 54.0f;
        total_h += 54.0f;
    }
    calc_page_.content_h = total_h;
    PopHotClip();
    p.PopLayer();
}

void SidebarLeft::DrawClipsPage(Painter& p, D2D1_RECT_F r) {
    const D2D1_RECT_F in = Inset(r, kPagePad, kPagePad);
    const D2D1_RECT_F head = D2D1::RectF(in.left + 4.0f, in.top, in.right - 4.0f, in.top + 32.0f);
    p.Text(T(L"Clipboard history", L"Historial de portapapeles"), D2D1::RectF(head.left, head.top, head.right - 72.0f, head.bottom),
           colors_.on_layer1, Font(14.0f, 700.0f));
    if (!clips_.empty()) {
        const D2D1_RECT_F clr = D2D1::RectF(head.right - 70.0f, head.top + 3.0f, head.right, head.bottom - 3.0f);
        p.FillRoundRect(clr, iis::rounding::kFull, IsHover(HotId::ClipClear) ? colors_.layer2_hover : colors_.layer2);
        p.Text(T(L"Clear", L"Vaciar"), clr, colors_.subtext, Font(11.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(clr, HotId::ClipClear);
    }

    const D2D1_RECT_F list = D2D1::RectF(in.left, head.bottom + 8.0f, in.right, in.bottom);
    clips_page_.view_h = std::max(1.0f, list.bottom - list.top);
    if (clips_.empty()) {
        clips_page_.content_h = 0.0f;
        DrawPlaceholder(p, list, L"content_paste", T(L"Clipboard history", L"Portapapeles"),
                        T(L"Text you copy appears here automatically. Click any item to copy it again.",
                          L"El texto que copies aparecerá aquí automáticamente. Haz clic en uno para volver a copiarlo."));
        return;
    }
    p.PushRoundMask(list, 10.0f);
    PushHotClip(list);
    float y = list.top - clips_page_.scroll.value;
    float total_h = 0.0f;
    const float cw = list.right - list.left;
    for (size_t i = 0; i < clips_.size(); ++i) {
        std::wstring preview = clips_[i];
        if (preview.size() > 140) preview = preview.substr(0, 140) + L"…";
        auto lay = TypeEngine::Get().WrapLayout(preview, Font(12.5f), std::max(80.0f, cw - 54.0f));
        DWRITE_TEXT_METRICS tm{};
        if (lay) lay->GetMetrics(&tm);
        const float ch = std::clamp(tm.height + 20.0f, 44.0f, 92.0f);
        const D2D1_RECT_F card = D2D1::RectF(list.left, y, list.right, y + ch);
        if (card.bottom >= list.top - 20.0f && card.top <= list.bottom + 20.0f) {
            const bool hov = IsHover(HotId::ClipCopy, static_cast<int>(i));
            p.FillRoundRect(card, 12.0f, hov ? colors_.layer2_hover : colors_.layer2);
            if (i == 0) p.StrokeRoundRect(card, 12.0f, colors_.primary.WithAlpha(0.45f), 1.0f);
            p.PushRoundMask(card, 12.0f);
            if (lay) p.DrawLayout(lay.Get(), card.left + 12.0f, card.top + 10.0f, colors_.on_layer2);
            p.PopLayer();
            const D2D1_RECT_F del = D2D1::RectF(card.right - 34.0f, card.top + 7.0f, card.right - 6.0f, card.top + 35.0f);
            AddHot(D2D1::RectF(card.left, card.top, del.left - 2.0f, card.bottom), HotId::ClipCopy, static_cast<int>(i));
            if (IsHover(HotId::ClipDelete, static_cast<int>(i))) p.FillRoundRect(del, iis::rounding::kFull, colors_.error.WithAlpha(0.18f));
            p.Icon(L"close", (del.left + del.right) * 0.5f, Center(del), 16.0f,
                   IsHover(HotId::ClipDelete, static_cast<int>(i)) ? colors_.error : colors_.subtext);
            AddHot(del, HotId::ClipDelete, static_cast<int>(i));
        }
        y += ch + 8.0f;
        total_h += ch + 8.0f;
    }
    clips_page_.content_h = total_h;
    PopHotClip();
    p.PopLayer();
}

void SidebarLeft::DrawTimerPage(Painter& p, D2D1_RECT_F r) {
    const D2D1_RECT_F in = Inset(r, kPagePad, kPagePad);
    p.Text(T(L"Focus timer", L"Temporizador de enfoque"),
           D2D1::RectF(in.left + 4.0f, in.top, in.right - 4.0f, in.top + 32.0f), colors_.on_layer1, Font(14.0f, 700.0f));

    const int rem = TimerRemainingMs();
    const int sec = (rem + 999) / 1000;
    wchar_t tbuf[16]{};
    swprintf_s(tbuf, L"%02d:%02d", sec / 60, sec % 60);
    const float frac = timer_total_ms_ > 0 ? std::clamp(static_cast<float>(rem) / static_cast<float>(timer_total_ms_), 0.0f, 1.0f) : 0.0f;

    const float cx = (in.left + in.right) * 0.5f;
    const float cy = in.top + 152.0f;
    const float ring_r = 84.0f;
    p.Arc(cx, cy, ring_r, 1.0f, colors_.secondary_container, 8.0f);
    if (frac > 0.002f) p.Arc(cx, cy, ring_r, frac, colors_.primary, 8.0f);
    p.Text(tbuf, D2D1::RectF(cx - 80.0f, cy - 26.0f, cx + 80.0f, cy + 16.0f), colors_.on_layer1,
           Font(38.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    p.Text(timer_running_ ? T(L"Running", L"En curso") : (rem == 0 ? T(L"Done!", L"¡Listo!") : T(L"Paused", L"En pausa")),
           D2D1::RectF(cx - 70.0f, cy + 18.0f, cx + 70.0f, cy + 40.0f), colors_.subtext,
           Font(12.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);

    // Preset pills: 1m, 5m, 15m, 25m
    static constexpr int kPresetMin[4] = {1, 5, 15, 25};
    const float py = cy + ring_r + 24.0f;
    const float pgap = 8.0f;
    const float pw = (in.right - in.left - pgap * 3.0f) / 4.0f;
    for (int i = 0; i < 4; ++i) {
        const D2D1_RECT_F pr = D2D1::RectF(in.left + i * (pw + pgap), py, in.left + i * (pw + pgap) + pw, py + 34.0f);
        const bool sel = timer_total_ms_ == kPresetMin[i] * 60 * 1000;
        p.FillRoundRect(pr, iis::rounding::kFull,
                        sel ? colors_.secondary_container : (IsHover(HotId::TimerPreset, i) ? colors_.layer2_hover : colors_.layer2));
        p.Text(std::to_wstring(kPresetMin[i]) + L"m", pr, sel ? colors_.on_secondary_container : colors_.on_layer2,
               Font(12.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        AddHot(pr, HotId::TimerPreset, i);
    }

    // Start / Pause + Reset buttons
    const float by = py + 50.0f;
    const float bw = (in.right - in.left - 10.0f) * 0.5f;
    const D2D1_RECT_F start_r = D2D1::RectF(in.left, by, in.left + bw, by + 42.0f);
    const D2D1_RECT_F reset_r = D2D1::RectF(start_r.right + 10.0f, by, in.right, by + 42.0f);
    p.FillRoundRect(start_r, iis::rounding::kFull,
                    IsHover(HotId::TimerToggle) ? colors_.primary.Mix(colors_.on_primary, 0.88f) : colors_.primary);
    p.Text(timer_running_ ? T(L"Pause", L"Pausar") : T(L"Start", L"Iniciar"), start_r, colors_.on_primary,
           Font(13.5f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    AddHot(start_r, HotId::TimerToggle);

    p.FillRoundRect(reset_r, iis::rounding::kFull, IsHover(HotId::TimerReset) ? colors_.layer2_hover : colors_.layer2);
    p.Text(T(L"Reset", L"Reiniciar"), reset_r, colors_.on_layer2, Font(13.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    AddHot(reset_r, HotId::TimerReset);
}

void SidebarLeft::DrawPlaceholder(Painter& p, D2D1_RECT_F r, const wchar_t* icon, std::wstring_view title,
                                  std::wstring_view description) {
    const float cx = (r.left + r.right) * 0.5f;
    const float cy = Center(r) - 30.0f;
    p.FillCircle(cx, cy - 40.0f, 46.0f, colors_.secondary_container);
    p.Icon(icon, cx, cy - 40.0f, 50.0f, colors_.on_secondary_container, 1.0f);
    p.Text(title, D2D1::RectF(r.left, cy + 18.0f, r.right, cy + 48.0f), colors_.on_layer1,
           Font(iis::font_size::kHuge, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    auto desc = TypeEngine::Get().WrapLayout(description, Font(iis::font_size::kSmall), r.right - r.left - 40.0f,
                                             DWRITE_TEXT_ALIGNMENT_CENTER);
    p.DrawLayout(desc.Get(), r.left + 20.0f, cy + 54.0f, colors_.subtext);
}

void SidebarLeft::DrawStatusPill(Painter& p, float cx, float top,
                                 const std::vector<std::pair<std::wstring, std::wstring>>& items) {
    const FontSpec f = Font(iis::font_size::kSmaller);
    float w = 20.0f;
    for (size_t i = 0; i < items.size(); ++i) {
        w += 20.0f + (items[i].second.empty() ? 0.0f : 4.0f + Painter::TextWidth(items[i].second, f));
        if (i + 1 < items.size()) w += 21.0f;
    }
    const D2D1_RECT_F pill = D2D1::RectF(cx - w * 0.5f, top, cx + w * 0.5f, top + kStatusH);
    p.FillRoundRect(pill, iis::rounding::kNormal - kPagePad, colors_.layer2);
    float x = pill.left + 10.0f;
    for (size_t i = 0; i < items.size(); ++i) {
        p.Icon(items[i].first, x + 10.0f, Center(pill), iis::font_size::kHuge, colors_.subtext);
        x += 20.0f;
        if (!items[i].second.empty()) {
            const float tw = Painter::TextWidth(items[i].second, f);
            p.Text(items[i].second, D2D1::RectF(x + 4.0f, pill.top, x + 4.0f + tw + 1.0f, pill.bottom), colors_.subtext, f);
            x += 4.0f + tw;
        }
        if (i + 1 < items.size()) {
            p.FillRoundRect(D2D1::RectF(x + 9.0f, Center(pill) - 2.0f, x + 13.0f, Center(pill) + 2.0f), 2.0f, colors_.outline_variant);
            x += 21.0f;
        }
    }
}

float SidebarLeft::DrawInput(Painter& p, D2D1_RECT_F area, Page& page, std::wstring_view placeholder, bool ai) {
    // Bottom-up: chips row (AI), the input box, then suggestions and their description.
    const float width = area.right - area.left;
    const float chips_h = 30.0f;
    const float field_w = width - 10.0f - kSendSize - 10.0f;
    const float text_h = std::min(page.field.Measure(field_w), 160.0f);
    const float box_h = std::max(45.0f, text_h + 20.0f) + chips_h + 4.0f;
    const D2D1_RECT_F box = D2D1::RectF(area.left, area.bottom - box_h, area.right, area.bottom);
    p.FillRoundRect(box, iis::rounding::kNormal - kPagePad, colors_.layer2);

    field_rect_ = D2D1::RectF(box.left + 10.0f, box.top + 11.0f, box.left + 10.0f + field_w, box.top + 11.0f + text_h);
    AddHot(Inset(field_rect_, -6.0f, -6.0f), HotId::Field);
    page.field.Render(p, field_rect_, colors_.on_layer2, colors_.subtext, colors_.primary.WithAlpha(0.35f), colors_.primary,
                      placeholder, open_);

    // Send / stop button (ii: arrow_upward, 40 px, colPrimary when there is something to send).
    const bool streaming = ai && stream_ != nullptr;
    const bool can_send = streaming || !Trim(page.field.Text()).empty();
    const D2D1_RECT_F send = D2D1::RectF(box.right - 5.0f - kSendSize, box.top + 4.0f, box.right - 5.0f, box.top + 4.0f + kSendSize);
    p.FillRoundRect(send, iis::rounding::kSmall,
                    can_send ? (IsHover(HotId::Send) ? colors_.primary.Mix(colors_.on_primary, 0.9f) : colors_.primary)
                             : (IsHover(HotId::Send) ? colors_.layer2_hover : colors_.layer2));
    p.Icon(streaming ? L"stop" : L"arrow_upward", (send.left + send.right) * 0.5f, Center(send), 22.0f, can_send ? colors_.on_primary : colors_.subtext, 1.0f);
    AddHot(send, HotId::Send);

    // Chips under the field: model (AI) / board (Anime) and clear.
    const FontSpec cf = Font(iis::font_size::kSmaller);
    float x = box.left + 6.0f;
    const float cy = box.bottom - 4.0f - chips_h * 0.5f;
    auto chip = [&](const wchar_t* icon, const std::wstring& text, HotId id) {
        const float w = 8.0f + 18.0f + (text.empty() ? 0.0f : 4.0f + Painter::TextWidth(text, cf)) + 8.0f;
        const D2D1_RECT_F r = D2D1::RectF(x, cy - 13.0f, x + w, cy + 13.0f);
        if (IsHover(id)) p.FillRoundRect(r, iis::rounding::kSmall, colors_.layer2_hover);
        p.Icon(icon, r.left + 8.0f + 9.0f, cy, 18.0f, colors_.subtext);
        if (!text.empty()) p.Text(text, D2D1::RectF(r.left + 8.0f + 18.0f + 4.0f, r.top, r.right, r.bottom), colors_.subtext, cf);
        AddHot(r, id);
        x += w + 4.0f;
    };
    if (ai) {
        chip(L"neurology", ModelName(model_), HotId::ModelChip);
    } else {
        std::wstring board;
        for (const auto& pr : BooruProviders()) {
            if (provider_ == pr.id) board = pr.name;
        }
        chip(FindBooruProvider(provider_) && FindBooruProvider(provider_)->wallpapers ? L"wallpaper" : L"language", board, HotId::SiteChip);
        chip(nsfw_ ? L"explicit" : L"shield", nsfw_ ? L"NSFW" : T(L"Safe", L"Apto"), HotId::NsfwChip);
    }
    chip(L"delete_sweep", L"", HotId::ClearChip);

    float top = box.top - kPagePad;
    if (!page.suggestions.empty()) {
        // Suggestion chips flow upwards (ii's FlowButtonGroup), description box above them.
        const FontSpec sf = Font(iis::font_size::kSmall);
        std::vector<std::vector<size_t>> rows(1);
        float row_w = 0.0f;
        for (size_t i = 0; i < page.suggestions.size(); ++i) {
            const float w = Painter::TextWidth(page.suggestions[i].label, sf) + 20.0f;
            if (row_w + w > width && !rows.back().empty()) {
                rows.emplace_back();
                row_w = 0.0f;
            }
            rows.back().push_back(i);
            row_w += w + 5.0f;
        }
        const float chip_h = 30.0f;
        top -= rows.size() * (chip_h + 5.0f) - 5.0f;
        float y = top;
        for (const auto& row : rows) {
            float cx2 = area.left;
            for (size_t i : row) {
                const float w = Painter::TextWidth(page.suggestions[i].label, sf) + 20.0f;
                const D2D1_RECT_F r = D2D1::RectF(cx2, y, cx2 + w, y + chip_h);
                const bool sel = static_cast<int>(i) == page.suggestion;
                p.FillRoundRect(r, iis::rounding::kSmall, sel ? colors_.secondary_container_hover : colors_.secondary_container);
                p.Text(page.suggestions[i].label, r, colors_.on_secondary_container, sf, DWRITE_TEXT_ALIGNMENT_CENTER);
                AddHot(r, HotId::Suggestion, static_cast<int>(i));
                cx2 += w + 5.0f;
            }
            y += chip_h + 5.0f;
        }
        const std::wstring& desc = page.suggestions[static_cast<size_t>(page.suggestion)].description;
        if (!desc.empty()) {
            auto layout = TypeEngine::Get().WrapLayout(desc, Font(iis::font_size::kSmaller), width - 20.0f);
            DWRITE_TEXT_METRICS m{};
            if (layout) layout->GetMetrics(&m);
            const float dh = m.height + 14.0f;
            top -= kPagePad + dh;
            const D2D1_RECT_F dr = D2D1::RectF(area.left, top, area.right, top + dh);
            p.FillRoundRect(dr, iis::rounding::kSmall, colors_.layer2);
            p.DrawLayout(layout.Get(), dr.left + 10.0f, dr.top + 7.0f, colors_.on_layer2);
        }
        top -= kPagePad;
    }
    return top;  // bottom edge for the scrolling list
}

void SidebarLeft::DrawAiPage(Painter& p, D2D1_RECT_F page_rect) {
    const D2D1_RECT_F r = Inset(page_rect, kPagePad, kPagePad);
    const float list_bottom = DrawInput(p, r, ai_page_, T(L"Message the model... \"/\" for commands",
                                                          L"Escribe al modelo... \"/\" para comandos"), true);
    const D2D1_RECT_F list = D2D1::RectF(r.left, r.top, r.right, list_bottom);
    const float width = list.right - list.left;

    // Layout pass (heights), then draw the visible part.
    const float base = iis::font_size::kSmall;
    float content = kStatusH + 8.0f;
    std::vector<float> heights(messages_.size());
    for (size_t i = 0; i < messages_.size(); ++i) {
        AiMessage& m = *messages_[i];
        const float text_h = m.text.empty() ? base * 1.6f : m.rich.Layout(width - 2 * kMsgPad, base);
        heights[i] = kMsgPad + kHeaderH + 6.0f + text_h + kMsgPad;
        content += heights[i] + (i ? kMsgSpacing : 0.0f);
    }
    ai_page_.content_h = content;
    ai_page_.view_h = list.bottom - list.top;
    const float max_scroll = std::max(0.0f, content - ai_page_.view_h);
    if (ai_page_.stick_bottom) ai_page_.scroll.SetTarget(max_scroll);
    if (ai_page_.scroll.target > max_scroll) ai_page_.scroll.SetTarget(max_scroll);

    p.PushRoundMask(list, iis::rounding::kSmall);
    PushHotClip(list);
    float y = list.top + kStatusH + 8.0f - ai_page_.scroll.value;
    const RichTextColors rc{colors_.on_layer1, colors_.subtext, colors_.layer2, colors_.on_layer2};
    for (size_t i = 0; i < messages_.size(); ++i) {
        AiMessage& m = *messages_[i];
        const float hgt = heights[i];
        if (i) y += kMsgSpacing;
        if (y + hgt >= list.top && y <= list.bottom) {
            const D2D1_RECT_F card = D2D1::RectF(list.left, y, list.right, y + hgt);
            // Header (ii: colSecondaryContainer, rounding.small): role icon + name + copy.
            const D2D1_RECT_F head = D2D1::RectF(card.left + kMsgPad, card.top + kMsgPad, card.right - kMsgPad,
                                                 card.top + kMsgPad + kHeaderH);
            const bool iface = m.role == AiMessage::Role::Interface;
            p.FillRoundRect(head, iis::rounding::kSmall, iface ? colors_.layer2 : colors_.secondary_container);
            const ColorRgba hf = iface ? colors_.on_layer2 : colors_.on_secondary_container;
            const wchar_t* icon = m.role == AiMessage::Role::User ? L"person" : iface ? L"settings" : L"neurology";
            p.Icon(icon, head.left + 18.0f, Center(head), iis::font_size::kLarger, hf, 1.0f);
            std::wstring name = m.role == AiMessage::Role::User ? T(L"You", L"Tú")
                                : iface ? std::wstring(T(L"Interface", L"Interfaz"))
                                        : ModelName(m.model);
            p.Text(name, D2D1::RectF(head.left + 36.0f, head.top, head.right - 40.0f, head.bottom), hf,
                   Font(iis::font_size::kNormal, 500.0f));
            if (!iface && !m.text.empty()) {
                const D2D1_RECT_F copy = D2D1::RectF(head.right - 32.0f, head.top + 3.0f, head.right - 4.0f, head.bottom - 3.0f);
                if (IsHover(HotId::CopyMessage, static_cast<int>(i))) p.FillRoundRect(copy, iis::rounding::kFull, colors_.secondary_container_hover);
                p.Icon(L"content_copy", (copy.left + copy.right) * 0.5f, Center(copy),
                       iis::font_size::kNormal, hf);
                AddHot(copy, HotId::CopyMessage, static_cast<int>(i));
            }
            const float tx = card.left + kMsgPad, ty = head.bottom + 6.0f;
            if (m.text.empty() && m.pending) {
                // Loading dots
                const ULONGLONG t = GetTickCount64();
                for (int d = 0; d < 3; ++d) {
                    const float phase = std::sin(static_cast<float>(t) / 180.0f - d * 0.8f) * 0.5f + 0.5f;
                    p.FillCircle(tx + 6.0f + d * 12.0f, ty + base * 0.8f, 3.5f, colors_.subtext.WithAlpha(0.35f + 0.65f * phase));
                }
                RequestFrame();
            } else {
                m.rich.Draw(p, tx, ty, rc);
            }
        }
        y += hgt;
    }

    if (messages_.empty()) {
        DrawPlaceholder(p, list, L"neurology", T(L"Large language models", L"Modelos de lenguaje"),
                        T(L"Type /key to get started with Gemini\nCtrl+O to expand the sidebar",
                          L"Escribe /key para empezar con Gemini\nCtrl+O para ensanchar el panel"));
    }

    // Status pill (ii: key, temperature, tokens) floats over the list.
    std::vector<std::pair<std::wstring, std::wstring>> status;
    status.push_back({sys::LoadSecret(kSecretName).empty() ? L"key_off" : L"key", L""});
    wchar_t temp[16];
    swprintf_s(temp, L"%.1f", temperature_);
    status.push_back({L"device_thermostat", temp});
    if (tokens_in_ + tokens_out_ > 0) status.push_back({L"token", std::to_wstring(tokens_in_ + tokens_out_)});
    DrawStatusPill(p, (list.left + list.right) * 0.5f, list.top + 4.0f, status);

    // Scroll-to-bottom button when away from the end.
    if (max_scroll - ai_page_.scroll.value > 40.0f) {
        const D2D1_RECT_F b = D2D1::RectF(list.right - 46.0f, list.bottom - 46.0f, list.right - 6.0f, list.bottom - 6.0f);
        p.FillRoundRect(b, iis::rounding::kFull, IsHover(HotId::ToBottom) ? colors_.secondary_container_hover : colors_.secondary_container);
        p.Icon(L"arrow_downward", (b.left + b.right) * 0.5f, Center(b), 22.0f, colors_.on_secondary_container);
        AddHot(b, HotId::ToBottom);
    }
    PopHotClip();
    p.PopLayer();
}

ID2D1Bitmap1* SidebarLeft::BitmapFor(ID2D1DeviceContext5* ctx, BooruItem& item) {
    if (!item.pixels) return nullptr;
    const uint64_t gen = GpuContext::Get().Generation();
    if (!item.bitmap || item.generation != gen) {
        item.bitmap.Reset();
        item.generation = gen;
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(item.pixels->width), static_cast<UINT32>(item.pixels->height)),
                          item.pixels->pbgra.data(), static_cast<UINT32>(item.pixels->width) * 4, props, &item.bitmap);
    }
    return item.bitmap.Get();
}

void SidebarLeft::DrawAnimePage(Painter& p, D2D1_RECT_F page_rect) {
    const D2D1_RECT_F r = Inset(page_rect, kPagePad, kPagePad);
    const float list_bottom = DrawInput(p, r, anime_page_, T(L"Enter tags, or \"/\" for commands",
                                                             L"Escribe etiquetas, o \"/\" para comandos"), false);
    const D2D1_RECT_F list = D2D1::RectF(r.left, r.top, r.right, list_bottom);
    const float width = list.right - list.left;
    const float avail = width - 2 * kMsgPad;

    // Justified rows (ii's BooruResponse): greedily fill rows while they stay >= 190 px tall.
    struct Row { size_t first, count; float height; };
    std::vector<std::vector<Row>> layouts(booru_.size());
    std::vector<float> heights(booru_.size());
    float content = kStatusH + 8.0f;
    for (size_t ri = 0; ri < booru_.size(); ++ri) {
        BooruResponse& resp = *booru_[ri];
        auto& rows = layouts[ri];
        size_t i = 0;
        while (i < resp.images.size()) {
            float aspect = 0.0f;
            size_t j = i;
            float row_h = 0.0f;
            while (j < resp.images.size()) {
                const float next_aspect = aspect + resp.images[j].data.aspect;
                const float h = (avail - kImageSpacing * static_cast<float>(j - i)) / next_aspect;
                if (h < kMinRowHeight && j > i) break;
                aspect = next_aspect;
                row_h = h;
                ++j;
            }
            rows.push_back({i, j - i, std::min(row_h, 420.0f)});
            i = j;
        }
        float h = kMsgPad + kHeaderH;
        if (!resp.tags.empty()) h += 6.0f + 24.0f;
        if (!resp.message.empty() || resp.loading) {
            auto layout = TypeEngine::Get().WrapLayout(resp.loading ? std::wstring(T(L"Loading...", L"Cargando...")) : resp.message,
                                                       Font(iis::font_size::kSmall), avail);
            DWRITE_TEXT_METRICS m{};
            if (layout) layout->GetMetrics(&m);
            h += 8.0f + m.height;
        }
        for (const Row& row : rows) h += kImageSpacing + row.height;
        if (ri + 1 == booru_.size() && !resp.provider.empty() && !resp.images.empty()) h += 8.0f + 34.0f;
        h += kMsgPad;
        heights[ri] = h;
        content += h + (ri ? kMsgSpacing : 0.0f);
    }
    anime_page_.content_h = content;
    anime_page_.view_h = list.bottom - list.top;
    const float max_scroll = std::max(0.0f, content - anime_page_.view_h);
    if (anime_page_.stick_bottom) anime_page_.scroll.SetTarget(max_scroll);
    if (anime_page_.scroll.target > max_scroll) anime_page_.scroll.SetTarget(max_scroll);

    p.PushRoundMask(list, iis::rounding::kSmall);
    PushHotClip(list);
    float y = list.top + kStatusH + 8.0f - anime_page_.scroll.value;
    for (size_t ri = 0; ri < booru_.size(); ++ri) {
        BooruResponse& resp = *booru_[ri];
        if (ri) y += kMsgSpacing;
        const float hgt = heights[ri];
        if (y + hgt >= list.top && y <= list.bottom) {
            const float x0 = list.left + kMsgPad;
            float cy = y + kMsgPad;
            // Header: provider pill + page pill.
            const FontSpec hf = Font(iis::font_size::kLarge, 500.0f);
            const float pw = Painter::TextWidth(resp.provider_name, hf) + 24.0f;
            const D2D1_RECT_F prov = D2D1::RectF(x0, cy, x0 + pw, cy + kHeaderH);
            p.FillRoundRect(prov, iis::rounding::kSmall, colors_.secondary_container);
            p.Text(resp.provider_name, prov, colors_.on_secondary_container, hf, DWRITE_TEXT_ALIGNMENT_CENTER);
            if (!resp.provider.empty()) {
                const std::wstring page_text = std::wstring(T(L"Page ", L"Página ")) + std::to_wstring(resp.page);
                const FontSpec pf = Font(iis::font_size::kSmaller);
                const float w = Painter::TextWidth(page_text, pf) + 20.0f;
                const D2D1_RECT_F pg = D2D1::RectF(list.right - kMsgPad - w, cy + 4.0f, list.right - kMsgPad, cy + kHeaderH - 4.0f);
                p.FillRoundRect(pg, iis::rounding::kSmall, colors_.layer2);
                p.Text(page_text, pg, colors_.on_layer2, pf, DWRITE_TEXT_ALIGNMENT_CENTER);
            }
            cy += kHeaderH;
            if (!resp.tags.empty()) {
                cy += 6.0f;
                // Tag chips on one line (clipped).
                float tx = x0;
                std::wistringstream in(resp.tags);
                std::wstring tag;
                const FontSpec tf = Font(iis::font_size::kSmaller);
                while (in >> tag) {
                    const float w = Painter::TextWidth(tag, tf) + 16.0f;
                    if (tx + w > list.right - kMsgPad) break;
                    const D2D1_RECT_F tr = D2D1::RectF(tx, cy, tx + w, cy + 24.0f);
                    p.FillRoundRect(tr, iis::rounding::kSmall - 4.0f, colors_.layer2);
                    p.Text(tag, tr, colors_.on_layer2, tf, DWRITE_TEXT_ALIGNMENT_CENTER);
                    tx += w + 4.0f;
                }
                cy += 24.0f;
            }
            if (!resp.message.empty() || resp.loading) {
                auto layout = TypeEngine::Get().WrapLayout(resp.loading ? std::wstring(T(L"Loading...", L"Cargando...")) : resp.message,
                                                           Font(iis::font_size::kSmall), avail);
                DWRITE_TEXT_METRICS m{};
                if (layout) layout->GetMetrics(&m);
                cy += 8.0f;
                p.DrawLayout(layout.Get(), x0, cy, colors_.on_layer1);
                cy += m.height;
            }
            for (const Row& row : layouts[ri]) {
                cy += kImageSpacing;
                float ix = x0;
                for (size_t k = row.first; k < row.first + row.count; ++k) {
                    BooruItem& item = resp.images[k];
                    const float iw = row.height * item.data.aspect;
                    item.rect = D2D1::RectF(ix, cy, ix + iw, cy + row.height);
                    if (item.rect.bottom >= list.top && item.rect.top <= list.bottom) {
                        p.PushRoundMask(item.rect, iis::rounding::kSmall);
                        if (ID2D1Bitmap1* bmp = BitmapFor(p.Ctx(), item)) {
                            p.DrawBitmap(bmp, item.rect);
                        } else {
                            p.FillRect(item.rect, colors_.layer2);
                            p.Icon(item.failed ? L"broken_image" : L"image", (item.rect.left + item.rect.right) * 0.5f,
                                   Center(item.rect), 28.0f, colors_.subtext);
                        }
                        const bool over_set = IsHover(HotId::SetWallpaper, static_cast<int>(ri), static_cast<int>(k));
                        const bool over = over_set || IsHover(HotId::Image, static_cast<int>(ri), static_cast<int>(k));
                        if (over) p.FillRect(item.rect, ColorRgba{0, 0, 0, 0.18f});
                        p.PopLayer();
                        AddHot(item.rect, HotId::Image, static_cast<int>(ri), static_cast<int>(k));
                        if (over && item.rect.right - item.rect.left > 60.0f) {
                            // "Set as wallpaper" in the corner.
                            const D2D1_RECT_F sb = D2D1::RectF(item.rect.right - 38.0f, item.rect.top + 6.0f, item.rect.right - 6.0f, item.rect.top + 38.0f);
                            p.FillRoundRect(sb, iis::rounding::kFull, over_set ? colors_.primary : colors_.layer0.WithAlpha(0.85f));
                            p.Icon(L"wallpaper", (sb.left + sb.right) * 0.5f, Center(sb), 18.0f, over_set ? colors_.on_primary : colors_.on_layer0);
                            AddHot(sb, HotId::SetWallpaper, static_cast<int>(ri), static_cast<int>(k));
                        }
                    }
                    ix += iw + kImageSpacing;
                }
                cy += row.height;
            }
            if (ri + 1 == booru_.size() && !resp.provider.empty() && !resp.images.empty()) {
                cy += 8.0f;
                const std::wstring label = T(L"Next page", L"Página siguiente");
                const FontSpec nf = Font(iis::font_size::kSmall, 500.0f);
                const float w = Painter::TextWidth(label, nf) + 28.0f + 22.0f;
                const D2D1_RECT_F nb = D2D1::RectF(list.right - kMsgPad - w, cy, list.right - kMsgPad, cy + 34.0f);
                p.FillRoundRect(nb, iis::rounding::kFull, IsHover(HotId::NextPage) ? colors_.secondary_container_hover : colors_.secondary_container);
                p.Text(label, D2D1::RectF(nb.left + 14.0f, nb.top, nb.right - 30.0f, nb.bottom), colors_.on_secondary_container, nf);
                p.Icon(L"arrow_forward", nb.right - 22.0f, Center(nb), 20.0f, colors_.on_secondary_container);
                AddHot(nb, HotId::NextPage);
            }
        }
        y += hgt;
    }

    if (booru_.empty()) {
        DrawPlaceholder(p, list, L"photo_library", T(L"Images & wallpapers", L"Imágenes y fondos"),
                        T(L"Type tags to search anime boards or wallpaper sites (Wallhaven, Unsplash, Pexels)\n/mode to switch site · /nsfw for adult images",
                          L"Escribe etiquetas para buscar en boorus de anime o sitios de fondos (Wallhaven, Unsplash, Pexels)\n/mode para cambiar de sitio · /nsfw para imágenes de adultos"));
    }
    std::wstring board;
    for (const auto& pr : BooruProviders()) {
        if (provider_ == pr.id) board = pr.name;
    }
    DrawStatusPill(p, (list.left + list.right) * 0.5f, list.top + 4.0f,
                   {{L"language", board}, {nsfw_ ? L"explicit" : L"shield", nsfw_ ? std::wstring(L"NSFW") : T(L"Safe", L"Apto")}});

    if (max_scroll - anime_page_.scroll.value > 40.0f) {
        const D2D1_RECT_F b = D2D1::RectF(list.right - 46.0f, list.bottom - 46.0f, list.right - 6.0f, list.bottom - 6.0f);
        p.FillRoundRect(b, iis::rounding::kFull, IsHover(HotId::ToBottom) ? colors_.secondary_container_hover : colors_.secondary_container);
        p.Icon(L"arrow_downward", (b.left + b.right) * 0.5f, Center(b), 22.0f, colors_.on_secondary_container);
        AddHot(b, HotId::ToBottom);
    }
    PopHotClip();
    p.PopLayer();
}

} // namespace loom::shell
