// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "Common/CommonPaths.h"
#include "Common/CommonTypes.h"
#include "Common/Config/Config.h"
#include "Common/FileUtil.h"
#include "Common/ScopeGuard.h"
#include "Core/ConfigManager.h"
#include "Core/System.h"
#include "VideoCommon/Assets/CustomAssetLoader.h"
#include "VideoCommon/HiresTextures.h"
#include "VideoCommon/TextureDecoder.h"
#include "VideoCommon/TextureInfo.h"
#include "VideoCommon/VideoConfig.h"

namespace
{
class HiresTexturesTest : public testing::Test
{
protected:
  void SetUp() override
  {
    m_root = File::CreateTempDir();
    ASSERT_FALSE(m_root.empty());
  }
  void TearDown() override { File::DeleteDirRecursively(m_root); }

  std::string Write(const std::string& relative_path)
  {
    // A white 1x1 image
    static constexpr u8 png[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48,
        0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00,
        0x00, 0x1f, 0x15, 0xc4, 0x89, 0x00, 0x00, 0x00, 0x0b, 0x49, 0x44, 0x41, 0x54, 0x78,
        0x9c, 0x63, 0xf8, 0x0f, 0x04, 0x00, 0x09, 0xfb, 0x03, 0xfd, 0xfb, 0x5e, 0x6b, 0x2b,
        0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    const std::string path = m_root + "/" + relative_path;
    EXPECT_TRUE(File::CreateFullPath(path));
    EXPECT_TRUE(File::WriteStringToFile(
        path, std::string_view(reinterpret_cast<const char*>(png), sizeof(png))));
    return path;
  }

  std::string m_root;
};
}  // namespace

TEST_F(HiresTexturesTest, SeparatePacksHaveNoDuplicates)
{
  Write("Players/diddy/tex1_64x64_aaaa_14.png");
  Write("Players/dixie/tex1_64x64_bbbb_14_arb.png");
  Write("Players/preview.png");
  const auto park = Write("Park/tex1_32x32_cccc_14.dds");
  const std::vector<std::string> packs{m_root + "/Players", m_root + "/Park"};

  // The result must be the same however often the packs are searched
  for (int i = 0; i < 2; ++i)
  {
    std::vector<std::string> duplicates;
    const auto index = IndexTextureFiles(packs, &duplicates);
    EXPECT_TRUE(duplicates.empty());
    ASSERT_EQ(index.size(), 3u);
    EXPECT_FALSE(index.at("tex1_64x64_aaaa_14").has_arbitrary_mipmaps);
    EXPECT_TRUE(index.at("tex1_64x64_bbbb_14").has_arbitrary_mipmaps);
    EXPECT_EQ(index.at("tex1_32x32_cccc_14").path, park);
  }
}

TEST_F(HiresTexturesTest, FirstPackWinsAndTheOtherIsReported)
{
  const auto first = Write("First/tex1_64x64_aaaa_14.png");
  Write("Second/tex1_64x64_aaaa_14.png");
  const auto unique = Write("Second/tex1_64x64_bbbb_14.png");
  std::vector<std::string> duplicates;
  const auto index = IndexTextureFiles({m_root + "/First", m_root + "/Second"}, &duplicates);
  EXPECT_EQ(duplicates, std::vector<std::string>{m_root + "/Second"});
  EXPECT_EQ(index.at("tex1_64x64_aaaa_14").path, first);
  EXPECT_EQ(index.at("tex1_64x64_bbbb_14").path, unique);

  // Two copies in one pack are a conflict as well
  Write("First/copy/tex1_64x64_aaaa_14.png");
  duplicates.clear();
  IndexTextureFiles({m_root + "/First"}, &duplicates);
  EXPECT_EQ(duplicates, std::vector<std::string>{m_root + "/First"});
}

TEST_F(HiresTexturesTest, UpdateReplacesTheLastResultAndKeepsLoadedTextures)
{
  const std::string old_user_path = File::GetUserPath(D_USER_IDX);
  File::SetUserPath(D_USER_IDX, m_root + "/");
  Config::Init();
  SConfig::Init();
  auto& loader = Core::System::GetInstance().GetCustomAssetLoader();
  loader.Init();
  g_ActiveConfig.bHiresTextures = true;
  g_ActiveConfig.bCacheHiresTextures = true;
  Common::ScopeGuard guard([&] {
    HiresTexture::Clear();
    g_ActiveConfig.bHiresTextures = false;
    g_ActiveConfig.bCacheHiresTextures = false;
    loader.Shutdown();
    SConfig::Shutdown();
    Config::Shutdown();
    File::SetUserPath(D_USER_IDX, old_user_path);
  });

  const auto texture = [](const std::array<u8, 32>& pixels) {
    return TextureInfo(0, pixels.data(), nullptr, 0, TextureFormat::CMPR, TLUTFormat::IA8, 8, 8,
                       false, nullptr, nullptr, std::nullopt);
  };
  const auto name = [&](const std::array<u8, 32>& pixels) {
    return texture(pixels).CalculateTextureName().GetFullName();
  };
  const std::array<u8, 32> first{1}, second{2}, third{3};
  const std::string folder = std::string(LOAD_DIR) + "/" + HIRES_TEXTURES_DIR + "/" +
                             SConfig::GetInstance().GetGameID() + "/";
  const auto removed = Write(folder + name(first) + ".png");
  Write(folder + name(second) + ".png");

  // Starting a game does this twice
  HiresTexture::Update();
  const auto loaded = HiresTexture::Search(texture(second));
  ASSERT_TRUE(loaded);
  EXPECT_TRUE(HiresTexture::Search(texture(first)));
  HiresTexture::Update();
  EXPECT_EQ(HiresTexture::Search(texture(second)), loaded);

  EXPECT_TRUE(File::Delete(removed));
  Write(folder + name(third) + ".png");
  HiresTexture::Update();
  EXPECT_FALSE(HiresTexture::Search(texture(first)));
  EXPECT_EQ(HiresTexture::Search(texture(second)), loaded);
  EXPECT_TRUE(HiresTexture::Search(texture(third)));
}
