#pragma once

namespace loom::sys {

enum class PowerAction { Lock, Sleep, Restart, Shutdown, SignOut };

/// Windows' own power actions, as Start runs them (no confirmation).
void RunPowerAction(PowerAction action);

} // namespace loom::sys
