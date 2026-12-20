/**
 * Skyrim save-parser ABI adapters.
 *
 * Three thin C functions with C linkage matching GmmSaveParserFnV2 - one per
 * game_id. The packet does the real work; the adapters only:
 *   1. instantiate the right GamebryoSaveGame subclass,
 *   2. hand the parsed SaveInfo to the shared ABI translator
 *      (GamebryoSaveAbi.h) with Skyrim's ".skse" co-save extension,
 *   3. return 0/1 for the engine's parser bridge.
 *
 * Returns 0 on any exception (the engine logs the throw via its bridge
 * wrapper) so a corrupted .ess never crashes the saves scan worker.
 */

#include "SkyrimSESaveGame.h"
#include "SkyrimSaveGame.h"
#include "GamebryoSaveAbi.h"

#include "SkyrimSESaveParser.h"

#include <cstdlib>
#include <cstring>

namespace {

int parse_with(gmm::gamebryo::SaveInfo (*factory)(const char *path,
                                                  const char *game_id),
               const char *path, const char *game_id, GmmSaveDataV2 *out) {
  if (!path || !game_id || !out)
    return 0;
  try {
    auto info             = factory(path, game_id);
    GmmSaveDataV2 *filled = gmm::gamebryo::save_info_to_abi(info, "skse");
    if (!filled)
      return 0;
    *out = *filled;
    // The engine reads char* out of the struct and frees them; zero the
    // source so its free() loop on filled (if any) is a no-op.
    std::memset(filled, 0, sizeof(*filled));
    std::free(filled);
    return 1;
  } catch (...) {
    return 0;
  }
}

gmm::gamebryo::SaveInfo make_skyrim_le(const char *path, const char *game_id) {
  gmm::gamebryo::SkyrimSaveGame s(path, game_id);
  return s.parse();
}

gmm::gamebryo::SaveInfo make_skyrim_se(const char *path, const char *game_id) {
  gmm::gamebryo::SkyrimSESaveGame s(path, game_id);
  return s.parse();
}

}  // namespace

extern "C" int skyrim_save_parser(const char *path, const char *game_id,
                                  GmmSaveDataV2 *out, void * /*user_data*/) {
  return parse_with(&make_skyrim_le, path, game_id, out);
}

extern "C" int skyrimse_save_parser(const char *path, const char *game_id,
                                    GmmSaveDataV2 *out, void * /*user_data*/) {
  return parse_with(&make_skyrim_se, path, game_id, out);
}

extern "C" int skyrimvr_save_parser(const char *path, const char *game_id,
                                    GmmSaveDataV2 *out, void * /*user_data*/) {
  // VR uses the same SE save format (MO2: SkyrimSESaveGame).
  return parse_with(&make_skyrim_se, path, game_id, out);
}

extern "C" GmmSaveOverlayV2 *skyrimse_save_overlay(const GmmSaveDataV2 *save,
                                                   void *user_data) {
  return gmm::gamebryo::gamebryo_save_overlay(save, user_data);
}

#ifdef GMM_EXTENSIONS_V1
namespace {

int parse_counted(GmmSaveParserFnV2 parser, void *user_data, const char *path,
                  const char *game_id, GmmCountedSaveV1 *out) noexcept {
  // Use the registered callback, since the caller's game_id can be an alias.
  if (user_data)
    return 0;
  if (parser == &skyrim_save_parser)
    return gmm::gamebryo::parse_counted_save(&make_skyrim_le, "skse", path,
                                             game_id, out);
  if (parser == &skyrimse_save_parser || parser == &skyrimvr_save_parser)
    return gmm::gamebryo::parse_counted_save(&make_skyrim_se, "skse", path,
                                             game_id, out);
  return 0;
}

}  // namespace

extern "C" const GmmPluginExtensionsV1 *gmm_query_extensions_v1(
    uint32_t version, size_t registration_size, size_t save_size) {
  return gmm::gamebryo::query_extensions<&parse_counted>(
      version, registration_size, save_size);
}
#endif
