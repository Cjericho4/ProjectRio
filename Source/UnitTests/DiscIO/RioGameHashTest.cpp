// Copyright 2026 Project Rio
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <gtest/gtest.h>

#include "Common/CommonTypes.h"
#include "Common/Crypto/SHA1.h"
#include "Common/Swap.h"

#include "DiscIO/Blob.h"
#include "DiscIO/RioGameHash.h"
#include "DiscIO/VolumeDisc.h"

namespace
{
using Status = DiscIO::RioGameHash::Status;

class MemoryBlobReader final : public DiscIO::BlobReader
{
public:
  explicit MemoryBlobReader(std::vector<u8> data) : m_data(std::move(data)) {}

  DiscIO::BlobType GetBlobType() const override { return DiscIO::BlobType::PLAIN; }
  std::unique_ptr<BlobReader> CopyReader() const override
  {
    return std::make_unique<MemoryBlobReader>(m_data);
  }
  u64 GetRawSize() const override { return m_data.size(); }
  u64 GetDataSize() const override { return m_data.size(); }
  DiscIO::DataSizeType GetDataSizeType() const override { return DiscIO::DataSizeType::Accurate; }
  u64 GetBlockSize() const override { return 0; }
  bool HasFastRandomAccessInBlock() const override { return true; }
  std::string GetCompressionMethod() const override { return {}; }
  std::optional<int> GetCompressionLevel() const override { return std::nullopt; }

  bool Read(u64 offset, u64 size, u8* out_ptr) override
  {
    if (offset > m_data.size() || size > m_data.size() - offset)
      return false;
    std::memcpy(out_ptr, m_data.data() + offset, size);
    return true;
  }

private:
  std::vector<u8> m_data;
};

// A tiny made-up disc: aaaa.dat, snd/music.adp and ZZZZ.dat
struct FakeDisc
{
  std::vector<u8> dol_code = std::vector<u8>(0x40, 0x11);
  std::vector<u8> aaaa = std::vector<u8>(0x123, 0x22);
  std::vector<u8> music = std::vector<u8>(0x80, 0x33);
  // Bigger than one read, and not a multiple of it
  std::vector<u8> zzzz = std::vector<u8>(0x400000 + 0x321, 0x44);
  std::string aaaa_name = "aaaa.dat";
  // Where main.dol goes. The files follow it, so this moves everything.
  u32 dol_offset = 0x3000;
  bool files_reversed = false;

  std::vector<u8> DOL() const
  {
    std::vector<u8> dol(0x100);
    Write32(&dol, 0x00, 0x100);
    Write32(&dol, 0x90, static_cast<u32>(dol_code.size()));
    dol.insert(dol.end(), dol_code.begin(), dol_code.end());
    return dol;
  }

  std::vector<u8> Build() const
  {
    std::vector<u8> disc(dol_offset);
    std::memcpy(disc.data(), "GYQE01", 6);
    Write32(&disc, 0x1c, 0xC2339F3D);
    // The apploader's code size
    Write32(&disc, 0x2440 + 0x14, 0x20);

    const auto append = [&disc](const std::vector<u8>& data) {
      disc.resize((disc.size() + 0x1f) & ~size_t(0x1f));
      const u32 offset = static_cast<u32>(disc.size());
      disc.insert(disc.end(), data.begin(), data.end());
      return offset;
    };

    Write32(&disc, 0x420, append(DOL()));

    u32 aaaa_offset, music_offset, zzzz_offset;
    if (files_reversed)
    {
      zzzz_offset = append(zzzz);
      music_offset = append(music);
      aaaa_offset = append(aaaa);
    }
    else
    {
      aaaa_offset = append(aaaa);
      music_offset = append(music);
      zzzz_offset = append(zzzz);
    }

    std::string names;
    std::vector<u8> fst;
    const auto add_entry = [&](bool directory, std::string_view name, u32 offset, u32 size) {
      const size_t entry = fst.size();
      fst.resize(entry + 0xc);
      Write32(&fst, entry, (directory ? 0x01000000 : 0) | static_cast<u32>(names.size()));
      Write32(&fst, entry + 4, offset);
      Write32(&fst, entry + 8, size);
      names.append(name).push_back('\0');
    };
    add_entry(true, "", 0, 5);
    add_entry(false, aaaa_name, aaaa_offset, static_cast<u32>(aaaa.size()));
    add_entry(true, "snd", 0, 4);
    add_entry(false, "music.adp", music_offset, static_cast<u32>(music.size()));
    add_entry(false, "ZZZZ.dat", zzzz_offset, static_cast<u32>(zzzz.size()));
    fst.insert(fst.end(), names.begin(), names.end());

    Write32(&disc, 0x424, append(fst));
    Write32(&disc, 0x428, static_cast<u32>(fst.size()));
    Write32(&disc, 0x42c, static_cast<u32>(fst.size()));
    return disc;
  }

  static void Write32(std::vector<u8>* data, size_t offset, u32 value)
  {
    const u32 swapped = Common::swap32(value);
    std::memcpy(data->data() + offset, &swapped, sizeof(swapped));
  }
};

DiscIO::RioGameHash Hash(std::vector<u8> disc, const DiscIO::RioGameHashProgress& progress = {})
{
  const auto volume = DiscIO::CreateDisc(std::make_unique<MemoryBlobReader>(std::move(disc)));
  EXPECT_NE(volume, nullptr);
  return volume ? DiscIO::CalculateRioGameHash(*volume, progress) : DiscIO::RioGameHash{};
}

std::string ToHex(const Common::SHA1::Digest& digest)
{
  return fmt::format("{:02x}", fmt::join(digest, ""));
}
}  // namespace

// If this fails, what gets hashed has changed, so VANILLA_GAME_HASH in RioGameHash.cpp is out of
// date too. Generate both again.
TEST(RioGameHash, HashIsStable)
{
  const DiscIO::RioGameHash hash = Hash(FakeDisc{}.Build());
  ASSERT_EQ(hash.status, Status::Complete);
  EXPECT_EQ(ToHex(hash.game_hash), "c32156d2274f2c81a6d5a8f3c1f79a8f454baa21");
}

TEST(RioGameHash, CodeHashIsDOLThenAaaa)
{
  const FakeDisc disc;
  std::vector<u8> code = disc.DOL();
  code.insert(code.end(), disc.aaaa.begin(), disc.aaaa.end());
  EXPECT_EQ(Hash(disc.Build()).code_hash, Common::SHA1::CalculateDigest(code));
}

TEST(RioGameHash, LayoutDoesNotMatter)
{
  const DiscIO::RioGameHash original = Hash(FakeDisc{}.Build());

  FakeDisc moved;
  moved.dol_offset = 0x8000;
  moved.files_reversed = true;
  const DiscIO::RioGameHash hash = Hash(moved.Build());

  ASSERT_EQ(hash.status, Status::Complete);
  EXPECT_EQ(hash.game_hash, original.game_hash);
  EXPECT_EQ(hash.code_hash, original.code_hash);
}

TEST(RioGameHash, AnyChangedByteCounts)
{
  const DiscIO::RioGameHash original = Hash(FakeDisc{}.Build());

  const auto check = [&](std::vector<u8> FakeDisc::* file, size_t position, bool is_code) {
    SCOPED_TRACE(position);
    FakeDisc disc;
    (disc.*file)[position] ^= 1;
    const DiscIO::RioGameHash hash = Hash(disc.Build());
    ASSERT_EQ(hash.status, Status::Complete);
    EXPECT_NE(hash.game_hash, original.game_hash);
    EXPECT_EQ(hash.code_hash != original.code_hash, is_code);
  };

  check(&FakeDisc::dol_code, 0x3f, true);
  check(&FakeDisc::aaaa, 0, true);
  check(&FakeDisc::aaaa, 0x122, true);
  check(&FakeDisc::music, 0x40, false);
  check(&FakeDisc::zzzz, 0, false);
  check(&FakeDisc::zzzz, 0x3fffff, false);
  check(&FakeDisc::zzzz, 0x400000, false);
  check(&FakeDisc::zzzz, 0x400320, false);
}

TEST(RioGameHash, ChangedApploaderCounts)
{
  std::vector<u8> disc = FakeDisc{}.Build();
  const DiscIO::RioGameHash original = Hash(disc);
  disc[0x2440 + 0x20] ^= 1;
  EXPECT_NE(Hash(disc).game_hash, original.game_hash);
}

TEST(RioGameHash, MadeUpDiscIsNotVanilla)
{
  EXPECT_FALSE(Hash(FakeDisc{}.Build()).IsVanilla());
  EXPECT_FALSE(DiscIO::RioGameHash{}.IsVanilla());
}

TEST(RioGameHash, UnreadableFile)
{
  FakeDisc disc;
  std::vector<u8> data = disc.Build();
  // Point ZZZZ.dat past the end of the disc
  u32 fst_offset;
  std::memcpy(&fst_offset, data.data() + 0x424, sizeof(fst_offset));
  FakeDisc::Write32(&data, Common::swap32(fst_offset) + 4 * 0xc + 4, 0x7fffffff);

  const DiscIO::RioGameHash hash = Hash(data);
  EXPECT_EQ(hash.status, Status::Unreadable);
  EXPECT_FALSE(hash.IsVanilla());
}

TEST(RioGameHash, MissingCodeFile)
{
  FakeDisc disc;
  disc.aaaa_name = "bbbb.dat";
  EXPECT_EQ(Hash(disc.Build()).status, Status::Unreadable);
}

TEST(RioGameHash, ReportsProgress)
{
  const FakeDisc disc;
  const u64 expected_total =
      disc.DOL().size() + disc.aaaa.size() + disc.music.size() + disc.zzzz.size();

  std::vector<u64> steps;
  const DiscIO::RioGameHash hash = Hash(disc.Build(), [&](u64 done, u64 total) {
    EXPECT_EQ(total, expected_total);
    steps.push_back(done);
    return true;
  });

  EXPECT_EQ(hash.status, Status::Complete);
  ASSERT_FALSE(steps.empty());
  EXPECT_EQ(steps.front(), 0u);
  EXPECT_EQ(steps.back(), expected_total);
  EXPECT_TRUE(std::is_sorted(steps.begin(), steps.end()));
}

TEST(RioGameHash, CanBeCancelled)
{
  int calls = 0;
  const DiscIO::RioGameHash hash = Hash(FakeDisc{}.Build(), [&](u64, u64) { return ++calls < 3; });
  EXPECT_EQ(hash.status, Status::Cancelled);
  EXPECT_EQ(calls, 3);
  EXPECT_FALSE(hash.IsVanilla());
}
