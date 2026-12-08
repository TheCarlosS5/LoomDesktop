#pragma once
// Notification tones: short chimes Loom synthesizes itself (in the spirit of a phone's
// notification sounds, not copies of any), and setting one as Windows' notification sound.

#include <string>
#include <vector>

namespace loom::shell {

struct ToneDef {
    const char* id;
    const wchar_t* en;
    const wchar_t* es;
};

/// Loom's tones, in display order.
const std::vector<ToneDef>& ToneCatalog();

/// The tone's WAV in Loom's data folder (`sounds\<id>.wav`), written the first time it is asked for.
/// Empty for an unknown id.
std::wstring TonePath(const std::string& id);

/// Plays a WAV file once (asynchronous; silence if it can't be read).
void PreviewSound(const std::wstring& wav);

/// The sound Windows plays for notifications now (HKCU\AppEvents\...\Notification.Default\.Current).
std::wstring CurrentNotificationSound();

/// Sets Windows' notification sound to `wav` (an empty string means no sound).
bool SetNotificationSound(const std::wstring& wav);

} // namespace loom::shell
