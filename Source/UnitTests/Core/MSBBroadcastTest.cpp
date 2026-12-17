// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include "Common/FileUtil.h"
#include "Core/MSBBroadcast.h"

TEST(MSBBroadcast, DigestIdentifiesTheOriginalBytes)
{
  EXPECT_EQ(MSBBroadcast::StartingHudDigest("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_NE(MSBBroadcast::StartingHudDigest("{}\r\n"), MSBBroadcast::StartingHudDigest("{}\n"));
}

TEST(MSBBroadcast, ReplaceLiveFrameWithSessionBoundary)
{
  const auto directory = File::CreateTempDir();
  ASSERT_FALSE(directory.empty());
  const auto path = directory + "/broadcast.hud.json";
  const auto frame = MSBBroadcast::Frame(R"({"GameID":"1,234"})", "digest");
  EXPECT_EQ(frame, R"({"format":"rio-broadcast-v1","phase":"frame","hudSha256":"digest","hud":{"GameID":"1,234"}})");
  for (std::string_view data : {MSBBroadcast::Waiting, std::string_view(frame),
                                MSBBroadcast::Disconnected, MSBBroadcast::Waiting})
  {
    ASSERT_TRUE(MSBBroadcast::Write(path, data));
    std::string contents;
    ASSERT_TRUE(File::ReadFileToString(path, contents));
    EXPECT_EQ(data, contents);
    EXPECT_FALSE(File::Exists(File::GetTempFilenameForAtomicWrite(path)));
  }
  const auto blocked = directory + "/blocked";
  ASSERT_TRUE(File::CreateDir(blocked));
  EXPECT_FALSE(MSBBroadcast::Write(blocked, frame));
  EXPECT_FALSE(File::Exists(File::GetTempFilenameForAtomicWrite(blocked)));
  EXPECT_TRUE(File::IsDirectory(blocked));
  File::DeleteDirRecursively(directory);
}
