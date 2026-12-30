// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <array>
#include <optional>
#include <string>

#include <gtest/gtest.h>

#include "Common/CommonPaths.h"
#include "Common/CommonTypes.h"
#include "Common/Config/Config.h"
#include "Common/FileUtil.h"
#include "Core/ConfigManager.h"
#include "Core/System.h"
#include "VideoCommon/Assets/CustomAssetLoader.h"
#include "VideoCommon/HiresTextures.h"
#include "VideoCommon/TextureDecoder.h"
#include "VideoCommon/TextureInfo.h"
#include "VideoCommon/VideoConfig.h"

namespace
{
class MarkedTexturesTest : public testing::TestWithParam<bool>
{
protected:
  void SetUp() override
  {
    m_root = File::CreateTempDir();
    ASSERT_FALSE(m_root.empty());
    m_old_user_path = File::GetUserPath(D_USER_IDX);
    File::SetUserPath(D_USER_IDX, m_root + "/");
    Config::Init();
    SConfig::Init();
    Core::System::GetInstance().GetCustomAssetLoader().Init();
    g_ActiveConfig.bHiresTextures = true;
    g_ActiveConfig.bCacheHiresTextures = GetParam();

    for (size_t i = 0; i < m_pixels.size(); i++)
      m_pixels[i] = static_cast<u8>(i * 37);
    for (size_t i = 0; i < m_palette.size(); i++)
      m_palette[i] = static_cast<u8>(i * 11);
  }

  void TearDown() override
  {
    HiresTexture::SetMarkedTextures({});
    HiresTexture::Clear();
    g_ActiveConfig.bHiresTextures = false;
    g_ActiveConfig.bCacheHiresTextures = false;
    Core::System::GetInstance().GetCustomAssetLoader().Shutdown();
    SConfig::Shutdown();
    Config::Shutdown();
    File::SetUserPath(D_USER_IDX, m_old_user_path);
    File::DeleteDirRecursively(m_root);
  }

  TextureInfo Texture(TextureFormat format) const
  {
    return TextureInfo(0, m_pixels.data(), m_palette.data(), 0, format, TLUTFormat::RGB5A3, 16, 16,
                       false, nullptr, nullptr, std::nullopt);
  }

  void AddToPack(const std::string& name)
  {
    const std::string path = m_root + "/" LOAD_DIR "/" HIRES_TEXTURES_DIR "/" +
                             SConfig::GetInstance().GetGameID() + "/" + name + ".png";
    ASSERT_TRUE(File::CreateFullPath(path));
    ASSERT_TRUE(File::WriteStringToFile(path, "not read by these tests"));
  }

  static std::string Find(const TextureInfo& texture)
  {
    const auto found = HiresTexture::Search(texture);
    return found ? found->GetAsset()->GetAssetId() : "";
  }

  std::string m_root;
  std::string m_old_user_path;
  std::array<u8, 256> m_pixels{};
  std::array<u8, 512> m_palette{};
};
}  // namespace

TEST_P(MarkedTexturesTest, EachMarkerHasItsOwnTexture)
{
  for (const TextureFormat format : {TextureFormat::CMPR, TextureFormat::C4, TextureFormat::C8})
  {
    m_pixels[7] = 0xFA;  // Some of the markers overflow it
    const std::string name = Texture(format).CalculateTextureName().GetFullName();
    HiresTexture::SetMarkedTextures({{3, {{name, "a.png"}}}, {18, {{name, "b.png"}}}, {5, {}}});
    HiresTexture::Update();

    EXPECT_EQ(Find(Texture(format)), "");
    m_pixels[7] = static_cast<u8>(0xFA + 3);
    EXPECT_EQ(Find(Texture(format)), name + " (marker 3)");
    m_pixels[7] = static_cast<u8>(0xFA + 18);
    EXPECT_EQ(Find(Texture(format)), name + " (marker 18)");
    m_pixels[7] = static_cast<u8>(0xFA + 5);
    EXPECT_EQ(Find(Texture(format)), "");
    m_pixels[7] = static_cast<u8>(0xFA + 4);
    EXPECT_EQ(Find(Texture(format)), "");
  }
}

TEST_P(MarkedTexturesTest, OtherPacksStillWork)
{
  const auto name = Texture(TextureFormat::C4).CalculateTextureName();
  const std::string any_palette =
      name.base_name + "_" + name.texture_name + "_$_" + name.format_name;
  const std::string cmpr_name = Texture(TextureFormat::CMPR).CalculateTextureName().GetFullName();
  AddToPack(any_palette);
  AddToPack(cmpr_name);
  m_pixels[7] += 2;
  const std::string marked_cmpr = Texture(TextureFormat::CMPR).CalculateTextureName().GetFullName();
  AddToPack(marked_cmpr);  // Another copy's file in a pack for Duplicate Character Textures

  HiresTexture::SetMarkedTextures({{1, {}}, {2, {}}});
  HiresTexture::Update();
  EXPECT_EQ(Find(Texture(TextureFormat::C4)), any_palette);
  EXPECT_EQ(Find(Texture(TextureFormat::CMPR)), cmpr_name);
  m_pixels[7] -= 2;
  EXPECT_EQ(Find(Texture(TextureFormat::C4)), any_palette);
  EXPECT_EQ(Find(Texture(TextureFormat::CMPR)), cmpr_name);
  m_pixels[100]++;
  EXPECT_EQ(Find(Texture(TextureFormat::CMPR)), "");

  // Without marked textures, only the texture's own name counts
  m_pixels[100]--;
  m_pixels[7] += 2;
  HiresTexture::SetMarkedTextures({});
  HiresTexture::Update();
  EXPECT_EQ(Find(Texture(TextureFormat::C4)), "");
  EXPECT_EQ(Find(Texture(TextureFormat::CMPR)), marked_cmpr);
}

TEST_P(MarkedTexturesTest, PalettesCanBeWildcards)
{
  const auto name = Texture(TextureFormat::C4).CalculateTextureName();
  const std::string any_palette =
      name.base_name + "_" + name.texture_name + "_$_" + name.format_name;
  HiresTexture::SetMarkedTextures({{1, {{any_palette, "a.png"}}}});
  HiresTexture::Update();
  m_pixels[7] += 1;
  EXPECT_EQ(Find(Texture(TextureFormat::C4)), any_palette + " (marker 1)");
}

// After a match the game keeps marking the textures
TEST_P(MarkedTexturesTest, RemovedPicturesLeaveTheNormalTextures)
{
  const std::string name = Texture(TextureFormat::CMPR).CalculateTextureName().GetFullName();
  AddToPack(name);
  HiresTexture::SetMarkedTextures({{1, {{name, "a.png"}}}});
  HiresTexture::Update();
  m_pixels[7] += 1;
  EXPECT_EQ(Find(Texture(TextureFormat::CMPR)), name + " (marker 1)");

  HiresTexture::RemoveMarkedPictures();
  EXPECT_EQ(Find(Texture(TextureFormat::CMPR)), name);
  HiresTexture::Update();
  EXPECT_EQ(Find(Texture(TextureFormat::CMPR)), name);
}

INSTANTIATE_TEST_SUITE_P(Prefetch, MarkedTexturesTest, testing::Bool());
