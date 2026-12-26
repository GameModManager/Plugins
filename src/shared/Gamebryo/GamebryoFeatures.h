/* GamebryoFeatures.h - structured game-feature data shared by the Gamebryo
 * game plugins. Header only: it uses nothing but the registration table.
 *
 * Without these, Core cannot find the game's INI, so per-profile local saves,
 * archive invalidation, profile INIs and the archive list silently do nothing.
 */
#pragma once

#include "gmm_abi_v2.h"

#include <cstddef>

namespace gmm_gamebryo {

/* `ini_file` is the game's main INI under My Games (e.g. "Skyrim.ini"). */
inline void register_features(GmmRegistrationCtxV2* raw, const char* ini_file) {
  if (!raw || !raw->register_game_feature_data)
    return;

  /* Where the game keeps saves and the INI that records the location. */
  {
    const char* keys[]   = {"saves_subpath", "ini_file"};
    const char* values[] = {"Saves", ini_file};
    raw->register_game_feature_data(raw, "local_savegames", 0, keys, values, 2);
  }

  /* Standalone archives (no same-named plugin) are listed in
   * [Archive] sResourceArchiveList2. Core appends the profile's archives to
   * what the INI already lists, so vanilla archives are never dropped. */
  {
    const char* keys[]   = {"archive_list_section", "archive_list_key"};
    const char* values[] = {"Archive", "sResourceArchiveList2"};
    raw->register_game_feature_data(raw, "data_archives", 0, keys, values, 2);
  }
}

}  // namespace gmm_gamebryo
