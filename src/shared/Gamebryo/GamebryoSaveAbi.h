/**
 * GamebryoSaveAbi - shared GmmSaveDataV2 / overlay builders for the per-game
 * save-parser adapters.
 *
 * Both Bethesda game plugins (SkyrimSpecialEdition, Fallout4) turn a parsed
 * gmm::gamebryo::SaveInfo into the ABI structs the engine consumes. The
 * translation is identical except for the script-extender co-save extension
 * (.skse vs .f4se), so it lives here once instead of being copied per game.
 *
 * Legacy results transfer ownership to the host. Counted results are borrowed
 * until the host calls the corresponding module's release callback.
 */
#pragma once

#include "GamebryoSaveGame.h"

#include "gmm_abi_v2.h"
#if __has_include("gmm_abi_extensions.h")
#include "gmm_abi_extensions.h"
#endif

namespace gmm::gamebryo {

// Translate a parsed SaveInfo into a freshly malloc'd GmmSaveDataV2.
// co_save_ext is the script-extender co-save extension WITHOUT the leading
// dot ("skse", "f4se"); a sibling file with that extension is added to
// all_files when it exists. Caller takes ownership of every char* and the
// top-level struct (the engine frees them after copying the strings into a
// SaveGame). Returns nullptr on allocation failure.
[[nodiscard]] GmmSaveDataV2 *save_info_to_abi(const SaveInfo &info,
                                              const char *co_save_ext) noexcept;

void release_overlay(GmmSaveOverlayV2 *overlay) noexcept;

#ifdef GMM_EXTENSIONS_V1
using SaveFactory = SaveInfo (*)(const char *path, const char *game_id);

int parse_counted_save(SaveFactory factory, const char *co_save_ext,
                       const char *path, const char *game_id,
                       GmmCountedSaveV1 *out) noexcept;
void release_counted_save(GmmCountedSaveV1 *save) noexcept;

// Keep a separate immutable table for each module's parser dispatch.
template <auto Parse>
const GmmPluginExtensionsV1 *query_extensions(uint32_t version,
                                              size_t registration_size,
                                              size_t save_size) noexcept {
  if (version != GMM_EXTENSIONS_V1 ||
      registration_size != sizeof(GmmRegistrationCtxV2) ||
      save_size != sizeof(GmmSaveDataV2))
    return nullptr;
  static constexpr GmmPluginExtensionsV1 table{
      sizeof(GmmPluginExtensionsV1), GMM_EXTENSIONS_V1, Parse,
      &release_counted_save, &release_overlay};
  return &table;
}
#endif

// Generic Gamebryo save overlay: "Save details" + save number / plugin
// counts. Matches GmmSaveOverlayFnV2 so adapters can register it directly.
GmmSaveOverlayV2 *gamebryo_save_overlay(const GmmSaveDataV2 *save,
                                        void *user_data) noexcept;

}  // namespace gmm::gamebryo
