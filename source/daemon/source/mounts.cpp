/*
Copyright (C) 2026 ItsJokerZz

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 3, or (at your option) any
later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; see the file COPYING. If not, see
<http://www.gnu.org/licenses/>.
*/

#include "daemon.h"

#ifdef __ORBIS__
#include "json.h"

using json = nlohmann::json;
#endif

#include "config.h"
#include "globals.h"
#include "log.h"
#include "process.h"
#include "system.h"
#include "system_includes.h"

#include <dirent.h>
#include <sys/mount.h>
#include <sys/uio.h>

static bool dir_has_entries(const char *path) {
  std::vector<std::string> names;

  return list_dir(path, names) && !names.empty();
}

static bool mounted_at(const std::string &path) {
  std::string key = path;
  struct statfs fs {};

  while (key.size() > 1 && key.back() == '/')
    key.pop_back();

  return !statfs(key.c_str(), &fs) && key == fs.f_mntonname;
}

static bool external_drive(const std::string &path) {
  for (const char *source : external_mount_sources)
    if (path == source)
      return true;

  return false;
}

#ifdef __ORBIS__

static constexpr const char *mount_journal = SYS_TMP "orbishen-mounts.json";
static std::mutex mount_mutex;
static bool external_settled = false;

static bool sandbox_name(const std::string &name) {
  return name.size() == 13 && valid_title_id(name.substr(0, 9)) &&
         name[9] == '_' && name[10] >= '0' && name[10] <= '9' &&
         name[11] >= '0' && name[11] <= '9' && name[12] >= '0' &&
         name[12] <= '9';
}

static bool mount_target(const std::string &source, const std::string &target) {
  const std::string prefix = SANDBOX_DIR;

  if (!external_drive(source) || !target.starts_with(prefix))
    return false;

  const std::string rest = target.substr(prefix.size());
  const auto slash = rest.find('/');

  return slash != std::string::npos && sandbox_name(rest.substr(0, slash)) &&
         rest.substr(slash + 1) == "mnt/" + base_name(source);
}

static bool real_directory(const std::string &path) {
  struct stat st {};

  return !lstat(path.c_str(), &st) && S_ISDIR(st.st_mode);
}

static bool owned_mount(const json &entry, const struct statfs &fs) {
  return !strcmp(fs.f_fstypename, "nullfs") &&
         entry["source"] == fs.f_mntfromname &&
         entry["target"] == fs.f_mntonname &&
         entry["fsid0"] == fs.f_fsid.val[0] &&
         entry["fsid1"] == fs.f_fsid.val[1];
}

static bool load_mounts(json &records) {
  records = json::array();

  int fd = open(mount_journal, O_RDONLY | O_NOFOLLOW);

  if (fd < 0)
    return errno == ENOENT;

  char text[32769];
  ssize_t count = read(fd, text, sizeof(text));

  close(fd);

  if (count <= 0 || count >= (ssize_t)sizeof(text))
    return false;

  records = json::parse(text, text + count, nullptr, false);

  if (!records.is_array() || records.size() > 100)
    return false;

  for (const auto &entry : records) {
    if (!entry.is_object() || !entry.contains("source") ||
        !entry.contains("target") || !entry["source"].is_string() ||
        !entry["target"].is_string() || !entry.contains("fsid0") ||
        !entry.contains("fsid1") || !entry["fsid0"].is_number_integer() ||
        !entry["fsid1"].is_number_integer() ||
        !mount_target(entry["source"], entry["target"]))
      return false;
  }

  return true;
}

static bool save_mounts(const json &records) {
  if (records.empty())
    return !unlink(mount_journal) || errno == ENOENT;

  const auto text = records.dump();

  return write_asset(mount_journal, (const uint8_t *)text.data(), text.size());
}

static std::vector<std::string> waiting;

std::string sync_external_drives(bool enabled) {
  std::lock_guard<std::mutex> guard(mount_mutex);
  static process_info candidate;
  static time_t since = 0;
  json records;

  if (!load_mounts(records))
    return "Cannot read mount ownership journal";

  external_settled = !enabled && records.empty();

  if (external_settled) {
    candidate = {};
    since = 0;
    return json({{"enabled", false},
                 {"mounted", 0},
                 {"pending_release", 0},
                 {"title_id", ""}})
        .dump();
  }

  struct statfs *mounts = nullptr;
  int count = getmntinfo(&mounts, MNT_NOWAIT);

  if (count <= 0)
    return "Cannot read mounted filesystems";

  std::vector<struct statfs> snapshot(mounts, mounts + count);

  auto exact_mount = [&](const std::string &path) -> const struct statfs * {
    for (const auto &fs : snapshot)
      if (path == fs.f_mntonname)
        return &fs;

    return nullptr;
  };

  auto app = enabled ? front_app() : process_info{};
  bool running = app.process_id > 0;

  bool ready = running && (app.state == SRUN || app.state == SSLEEP) &&
               !(app.flags & (P_PPWAIT | P_INEXEC | P_WEXIT | P_WKILLED |
                              P_TRACED | P_STOPPED));

  struct timespec now {};

  clock_gettime(CLOCK_MONOTONIC, &now);

  if (!ready || !same_instance(app, candidate) || app.name != candidate.name) {
    candidate = app;
    since = now.tv_sec;
  }

  ready = ready && now.tv_sec - since >= 5;

  std::string keep_prefix =
      running ? std::string(SANDBOX_DIR) + app.tid + "_" : "";
  json kept = json::array();
  bool changed = false;
  int busy = 0;

  for (const auto &entry : records) {
    std::string target = entry["target"];
    const auto *fs = exact_mount(target);

    if (!fs || !owned_mount(entry, *fs)) {
      changed = true;
      continue;
    }

    const std::string folder = target.substr(0, target.find_last_of('/'));
    const std::string sandbox = folder.substr(0, folder.find_last_of('/'));
    const bool connected = exact_mount(entry["source"]) != nullptr;

    if (!keep_prefix.empty() && target.starts_with(keep_prefix) &&
        real_directory(sandbox + "/app0")) {
      if (connected)
        std::erase(waiting, target);
      else if (std::find(waiting.begin(), waiting.end(), target) ==
               waiting.end()) {
        waiting.push_back(target);
        hen_log(INFO,
                "[Mounts] %s was disconnected; %s stays until the game "
                "closes",
                entry["source"].get<std::string>().c_str(), target.c_str());
      }

      kept.push_back(entry);
      continue;
    }

    if (unmount(target.c_str(), connected ? 0 : MNT_FORCE)) {
      kept.push_back(entry);
      ++busy;
    } else {
      hen_log(INFO, "[Mounts] Released %s", target.c_str());
      std::erase(waiting, target);
      rmdir(target.c_str());
      rmdir(folder.c_str());
      changed = true;
    }
  }

  records = std::move(kept);

  if (changed && !save_mounts(records))
    return "Cannot save mount ownership journal";

  bool complete = true;

  if (ready) {
    std::vector<std::string> names;

    if (!list_dir(SANDBOX_DIR, names))
      return "Cannot read application sandboxes";

    std::vector<std::string> targets;

    for (const std::string &name : names) {
      if (!sandbox_name(name) || name.compare(0, 9, app.tid))
        continue;

      std::string sandbox = std::string(SANDBOX_DIR) + name;

      if (!real_directory(sandbox) || !real_directory(sandbox + "/app0"))
        continue;

      targets.push_back(sandbox);
    }

    for (const auto &sandbox : targets) {
      for (const char *source : external_mount_sources) {
        if (!exact_mount(source) || !real_directory(source))
          continue;

        const std::string folder = sandbox + "/mnt";
        const std::string target = folder + '/' + base_name(source);

        if (exact_mount(target) || mounted_at(target) ||
            dir_has_entries(target.c_str()))
          continue;

        if ((mkdir(folder.c_str(), 0777) && errno != EEXIST) ||
            (mkdir(target.c_str(), 0777) && errno != EEXIST)) {
          complete = false;
          continue;
        }

        const char *words[] = {"fstype", "nullfs", "from",
                               source,   "fspath", target.c_str()};

        struct iovec iov[6];

        for (unsigned i = 0; i < 6; ++i)
          iov[i] = {const_cast<char *>(words[i]), strlen(words[i]) + 1};

        if (nmount(iov, 6, 0)) {
          int saved = errno;

          rmdir(target.c_str());
          hen_log(ERROR, "[Mounts] %s -> %s failed: errno=%d", source,
                  target.c_str(), saved);
          complete = false;
          continue;
        }

        struct statfs fs {};

        if (statfs(target.c_str(), &fs) || strcmp(fs.f_fstypename, "nullfs") ||
            target != fs.f_mntonname || strcmp(source, fs.f_mntfromname)) {
          unmount(target.c_str(), 0);
          rmdir(target.c_str());
          return "Cannot verify new drive mount";
        }

        records.push_back({{"source", source},
                           {"target", target},
                           {"fsid0", fs.f_fsid.val[0]},
                           {"fsid1", fs.f_fsid.val[1]}});

        if (!save_mounts(records)) {
          unmount(target.c_str(), 0);
          rmdir(target.c_str());
          return "Cannot record new drive mount";
        }

        hen_log(PASS, "[Mounts] %s mounted at %s", source, target.c_str());
      }
    }
  }

  external_settled = !enabled || (ready && complete);

  return json({{"enabled", enabled},
               {"mounted", records.size()},
               {"pending_release", busy},
               {"title_id", running ? app.tid : ""}})
      .dump();
}

bool drives_settled() {
  std::lock_guard<std::mutex> guard(mount_mutex);

  return external_settled;
}

#endif

