// Copyright 2026 Project Rio
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "Common/CommonTypes.h"
#include "Core/SyncIdentifier.h"
#include "DiscIO/RioGameHash.h"

namespace UICommon
{
// Finds out in the background which copies of Mario Superstar Baseball are modified, and saves the
// results so that a copy is only hashed again when it changes.
//
// A saved result can be fooled by faking a file's modified time, so this is only for telling the
// user about their copies. The check when booting always hashes the game.
class RioGameHashCache
{
public:
  enum class State
  {
    Unknown,  // Not checked yet
    Original,
    Modified,
  };

  // What has to stay the same for a saved result to be used
  struct FileStamp
  {
    u64 size = 0;
    s64 modified_time = 0;
    bool operator==(const FileStamp&) const = default;
  };

  // Called from the worker thread, or from the thread calling Store
  using ResultCallback = std::function<void(const std::string& path)>;
  using HashFunction = std::function<DiscIO::RioGameHash(const std::string& path,
                                                         const DiscIO::RioGameHashProgress&)>;

  RioGameHashCache(std::string cache_path, ResultCallback callback,
                   HashFunction hash_function = HashGame);
  ~RioGameHashCache();

  RioGameHashCache(const RioGameHashCache&) = delete;
  RioGameHashCache& operator=(const RioGameHashCache&) = delete;

  // Checks a copy that's new or may have changed. Its state is Unknown until that's done.
  void Request(const std::string& path);
  void Remove(const std::string& path);
  // Forgets everything, including the saved results.
  void Clear();

  // Hashing stops while this is paused, and starts over afterwards. Saved results still work.
  void SetPaused(bool paused);

  State GetState(const std::string& path) const;
  // The saved hash of a copy, if it hasn't changed since
  std::optional<DiscIO::RioGameHash> GetSavedHash(const std::string& path) const;

  // Saves the result of a check that was made elsewhere. The stamp is from before the check.
  void Store(const std::string& path, const std::optional<FileStamp>& stamp,
             const DiscIO::RioGameHash& hash);

  // For an extracted folder, this covers all of the game's files. Empty if there's no such file.
  static std::optional<FileStamp> GetFileStamp(const std::string& path);

private:
  struct SavedHash
  {
    FileStamp stamp;
    DiscIO::RioGameHash hash;
  };

  static DiscIO::RioGameHash HashGame(const std::string& path,
                                      const DiscIO::RioGameHashProgress& progress);

  void ThreadLoop();
  // These need m_mutex to be locked
  void Forget(const std::string& path);
  void Load();
  void Save() const;

  const std::string m_cache_path;
  const ResultCallback m_callback;
  const HashFunction m_hash_function;

  mutable std::mutex m_mutex;
  std::condition_variable m_condition;
  // Copies that may have a saved result
  std::deque<std::string> m_to_look_up;
  // Copies that don't
  std::deque<std::string> m_to_hash;
  std::map<std::string, SavedHash> m_saved;
  // Results that were checked against the file since the last Request
  std::map<std::string, State> m_states;

  // What the worker is on, or empty
  std::string m_current;
  bool m_discard_current = false;
  std::atomic<bool> m_stop_current = false;
  bool m_paused = false;
  bool m_shutdown = false;

  std::thread m_thread;
};

// Compares a player's copy with the host's, for copies that are otherwise the same game. Unknown
// means that the copy still has to be checked.
NetPlay::SyncIdentifierComparison
CompareRioGameHash(const Common::SHA1::Digest& host_hash, RioGameHashCache::State state,
                   const std::optional<DiscIO::RioGameHash>& saved_hash);
}  // namespace UICommon
