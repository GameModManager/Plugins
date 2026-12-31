#include "GamebryoSaveAbi.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <new>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace gmm::gamebryo {

namespace {

  // The ABI requires malloc-compatible storage for legacy callers. Unwind
  // through the owning guard on failure, before publishing any pointers.
  template <typename T>
  T *allocate(size_t count = 1) {
    auto *p = static_cast<T *>(std::calloc(count, sizeof(T)));
    if (!p)
      throw std::bad_alloc();
    return p;
  }

  void free_save(GmmSaveDataV2 *save) noexcept {
    std::free(save->file_path);
    std::free(save->game_id);
    std::free(save->pc_name);
    std::free(save->pc_location);
    std::free(save->screenshot_rgba);
    for (uint32_t i = 0; i < save->plugin_count; ++i)
      std::free(save->plugins[i]);
    for (uint32_t i = 0; i < save->light_plugin_count; ++i)
      std::free(save->light_plugins[i]);
    for (uint32_t i = 0; i < save->medium_plugin_count; ++i)
      std::free(save->medium_plugins[i]);
    for (uint32_t i = 0; i < save->all_files_count; ++i)
      std::free(save->all_files[i]);
    std::free(save->all_files);
    std::free(save);
  }

  using OwnedSave = std::unique_ptr<GmmSaveDataV2, decltype(&free_save)>;

  // Portable strdup shim - std::strdup is POSIX, not C++; we link
  // everywhere we need it.
  char *str_dup(const char *s) {
    if (!s)
      return nullptr;
    std::size_t n = std::strlen(s);
    char *p       = allocate<char>(n + 1);
    std::memcpy(p, s, n + 1);
    return p;
  }

  // strdup with explicit empty->null mapping (the engine treats null and ""
  // the same when filling SaveGame, but we keep null to mean "absent").
  char *dup_opt(const std::string &s) {
    if (s.empty())
      return nullptr;
    return str_dup(s.c_str());
  }

  // Always-non-null strdup: empty input -> empty allocation (the engine
  // handles both the same way but this avoids spurious nulls for
  // file_path/game_id which are never optional).
  char *dup_str(const std::string &s) {
    return str_dup(s.empty() ? "" : s.c_str());
  }

  // Only the legacy view is capped. Large light-plugin lists are common.
  void fill_plugin_array(const std::vector<std::string> &src, char **dst,
                         uint32_t &count) {
    count = 0;
    for (const auto &s : src) {
      if (count >= GMM_SAVE_MAX_PLUGINS)
        break;
      dst[count++] = str_dup(s.c_str());
    }
  }

}  // namespace

GmmSaveDataV2 *save_info_to_abi(const SaveInfo &info,
                                const char *co_save_ext) noexcept try {
  OwnedSave out(allocate<GmmSaveDataV2>(), &free_save);
  out->file_path     = dup_str(info.file_path.string());
  out->game_id       = dup_str(info.game_id);
  out->creation_time = info.creation_time;
  out->pc_name       = dup_opt(info.pc_name);
  out->pc_level      = static_cast<int32_t>(info.pc_level);
  out->pc_location   = dup_opt(info.pc_location);
  out->save_number   = info.save_number;
  fill_plugin_array(info.plugins, out->plugins, out->plugin_count);
  fill_plugin_array(info.light_plugins, out->light_plugins, out->light_plugin_count);
  fill_plugin_array(info.medium_plugins, out->medium_plugins,
                    out->medium_plugin_count);

  // -- v2.1 screenshot (SAVE_SCREENSHOT) --
  // The packet stores either w*h*4 (SE save game version >= 12, and every
  // FO4 save) or w*h*3 (LE) raw pixels. The ABI requires RGBA, so LE has to
  // be expanded with an opaque alpha. Empty or mismatched -> leave nulled
  // (calloc).
  const int w = info.screenshot_width;
  const int h = info.screenshot_height;
  if (w > 0 && h > 0 && static_cast<size_t>(w) <= SIZE_MAX / 4 / h) {
    const size_t wh  = static_cast<size_t>(w) * h;
    const size_t src = info.screenshot.size();
    if (src == wh * 4 || src == wh * 3) {
      auto *rgba = allocate<uint8_t>(wh * 4);
      out->screenshot_rgba   = rgba;
      out->screenshot_size   = wh * 4;
      out->screenshot_width  = w;
      out->screenshot_height = h;
      if (src == wh * 4) {
        std::memcpy(rgba, info.screenshot.data(), src);
      } else {
        for (size_t i = 0; i < wh; ++i) {
          std::memcpy(rgba + i * 4, info.screenshot.data() + i * 3, 3);
          rgba[i * 4 + 3] = 0xFF;
        }
      }
    }
  }

  // -- v2.1 all_files (SAVE_ALL_FILES) --
  // The save itself plus its script-extender co-save when one exists
  // (SKSE/F4SE - the caller names the extension).
  std::vector<std::string> files;
  files.push_back(info.file_path.string());
  if (co_save_ext && *co_save_ext && info.file_path.has_extension()) {
    auto co = info.file_path;
    co.replace_extension(std::string(".") + co_save_ext);
    std::error_code ec;
    if (std::filesystem::exists(co, ec))
      files.push_back(co.string());
  }
  out->all_files = allocate<char *>(files.size());
  for (const auto &file : files)
    out->all_files[out->all_files_count++] = str_dup(file.c_str());

  return out.release();
} catch (...) {
  return nullptr;
}

#ifdef GMM_EXTENSIONS_V1
namespace {

  // Move the original vectors into stable storage before taking c_str()
  // pointers. The legacy view has its own copies of the first 256 entries.
  struct CountedList {
    std::vector<std::string> names;
    std::vector<const char *> items;

    explicit CountedList(std::vector<std::string> &&source)
        : names(std::move(source)) {
      items.reserve(names.size());
      for (const auto &name : names)
        items.push_back(name.c_str());
    }

    GmmStringListV1 view() const noexcept { return {items.data(), items.size()}; }
  };

  struct CountedSaveOwner {
    OwnedSave legacy;
    CountedList plugins;
    CountedList light;
    CountedList medium;
  };

}  // namespace

int parse_counted_save(SaveFactory factory, const char *co_save_ext,
                       const char *path, const char *game_id,
                       GmmCountedSaveV1 *out) noexcept try {
  if (!factory || !path || !game_id || !out || out->struct_size < sizeof(*out))
    return 0;
  auto info = factory(path, game_id);
  OwnedSave legacy(save_info_to_abi(info, co_save_ext), &free_save);
  if (!legacy)
    return 0;

  // Publish only after every allocation succeeds. On failure the host can
  // release its untouched zero-initialized result.
  auto *owner = new CountedSaveOwner{
      std::move(legacy), CountedList(std::move(info.plugins)),
      CountedList(std::move(info.light_plugins)),
      CountedList(std::move(info.medium_plugins))};
  out->legacy         = *owner->legacy;
  out->plugins        = owner->plugins.view();
  out->light_plugins  = owner->light.view();
  out->medium_plugins = owner->medium.view();
  out->flags          = 0;
  out->owner          = owner;
  return 1;
} catch (...) {
  return 0;
}

void release_counted_save(GmmCountedSaveV1 *save) noexcept {
  if (!save || save->struct_size < sizeof(*save))
    return;
  delete static_cast<CountedSaveOwner *>(save->owner);
  *save = {};
}
#endif

void release_overlay(GmmSaveOverlayV2 *overlay) noexcept {
  if (!overlay)
    return;
  for (uint32_t i = 0; i < overlay->kv_count; ++i) {
    std::free(overlay->kv_keys[i]);
    std::free(overlay->kv_values[i]);
  }
  std::free(overlay->kv_keys);
  std::free(overlay->kv_values);
  std::free(overlay->title);
  std::free(overlay->subtitle);
  std::free(overlay);
}

GmmSaveOverlayV2 *gamebryo_save_overlay(const GmmSaveDataV2 *save,
                                        void * /*user_data*/) noexcept try {
  if (!save)
    return nullptr;
  // Build kv rows: save number, plugin count, light plugin count.
  char num[32];
  std::snprintf(num, sizeof(num), "%u", save->save_number);
  // The legacy overlay sees just the fixed arrays, even when the host
  // holds a complete counted save. A full array gives only a lower bound.
  auto format_count = [](char (&text)[32], uint32_t count) {
    std::snprintf(text, sizeof(text), "%u%s", count,
                  count == GMM_SAVE_MAX_PLUGINS ? "+" : "");
  };
  char pc[32];
  format_count(pc, save->plugin_count);
  char lpc[32];
  format_count(lpc, save->light_plugin_count);
  const char *keys[3]   = {"Save #", "Plugins", "Light plugins"};
  const char *values[3] = {num, pc, lpc};

  std::unique_ptr<GmmSaveOverlayV2, decltype(&release_overlay)> ov(
      allocate<GmmSaveOverlayV2>(), &release_overlay);
  ov->title = str_dup("Save details");
  if (save->pc_name)
    ov->subtitle = str_dup(save->pc_name);
  ov->kv_keys   = allocate<char *>(3);
  ov->kv_values = allocate<char *>(3);
  // Both arrays are zero-initialized, including an unfinished row.
  ov->kv_count = 3;
  for (int i = 0; i < 3; ++i) {
    ov->kv_keys[i]   = str_dup(keys[i]);
    ov->kv_values[i] = str_dup(values[i]);
  }
  return ov.release();
} catch (...) {
  return nullptr;
}

}  // namespace gmm::gamebryo
