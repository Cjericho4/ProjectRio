// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <chrono>
#include <filesystem>
#include <map>
#include <string>

#include <gtest/gtest.h>

#include "Common/FileUtil.h"
#include "Common/StringUtil.h"
#include "VideoCommon/Assets/DirectFilesystemAssetLibrary.h"

// The asset loader loads a file again when its write time is later than the time of the loaded data
TEST(DirectFilesystemAssetLibrary, WriteTimeOnlyChangesWithTheFile)
{
  const std::string root = File::CreateTempDir();
  ASSERT_FALSE(root.empty());
  const auto path = StringToPath(root + "/texture.png");
  ASSERT_TRUE(File::WriteStringToFile(PathToString(path), "texture"));

  VideoCommon::DirectFilesystemAssetLibrary library;
  library.SetAssetIDMapData("texture",
                            std::map<std::string, std::filesystem::path>{{"texture", path}});

  const auto first = library.GetLastAssetWriteTime("texture");
  int changes = 0;
  for (int i = 0; i < 10000; ++i)
    changes += library.GetLastAssetWriteTime("texture") != first;
  EXPECT_EQ(changes, 0);

  std::filesystem::last_write_time(path, std::filesystem::last_write_time(path) +
                                             std::chrono::seconds(2));
  EXPECT_EQ(library.GetLastAssetWriteTime("texture") - first, std::chrono::seconds(2));

  // The time is the time of the file and not only a stable number
  std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now());
  const auto age = std::chrono::system_clock::now() - library.GetLastAssetWriteTime("texture");
  EXPECT_LT(std::chrono::abs(age), std::chrono::seconds(10));

  File::DeleteDirRecursively(root);
}
