// Copyright 2023 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoCommon/Assets/CustomAssetLoader.h"

#include <vector>

#include "Common/Logging/Log.h"
#include "Common/MemoryUtil.h"
#include "VideoCommon/Assets/CustomAssetLibrary.h"

namespace VideoCommon
{
void CustomAssetLoader::Init()
{
  m_asset_monitor_thread_shutdown.Clear();

  const size_t sys_mem = Common::MemPhysical();
  const size_t recommended_min_mem = 2 * size_t(1024 * 1024 * 1024);
  // keep 2GB memory for system stability if system RAM is 4GB+ - use half of memory in other cases
  m_max_memory_available =
      (sys_mem / 2 < recommended_min_mem) ? (sys_mem / 2) : (sys_mem - recommended_min_mem);

  m_asset_monitor_thread = std::thread([this]() {
    Common::SetCurrentThreadName("Asset monitor");
    while (true)
    {
      if (m_asset_monitor_thread_shutdown.IsSet())
      {
        break;
      }

      std::this_thread::sleep_for(TIME_BETWEEN_ASSET_MONITOR_CHECKS);

      ReloadChangedAssets();
    }
  });

  m_asset_load_thread.Reset("Custom Asset Loader", [this](std::weak_ptr<CustomAsset> asset) {
    if (auto ptr = asset.lock())
    {
      if (ptr->Load() && !StartTracking(ptr))
      {
        ERROR_LOG_FMT(VIDEO, "Failed to load asset {} because there was not enough memory.",
                      ptr->GetAssetId());
      }
    }
  });
}

void CustomAssetLoader::Shutdown()
{
  m_asset_load_thread.Shutdown(true);

  m_asset_monitor_thread_shutdown.Set();
  m_asset_monitor_thread.join();

  // Assets can outlive this session. Forget them so that they can't affect the next one.
  std::lock_guard lk(m_asset_load_lock);
  m_game_textures.clear();
  m_pixel_shaders.clear();
  m_materials.clear();
  m_tracked_assets.clear();
  m_total_bytes_loaded = 0;
}

void CustomAssetLoader::ReloadChangedAssets()
{
  std::vector<std::weak_ptr<CustomAsset>> assets;
  {
    std::lock_guard lk(m_asset_load_lock);
    assets.reserve(m_tracked_assets.size());
    for (const auto& [key, tracked] : m_tracked_assets)
      assets.push_back(tracked.asset);
  }

  // This thread can end up with the last reference to an asset, which deletes it here. That's only
  // safe without the lock and without an iterator into the tracked assets.
  for (const auto& asset : assets)
  {
    if (const auto ptr = asset.lock())
    {
      if (ptr->GetLastWriteTime() > ptr->GetLastLoadedTime() && ptr->Load())
        UpdateTrackedSize(*ptr);
    }
  }
}

bool CustomAssetLoader::StartTracking(const std::shared_ptr<CustomAsset>& asset)
{
  const std::size_t bytes = asset->GetByteSizeInMemory();
  std::lock_guard lk(m_asset_load_lock);
  if (m_max_memory_available < m_total_bytes_loaded + bytes)
    return false;

  if (m_tracked_assets.try_emplace(asset.get(), TrackedAsset{asset, bytes}).second)
    m_total_bytes_loaded += bytes;
  return true;
}

void CustomAssetLoader::StopTracking(const CustomAsset* asset)
{
  std::lock_guard lk(m_asset_load_lock);
  const auto it = m_tracked_assets.find(asset);
  if (it == m_tracked_assets.end())
    return;

  m_total_bytes_loaded -= it->second.bytes;
  m_tracked_assets.erase(it);
}

void CustomAssetLoader::UpdateTrackedSize(const CustomAsset& asset)
{
  const std::size_t bytes = asset.GetByteSizeInMemory();
  std::lock_guard lk(m_asset_load_lock);
  const auto it = m_tracked_assets.find(&asset);
  if (it == m_tracked_assets.end())
    return;

  m_total_bytes_loaded = m_total_bytes_loaded - it->second.bytes + bytes;
  it->second.bytes = bytes;
}

CustomAssetLoader::MemoryUsage CustomAssetLoader::GetMemoryUsage() const
{
  std::lock_guard lk(m_asset_load_lock);
  return {m_tracked_assets.size(), m_total_bytes_loaded};
}

std::shared_ptr<GameTextureAsset>
CustomAssetLoader::LoadGameTexture(const CustomAssetLibrary::AssetID& asset_id,
                                   std::shared_ptr<CustomAssetLibrary> library)
{
  return LoadOrCreateAsset<GameTextureAsset>(asset_id, m_game_textures, std::move(library));
}

std::shared_ptr<PixelShaderAsset>
CustomAssetLoader::LoadPixelShader(const CustomAssetLibrary::AssetID& asset_id,
                                   std::shared_ptr<CustomAssetLibrary> library)
{
  return LoadOrCreateAsset<PixelShaderAsset>(asset_id, m_pixel_shaders, std::move(library));
}

std::shared_ptr<MaterialAsset>
CustomAssetLoader::LoadMaterial(const CustomAssetLibrary::AssetID& asset_id,
                                std::shared_ptr<CustomAssetLibrary> library)
{
  return LoadOrCreateAsset<MaterialAsset>(asset_id, m_materials, std::move(library));
}
}  // namespace VideoCommon
