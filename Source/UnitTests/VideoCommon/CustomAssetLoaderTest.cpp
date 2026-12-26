// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <atomic>
#include <chrono>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "Common/Event.h"
#include "VideoCommon/Assets/CustomAssetLibrary.h"
#include "VideoCommon/Assets/CustomAssetLoader.h"

using namespace std::chrono_literals;
using VideoCommon::CustomAssetLibrary;
using VideoCommon::CustomAssetLoader;

namespace
{
constexpr auto TIMEOUT = 10s;

// Serves assets of a chosen size. The monitor thread asks for the write time of each asset it
// visits, which lets a test act at that exact moment.
class FakeLibrary final : public CustomAssetLibrary
{
public:
  using VisitFunction = std::function<void(const AssetID&)>;

  void Set(const AssetID& id, std::size_t bytes, int version = 1)
  {
    std::lock_guard lk(m_lock);
    m_info[id] = {bytes, TimeType{std::chrono::hours{version}}};
  }

  void OnVisit(VisitFunction function)
  {
    std::lock_guard lk(m_lock);
    m_on_visit = std::move(function);
  }

  LoadInfo LoadTexture(const AssetID& id, VideoCommon::TextureData* data) override
  {
    data->m_type = VideoCommon::TextureData::Type::Type_Texture2D;
    data->m_texture.m_slices.resize(1);
    data->m_texture.m_slices[0].m_levels.resize(1);
    return Load(id);
  }
  LoadInfo LoadPixelShader(const AssetID& id, VideoCommon::PixelShaderData*) override
  {
    return Load(id);
  }
  LoadInfo LoadMaterial(const AssetID& id, VideoCommon::MaterialData*) override { return Load(id); }

  TimeType GetLastAssetWriteTime(const AssetID& id) const override
  {
    VisitFunction on_visit;
    TimeType time;
    {
      std::lock_guard lk(m_lock);
      on_visit = m_on_visit;
      time = m_info.at(id).m_load_time;
    }
    if (on_visit)
      on_visit(id);
    return time;
  }

private:
  LoadInfo Load(const AssetID& id) const
  {
    std::lock_guard lk(m_lock);
    return m_info.at(id);
  }

  mutable std::mutex m_lock;
  std::map<AssetID, LoadInfo> m_info;
  VisitFunction m_on_visit;
};

class CustomAssetLoaderTest : public testing::Test
{
protected:
  void SetUp() override { m_loader.Init(); }
  void TearDown() override
  {
    m_library->OnVisit({});
    m_loader.Shutdown();
  }

  static bool WaitUntil(const std::function<bool()>& condition)
  {
    const auto deadline = std::chrono::steady_clock::now() + TIMEOUT;
    while (!condition())
    {
      if (std::chrono::steady_clock::now() > deadline)
        return false;
      std::this_thread::sleep_for(1ms);
    }
    return true;
  }

  bool WaitForUsage(std::size_t assets, std::size_t bytes)
  {
    const bool result = WaitUntil([&] {
      const auto usage = m_loader.GetMemoryUsage();
      return usage.assets == assets && usage.bytes == bytes;
    });
    const auto usage = m_loader.GetMemoryUsage();
    EXPECT_EQ(usage.assets, assets);
    EXPECT_EQ(usage.bytes, bytes);
    return result;
  }

  auto LoadTexture(const std::string& id) { return m_loader.LoadGameTexture(id, m_library); }

  // Declared before the loader so that it's still valid while the loader is destroyed
  std::shared_ptr<FakeLibrary> m_library = std::make_shared<FakeLibrary>();
  CustomAssetLoader m_loader;
};
}  // namespace

TEST_F(CustomAssetLoaderTest, MonitorCanReleaseTheLastOwnerOfEveryAssetItVisits)
{
  constexpr std::size_t COUNT = 64;
  std::map<std::string, std::shared_ptr<VideoCommon::GameTextureAsset>> owners;
  for (std::size_t i = 0; i < COUNT; ++i)
  {
    const auto id = std::to_string(i);
    m_library->Set(id, 10);
    owners[id] = LoadTexture(id);
  }
  ASSERT_TRUE(WaitForUsage(COUNT, COUNT * 10));

  // The monitor holds a temporary reference during this call, so its own release is the last one
  std::mutex lock;
  std::multiset<std::string> visits;
  m_library->OnVisit([&](const std::string& id) {
    std::lock_guard lk(lock);
    visits.insert(id);
    owners.at(id).reset();
  });

  EXPECT_TRUE(WaitForUsage(0, 0));
  m_library->OnVisit({});
  std::lock_guard lk(lock);
  EXPECT_EQ(visits.size(), COUNT);
  for (const auto& [id, owner] : owners)
    EXPECT_EQ(visits.count(id), 1u) << id;
}

TEST_F(CustomAssetLoaderTest, ReleaseAndLoadDoNotWaitForTheMonitor)
{
  m_library->Set("visited", 10);
  m_library->Set("released", 20);
  m_library->Set("new", 40);
  const auto visited = LoadTexture("visited");
  auto released = LoadTexture("released");
  ASSERT_TRUE(WaitForUsage(2, 30));

  struct State
  {
    Common::Event in_visit, resume;
    std::atomic<bool> once = false;
    std::atomic<bool> resumed_in_time = false;
  };
  const auto state = std::make_shared<State>();
  m_library->OnVisit([state](const std::string&) {
    if (state->once.exchange(true))
      return;
    state->in_visit.Set();
    state->resumed_in_time = state->resume.WaitFor(TIMEOUT);
  });
  ASSERT_TRUE(state->in_visit.WaitFor(TIMEOUT));

  // The monitor is now stuck in a slow file system call. The game must be able to carry on.
  released.reset();
  const auto created = LoadTexture("new");
  EXPECT_TRUE(WaitUntil([&] { return created->GetByteSizeInMemory() == 40; }));
  state->resume.Set();
  EXPECT_TRUE(WaitUntil([&] { return state->resumed_in_time.load(); }));
  EXPECT_TRUE(WaitForUsage(2, 50));
}

TEST_F(CustomAssetLoaderTest, SameIdOfAnotherTypeIsTrackedSeparately)
{
  m_library->Set("shared", 10);
  auto texture = LoadTexture("shared");
  auto material = m_loader.LoadMaterial("shared", m_library);
  ASSERT_TRUE(WaitForUsage(2, 20));

  texture.reset();
  EXPECT_TRUE(WaitForUsage(1, 10));

  // The remaining asset must still be watched
  m_library->Set("shared", 15, 2);
  EXPECT_TRUE(WaitForUsage(1, 15));
  material.reset();
  EXPECT_TRUE(WaitForUsage(0, 0));
}

TEST_F(CustomAssetLoaderTest, ReusedIdKeepsTheNewestAssetTracked)
{
  m_library->Set("reused", 10);

  // Overlap the deletion of one asset with the creation of its replacement
  constexpr int ROUNDS = 20000;
  std::vector<std::thread> threads;
  for (int i = 0; i < 4; ++i)
  {
    threads.emplace_back([&] {
      for (int round = 0; round < ROUNDS; ++round)
        LoadTexture("reused").reset();
    });
  }
  for (auto& thread : threads)
    thread.join();

  auto last = LoadTexture("reused");
  EXPECT_TRUE(WaitForUsage(1, 10));
  EXPECT_EQ(LoadTexture("reused"), last);
  m_library->Set("reused", 25, 2);
  EXPECT_TRUE(WaitForUsage(1, 25));
  last.reset();
  EXPECT_TRUE(WaitForUsage(0, 0));
}

TEST_F(CustomAssetLoaderTest, OnlyBytesThatWereAddedAreSubtracted)
{
  constexpr std::size_t TOO_LARGE = std::numeric_limits<std::size_t>::max() / 2;
  m_library->Set("kept", 100);
  m_library->Set("too large", TOO_LARGE);
  m_library->Set("missing", 0);

  const auto kept = LoadTexture("kept");
  auto too_large = LoadTexture("too large");
  auto missing = LoadTexture("missing");
  ASSERT_TRUE(WaitUntil([&] { return too_large->GetByteSizeInMemory() == TOO_LARGE; }));
  // The assets load in order, so this one shows that the other two are finished
  m_library->Set("marker", 1);
  auto marker = LoadTexture("marker");
  EXPECT_TRUE(WaitForUsage(2, 101));

  too_large.reset();
  missing.reset();
  marker.reset();
  EXPECT_TRUE(WaitForUsage(1, 100));

  // An incorrect total would leave no memory for this
  m_library->Set("next", 50);
  const auto next = LoadTexture("next");
  EXPECT_TRUE(WaitForUsage(2, 150));
}

TEST_F(CustomAssetLoaderTest, ReloadUpdatesTheSize)
{
  m_library->Set("grows", 10);
  m_library->Set("shrinks", 100);
  auto grows = LoadTexture("grows");
  auto shrinks = LoadTexture("shrinks");
  ASSERT_TRUE(WaitForUsage(2, 110));

  m_library->Set("grows", 70, 2);
  m_library->Set("shrinks", 5, 2);
  EXPECT_TRUE(WaitForUsage(2, 75));

  // A file that can't be read keeps the last good data and its size
  m_library->Set("grows", 0, 3);
  m_library->Set("shrinks", 6, 3);
  EXPECT_TRUE(WaitForUsage(2, 76));

  grows.reset();
  EXPECT_TRUE(WaitForUsage(1, 6));
  shrinks.reset();
  EXPECT_TRUE(WaitForUsage(0, 0));
}

TEST_F(CustomAssetLoaderTest, AssetsThatOutliveShutdownDoNotAffectTheNextSession)
{
  m_library->Set("asset", 10);
  m_library->Set("other", 20);
  auto old_asset = LoadTexture("asset");
  auto old_other = LoadTexture("other");
  ASSERT_TRUE(WaitForUsage(2, 30));

  m_loader.Shutdown();
  EXPECT_TRUE(WaitForUsage(0, 0));
  old_other.reset();
  EXPECT_TRUE(WaitForUsage(0, 0));

  m_loader.Init();
  auto new_asset = LoadTexture("asset");
  EXPECT_NE(new_asset, old_asset);
  EXPECT_TRUE(WaitForUsage(1, 10));
  old_asset.reset();
  EXPECT_TRUE(WaitForUsage(1, 10));

  m_library->Set("asset", 30, 2);
  EXPECT_TRUE(WaitForUsage(1, 30));
  new_asset.reset();
  EXPECT_TRUE(WaitForUsage(0, 0));
}

TEST_F(CustomAssetLoaderTest, ShutdownDuringLoadsAndReleases)
{
  for (int session = 0; session < 5; ++session)
  {
    std::vector<std::shared_ptr<VideoCommon::GameTextureAsset>> owners;
    for (int i = 0; i < 500; ++i)
    {
      const auto id = std::to_string(i);
      m_library->Set(id, 1);
      owners.push_back(LoadTexture(id));
    }
    std::thread release([&] { owners.clear(); });
    m_loader.Shutdown();
    release.join();
    EXPECT_TRUE(WaitForUsage(0, 0));
    m_loader.Init();
  }
}
