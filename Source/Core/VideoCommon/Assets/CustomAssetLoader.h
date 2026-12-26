// Copyright 2023 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

#include "Common/Flag.h"
#include "Common/WorkQueueThread.h"
#include "VideoCommon/Assets/CustomAsset.h"
#include "VideoCommon/Assets/MaterialAsset.h"
#include "VideoCommon/Assets/ShaderAsset.h"
#include "VideoCommon/Assets/TextureAsset.h"

namespace VideoCommon
{
// This class is responsible for loading data asynchronously when requested
// and watches that data asynchronously reloading it if it changes
class CustomAssetLoader
{
public:
  CustomAssetLoader() = default;
  ~CustomAssetLoader() = default;
  CustomAssetLoader(const CustomAssetLoader&) = delete;
  CustomAssetLoader(CustomAssetLoader&&) = delete;
  CustomAssetLoader& operator=(const CustomAssetLoader&) = delete;
  CustomAssetLoader& operator=(CustomAssetLoader&&) = delete;

  void Init();
  void Shutdown();

  // The following Load* functions will load or create an asset associated
  // with the given asset id
  // Loads happen asynchronously where the data will be set now or in the future
  // Callees are expected to query the underlying data with 'GetData()'
  // from the 'CustomLoadableAsset' class to determine if the data is ready for use
  std::shared_ptr<GameTextureAsset> LoadGameTexture(const CustomAssetLibrary::AssetID& asset_id,
                                                    std::shared_ptr<CustomAssetLibrary> library);

  std::shared_ptr<PixelShaderAsset> LoadPixelShader(const CustomAssetLibrary::AssetID& asset_id,
                                                    std::shared_ptr<CustomAssetLibrary> library);

  std::shared_ptr<MaterialAsset> LoadMaterial(const CustomAssetLibrary::AssetID& asset_id,
                                              std::shared_ptr<CustomAssetLibrary> library);

  struct MemoryUsage
  {
    std::size_t assets = 0;
    std::size_t bytes = 0;
  };

  // Returns the number and total size of the loaded assets that are being watched for changes
  MemoryUsage GetMemoryUsage() const;

private:
  // TODO C++20: use a 'derived_from' concept against 'CustomAsset' when available
  template <typename AssetType>
  std::shared_ptr<AssetType>
  LoadOrCreateAsset(const CustomAssetLibrary::AssetID& asset_id,
                    std::map<CustomAssetLibrary::AssetID, std::weak_ptr<AssetType>>& asset_map,
                    std::shared_ptr<CustomAssetLibrary> library)
  {
    std::lock_guard lk(m_asset_load_lock);
    auto [it, inserted] = asset_map.try_emplace(asset_id);
    if (!inserted)
    {
      auto shared = it->second.lock();
      if (shared)
        return shared;
    }
    const auto deleter = [this](AssetType* a) {
      StopTracking(a);
      delete a;
    };
    std::shared_ptr<AssetType> ptr(new AssetType(std::move(library), asset_id), deleter);
    it->second = ptr;
    m_asset_load_thread.Push(it->second);
    return ptr;
  }

  // Adds a loaded asset to the memory total and starts watching it for changes.
  // Returns false if there is not enough memory left.
  bool StartTracking(const std::shared_ptr<CustomAsset>& asset);

  // Removes an asset that is about to be deleted. Does nothing if the asset isn't tracked.
  void StopTracking(const CustomAsset* asset);

  // Updates the memory total after a tracked asset was loaded again
  void UpdateTrackedSize(const CustomAsset& asset);

  void ReloadChangedAssets();

  static constexpr auto TIME_BETWEEN_ASSET_MONITOR_CHECKS = std::chrono::milliseconds{500};

  std::map<CustomAssetLibrary::AssetID, std::weak_ptr<GameTextureAsset>> m_game_textures;
  std::map<CustomAssetLibrary::AssetID, std::weak_ptr<PixelShaderAsset>> m_pixel_shaders;
  std::map<CustomAssetLibrary::AssetID, std::weak_ptr<MaterialAsset>> m_materials;
  std::thread m_asset_monitor_thread;
  Common::Flag m_asset_monitor_thread_shutdown;

  std::size_t m_total_bytes_loaded = 0;
  std::size_t m_max_memory_available = 0;

  struct TrackedAsset
  {
    std::weak_ptr<CustomAsset> asset;
    std::size_t bytes = 0;
  };

  // The key is the object and not the asset id. A new asset can be created with the id of an asset
  // that is still being deleted. The two must not replace or remove each other's entry.
  std::map<const CustomAsset*, TrackedAsset> m_tracked_assets;

  // Protects everything above that isn't a thread. The last reference to an asset can be released
  // on any thread and the deleter takes this lock, so never release a reference while holding it.
  mutable std::mutex m_asset_load_lock;
  Common::WorkQueueThread<std::weak_ptr<CustomAsset>> m_asset_load_thread;
};
}  // namespace VideoCommon
