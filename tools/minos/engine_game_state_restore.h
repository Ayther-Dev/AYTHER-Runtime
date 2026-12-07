#pragma once

#include "recording_replay_preparation.h"

namespace ayther::minos {

[[nodiscard]] GameStateRestoreOperationResult
restore_engine_game_state(void *session, const std::vector<std::uint8_t> &state);

} // namespace ayther::minos
