#include "tones.h"

#include "loom/sys/secrets.h"

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace loom::shell {

namespace {

constexpr int kRate = 44100;
constexpr double kPi = 3.14159265358979323846;

struct Partial {
    double ratio;  // of the note's frequency
    double amp;
    double decay;  // seconds to fall to 1/e
};

struct Note {
    double start;   // seconds
    double freq;    // Hz
    double amp;
    double attack;  // seconds
    std::vector<Partial> partials;
    double sweep = 1.0;   // frequency multiplier reached over `sweep_s` (water drops)
    double sweep_s = 0.0;
};

std::vector<Partial> Marimba() { return {{1.0, 1.0, 0.45}, {4.0, 0.30, 0.10}, {10.0, 0.06, 0.04}}; }
std::vector<Partial> Bell() { return {{1.0, 1.0, 1.1}, {2.76, 0.45, 0.55}, {5.40, 0.22, 0.30}, {8.93, 0.10, 0.18}}; }
std::vector<Partial> Glass() { return {{1.0, 1.0, 0.9}, {2.0, 0.35, 0.5}, {3.0, 0.12, 0.3}}; }
std::vector<Partial> Soft() { return {{1.0, 1.0, 0.55}, {2.0, 0.12, 0.3}}; }

std::vector<Note> NotesFor(const std::string& id) {
    if (id == "drop") {
        return {{0.00, 760.0, 0.9, 0.002, {{1.0, 1.0, 0.07}}, 2.1, 0.06}, {0.13, 980.0, 0.55, 0.002, {{1.0, 1.0, 0.06}}, 2.0, 0.05}};
    }
    if (id == "bubble") return {{0.00, 1318.5, 0.8, 0.003, Marimba()}, {0.11, 1975.5, 0.7, 0.003, Marimba()}};
    if (id == "bell") return {{0.00, 880.0, 0.8, 0.002, Bell()}};
    if (id == "crystal") return {{0.00, 1568.0, 0.6, 0.006, Glass()}, {0.09, 2349.3, 0.5, 0.006, Glass()}};
    if (id == "arpeggio") {
        return {{0.00, 1046.5, 0.7, 0.003, Marimba()}, {0.07, 1318.5, 0.7, 0.003, Marimba()},
                {0.14, 1568.0, 0.7, 0.003, Marimba()}, {0.21, 2093.0, 0.6, 0.003, Marimba()}};
    }
    if (id == "soft") return {{0.00, 587.3, 0.8, 0.02, Soft()}, {0.16, 880.0, 0.7, 0.02, Soft()}};
    return {};
}

std::vector<int16_t> Render(const std::vector<Note>& notes) {
    double length = 0.0;
    for (const Note& n : notes) {
        double longest = 0.0;
        for (const Partial& p : n.partials) longest = std::max(longest, p.decay);
        length = std::max(length, n.start + longest * 6.0);  // down to ~-52 dB
    }
    std::vector<double> mix(static_cast<size_t>(length * kRate) + 1, 0.0);
    for (const Note& n : notes) {
        double phase[8]{};
        const size_t first = static_cast<size_t>(n.start * kRate);
        for (size_t i = first; i < mix.size(); ++i) {
            const double t = static_cast<double>(i - first) / kRate;
            const double env_attack = n.attack > 0.0 ? std::min(1.0, t / n.attack) : 1.0;
            double f = n.freq;
            if (n.sweep_s > 0.0) f *= std::pow(n.sweep, std::min(1.0, t / n.sweep_s));
            double v = 0.0;
            for (size_t k = 0; k < n.partials.size() && k < 8; ++k) {
                const Partial& p = n.partials[k];
                phase[k] += 2.0 * kPi * f * p.ratio / kRate;
                v += p.amp * std::exp(-t / p.decay) * std::sin(phase[k]);
            }
            mix[i] += n.amp * env_attack * v;
        }
    }
    double peak = 1e-9;
    for (double v : mix) peak = std::max(peak, std::abs(v));
    std::vector<int16_t> out(mix.size());
    const double gain = 0.70 / peak;
    for (size_t i = 0; i < mix.size(); ++i) {
        // A 4 ms fade-out so the end never clicks.
        const double tail = std::min(1.0, static_cast<double>(mix.size() - i) / (0.004 * kRate));
        out[i] = static_cast<int16_t>(std::clamp(mix[i] * gain * tail, -1.0, 1.0) * 32767.0);
    }
    return out;
}

bool WriteWav(const std::wstring& path, const std::vector<int16_t>& samples) {
    const uint32_t data = static_cast<uint32_t>(samples.size() * 2);
    struct Header {
        char riff[4] = {'R', 'I', 'F', 'F'};
        uint32_t size;
        char wave[4] = {'W', 'A', 'V', 'E'};
        char fmt[4] = {'f', 'm', 't', ' '};
        uint32_t fmt_size = 16;
        uint16_t format = 1;  // PCM
        uint16_t channels = 1;
        uint32_t rate = kRate;
        uint32_t byte_rate = kRate * 2;
        uint16_t align = 2;
        uint16_t bits = 16;
        char data_tag[4] = {'d', 'a', 't', 'a'};
        uint32_t data_size;
    } h;
    h.size = 36 + data;
    h.data_size = data;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w1 = 0, w2 = 0;
    const bool ok = WriteFile(f, &h, sizeof(h), &w1, nullptr) && WriteFile(f, samples.data(), data, &w2, nullptr);
    CloseHandle(f);
    return ok && w1 == sizeof(h) && w2 == data;
}

constexpr const wchar_t* kSoundKey = L"AppEvents\\Schemes\\Apps\\.Default\\Notification.Default\\.Current";

} // namespace

const std::vector<ToneDef>& ToneCatalog() {
    static const std::vector<ToneDef> tones = {
        {"drop", L"Drop", L"Gota"},       {"bubble", L"Bubble", L"Burbuja"},    {"bell", L"Little bell", L"Campanita"},
        {"crystal", L"Crystal", L"Cristal"}, {"arpeggio", L"Arpeggio", L"Arpegio"}, {"soft", L"Soft", L"Suave"},
    };
    return tones;
}

std::wstring TonePath(const std::string& id) {
    const std::vector<Note> notes = NotesFor(id);
    if (notes.empty()) return {};
    CreateDirectoryW(sys::LoomDataPath(L"sounds").c_str(), nullptr);
    // Versioned name: a retuned tone gets a new file instead of a stale cached one.
    const std::wstring path = sys::LoomDataPath(L"sounds\\loom-" + std::wstring(id.begin(), id.end()) + L"-1.wav");
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES && !WriteWav(path, Render(notes))) return {};
    return path;
}

void PreviewSound(const std::wstring& wav) {
    if (wav.empty()) return;
    PlaySoundW(wav.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

std::wstring CurrentNotificationSound() {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD bytes = sizeof(buf);
    // RRF_NOEXPAND keeps "%SystemRoot%\..." as written, so restoring it is exact.
    if (RegGetValueW(HKEY_CURRENT_USER, kSoundKey, nullptr, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, buf, &bytes) !=
        ERROR_SUCCESS) {
        return {};
    }
    return buf;
}

bool SetNotificationSound(const std::wstring& wav) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSoundKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    // Same kind Windows uses: expandable only when the path has %variables%.
    const DWORD kind = wav.find(L'%') != std::wstring::npos ? REG_EXPAND_SZ : REG_SZ;
    const LONG r = RegSetValueExW(key, nullptr, 0, kind, reinterpret_cast<const BYTE*>(wav.c_str()),
                                  static_cast<DWORD>((wav.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

} // namespace loom::shell
