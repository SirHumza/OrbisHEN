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

#include "config.h"
#include "globals.h"
#include "hooks.h"
#include "ipc.h"
#include "log.h"
#include "payload.h"
#include "process.h"
#include "shellui.h"
#include "system.h"
#include "system_includes.h"
#include "version.h"

static bool asset_matches(const char *path, const uint8_t *data, size_t size) {
  int fd = open(path, O_RDONLY);

  if (fd < 0)
    return false;

  struct stat st {};

  bool same = !fstat(fd, &st) && (size_t)st.st_size == size;
  uint8_t buffer[16384];
  size_t used = 0;

  while (same && used < size) {
    ssize_t count = read(fd, buffer, sizeof(buffer));

    if (count < 0 && errno == EINTR)
      continue;

    same = count > 0 && used + count <= size &&
           !memcmp(buffer, data + used, count);
    used += count > 0 ? count : 0;
  }

  close(fd);

  return same && used == size;
}

static bool extract_asset(const char *out_dir, const char *filename,
                          const uint8_t *data, size_t size, bool overwrite) {
  if (!out_dir || !filename || !data || !size)
    return false;

  if (mkdir(out_dir, 0777) && errno != EEXIST) {
    hen_log(ERROR, "[Boot] Cannot create %s for %s: errno=%d (%s)", out_dir,
            filename, errno, strerror(errno));
    return false;
  }

  std::string path = out_dir;

  if (path.empty() || path.back() != '/')
    path += '/';

  path += filename;

  if (!overwrite && path_exists(path.c_str()))
    return true;

  if (overwrite && asset_matches(path.c_str(), data, size))
    return true;

  if (write_asset(path.c_str(), data, size))
    return true;

  hen_log(ERROR, "[Boot] Cannot extract %s: errno=%d (%s)", path.c_str(), errno,
          strerror(errno));

  return false;
}

static void remove_tree(const std::string &path, int depth) {
  DIR *dir = opendir(path.c_str());

  if (!dir)
    return;

  std::vector<std::string> names;

  while (dirent *entry = readdir(dir))
    if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
      names.push_back(entry->d_name);

  closedir(dir);

  const std::string base = path.back() == '/' ? path : path + "/";

  for (const std::string &name : names) {
    const std::string child = base + name;

    struct stat info {};

    if (depth < 4 && !lstat(child.c_str(), &info) && S_ISDIR(info.st_mode))
      remove_tree(child, depth + 1);
    else
      unlink(child.c_str());
  }

  rmdir(path.c_str());
}

using icon_visitor = void (*)(const std::string &name, const uint8_t *data,
                              size_t size);

static void extract_icon_pack(const uint8_t *data, size_t size,
                              icon_visitor each = nullptr) {
  remove_tree(ICONS_DIR, 0);

  mkdir(ICONS_DIR, 0777);

  if (size < 12 || memcmp(data, "NXHI", 4) != 0) {
    hen_log(FAIL, "[Icons] The icon pack is missing or malformed");
    return;
  }

  uint32_t count = 0;

  memcpy(&count, data + 8, sizeof(count));

  size_t pos = 12;
  uint32_t written = 0;

  for (uint32_t i = 0; i < count; i++) {
    uint16_t name_length = 0;

    if (pos + sizeof(name_length) > size)
      break;

    memcpy(&name_length, data + pos, sizeof(name_length));
    pos += sizeof(name_length);

    uint32_t blob = 0;

    if (pos + name_length + sizeof(blob) > size)
      break;

    std::string name((const char *)data + pos, name_length);

    pos += name_length;

    memcpy(&blob, data + pos, sizeof(blob));
    pos += sizeof(blob);

    if (pos + blob > size)
      break;

    if (extract_asset(ICONS_DIR, name.c_str(), data + pos, blob, true))
      written++;

    if (each)
      each(name, data + pos, blob);

    pos += blob;
  }

  if (written != count)
    hen_log(WARN, "[Icons] Extracted %u of %u icons to %s", written, count,
            ICONS_DIR);
}

#define EXTRACT_ASSET(out_dir, filename, name, overwrite)                      \
  extract_asset(out_dir, filename, name##_start, name##_size, overwrite)

static void log_line(const char *line) { hen_log(INFO, "%s", line); }

static bool launch_latest() {
  std::vector<uint8_t> image;

  if (!read_payload(UPDATE_FILE, image))
    return false;

  const release_tag latest = image_release(image.data(), image.size());
  const release_tag running = running_release();
  const int order = compare_release(latest, running);

  if (latest.build < 0 || order < 0) {
    hen_log(INFO, "[Update] Removing " UPDATE_FILE " (%s); %s is newer",
            latest.build < 0 ? "no release tag" : release_text(latest).c_str(),
            release_text(running).c_str());
    unlink(UPDATE_FILE);

    return false;
  }

  if (!order)
    return false;

  hen_log(INFO, "[Update] " UPDATE_FILE " is %s, newer than %s; loading it",
          release_text(latest).c_str(), release_text(running).c_str());

  if (port_open(ELFLDR_PORT) && relay_elf(image.data(), image.size()))
    return true;

  hen_log(WARN, "[Update] Could not start " UPDATE_FILE "; booting %s",
          release_text(running).c_str());

  return false;
}

#ifdef __ORBIS__

#include "kstuff.h"

DECLARE_ASSET(daemon_elf)
DECLARE_ASSET(shellui_elf)

DECLARE_ASSET(binldr_elf)
DECLARE_ASSET(elfldr_ps4_bin)
DECLARE_ASSET(elfldr_ps4_elf)
DECLARE_ASSET(ftpsrv_elf)
DECLARE_ASSET(klogsrv_elf)
DECLARE_ASSET(websrv_elf)
DECLARE_ASSET(shsrv_elf)
DECLARE_ASSET(rpcsrv_elf)
DECLARE_ASSET(gdbsrv_elf)

DECLARE_ASSET(icons_pack)

__attribute__((used)) static volatile char stub_loader_flag[] =
    "ORBISHEN_STUB_LOADER=0";

static void cleanup_update_files() {
  unlink(ASSETS_DIR "daemon.previous.elf");

  if (DIR *assets = opendir(ASSETS_DIR)) {
    while (dirent *entry = readdir(assets)) {
      const size_t length = strlen(entry->d_name);

      if (length > 4 && !strcmp(entry->d_name + length - 4, ".tmp"))
        unlink((std::string(ASSETS_DIR) + entry->d_name).c_str());
    }

    closedir(assets);
  }

  DIR *directory = opendir(HEN_DIRECTORY);

  if (!directory)
    return;

  while (dirent *entry = readdir(directory)) {
    int owner = 0;
    unsigned sequence = 0;
    int end = 0;

    sscanf(entry->d_name, "payload-%d-%u.bin%n", &owner, &sequence, &end);

    if (!end || (entry->d_name[end] && strcmp(entry->d_name + end, ".tmp")) ||
        owner <= 0)
      continue;

    errno = 0;

    if (kill(owner, 0) == -1 && errno == ESRCH) {
      std::string path = std::string(HEN_DIRECTORY) + entry->d_name;

      unlink(path.c_str());
    }
  }

  closedir(directory);
}

struct UpdateRecovery {
  bool active = false, complete = false;
  pid_t replacement = -1;
  std::vector<uint8_t> daemon, shellui;

  bool prepare() {
    bool replacing = find_proc_by_name(NAME " Daemon") > 0;

    if (!write_asset(UPDATE_PENDING_MARKER,
                     reinterpret_cast<const uint8_t *>("1"), 1)) {
      hen_log(ERROR, "[Update] Cannot write " UPDATE_PENDING_MARKER);
      return false;
    }

    hen_log(INFO, "[Update] %s",
            replacing ? "A daemon is running; this load replaces it"
                      : "No daemon is running; this is a fresh boot");

    if (!replacing)
      return true;

    if (!read_payload(ASSETS_DIR "daemon.elf", daemon)) {
      daemon.clear();

      hen_log(WARN, "[Update] Cannot back up " ASSETS_DIR
                    "daemon.elf; a failed update cannot restore the running "
                    "version");
    }

    read_payload(ASSETS_DIR "shellui.elf", shellui);

    if (shellui.empty())
      hen_log(WARN, "[Update] Cannot back up " ASSETS_DIR
                    "shellui.elf; a failed update restores the daemon only");

    active = true;

    pid_t old = find_proc_by_name(NAME " Daemon");

    if (old > 0) {
      kill(old, SIGTERM);

      if (!wait_for(10000, 100,
                    [] { return find_proc_by_name(NAME " Daemon") <= 0; })) {
        hen_log(ERROR, "[Update] Old daemon has not stopped; update aborted");
        unlink(UPDATE_PENDING_MARKER);
        return false;
      }
    }

    return true;
  }

  ~UpdateRecovery() {
    if (!active) {
      unlink(UPDATE_PENDING_MARKER);
      return;
    }

    if (!complete && daemon.empty()) {
      hen_log(FAIL, "[Update] The update did not complete and there is no "
                    "previous daemon to restore");
    } else if (!complete) {
      if (replacement > 0 && find_proc_by_name(NAME " Daemon") == replacement) {
        kill(replacement, SIGTERM);

        wait_for(10000, 100, [&] {
          return find_proc_by_name(NAME " Daemon") != replacement;
        });
      }

      bool restored =
          write_asset(ASSETS_DIR "daemon.elf", daemon.data(), daemon.size());

      if (!shellui.empty())
        restored &= write_asset(ASSETS_DIR "shellui.elf", shellui.data(),
                                shellui.size());

      if (restored && find_proc_by_name(NAME " Daemon") <= 0)
        restored =
            spawn_payload(NAME " Daemon", daemon.data(), daemon.size()) > 0;

      hen_log(restored ? PASS : FAIL, "[Update] Previous daemon recovery %s",
              restored ? "complete" : "FAILED");
    }

    unlink(UPDATE_PENDING_MARKER);
    unlink(ASSETS_DIR "daemon.previous.elf");
  }
};

static bool extract_assets() {
  if ((mkdir(HEN_DIRECTORY, 0755) && errno != EEXIST) ||
      (mkdir(ASSETS_DIR, 0755) && errno != EEXIST)) {
    hen_log(ERROR, "[Boot] mkdir failed: errno=%d (%s)", errno,
            strerror(errno));
    return false;
  }

  extract_icon_pack(icons_pack_start, icons_pack_size);

  return EXTRACT_ASSET(ASSETS_DIR, "daemon.elf", daemon_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "shellui.elf", shellui_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "binldr.elf", binldr_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "elfldr.bin", elfldr_ps4_bin, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "elfldr.elf", elfldr_ps4_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "ftpsrv.elf", ftpsrv_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "klogsrv.elf", klogsrv_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "websrv.elf", websrv_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "shsrv.elf", shsrv_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "rpcsrv.elf", rpcsrv_elf, true) &&
         EXTRACT_ASSET(ASSETS_DIR, "gdbsrv.elf", gdbsrv_elf, true);
}

static bool start_daemon() {
  if (find_proc_by_name(NAME " Daemon") > 0) {
    hen_log(WARN, "[Boot] A daemon is already running; not starting the "
                  "bundled one");
    return true;
  }

  if (spawn_payload(NAME " Daemon", daemon_elf_start, daemon_elf_size) < 0) {
    hen_log(ERROR,
            "[Boot] Daemon launch failed: errno=%d (%s); see loader records "
            "above",
            errno, strerror(errno));
    return false;
  }

  return true;
}

static void escape_sandbox() {
  if (access(DATA_DIR, F_OK) == 0)
    return;

  proc_creds *creds = jailbreak_process(getpid());

  if (!creds)
    hen_log(FAIL, "[Boot] Sandbox escape failed");

  release_creds(creds);
}

static bool goldhen_host(const process_info &process) {
  static const char *const hosts[] = {"SceCloudClientDaemo", "ScePartyDaemon"};

  for (const char *host : hosts)
    if (process.name.starts_with(host))
      return true;

  return false;
}

static bool goldhen_loaded() {
  constexpr int kGoldHenSyscall = 200;
  constexpr long kCmdPrint = 2, kCmdIsLoaded = 6;

  struct sigaction ignore {
  }, previous{};

  ignore.sa_handler = SIG_IGN;
  sigaction(SIGSYS, &ignore, &previous);

  const bool loaded = ps_syscall(kGoldHenSyscall, kCmdIsLoaded, nullptr) == 1 ||
                      ps_syscall(kGoldHenSyscall, kCmdPrint, "LEGACY") == 0;

  sigaction(SIGSYS, &previous, nullptr);

  return loaded;
}

static void stop_goldhen_hosts() {
  hen_log(INFO, "[Boot] GoldHEN is loaded; stopping the processes it runs its "
                "servers and payloads in");

  for (const process_info &process : proc_list()) {
    if (!goldhen_host(process))
      continue;

    if (process.process_id == getpid()) {
      hen_log(INFO, "[Boot] Running inside '%s'; leaving it alone",
              process.name.c_str());
      continue;
    }

    int result = kill(process.process_id, SIGKILL);

    hen_log(INFO,
            "[Boot] Stopping '%s' (pid %d), where GoldHEN runs its servers and "
            "payloads: %s",
            process.name.c_str(), (int)process.process_id,
            result ? strerror(errno) : "killed");

    wait_for(5000, 100, [&] { return proc_name(process.process_id).empty(); });
  }
}

int main() {
  hen_tmp_prepare();
  sceKernelSetProcessName(NAME " Bootstrapper");

  escape_sandbox();
  clear_logs();
  hen_log_init("bootstrapper");
  set_logger(log_line);
  hen_log(INFO, "[Boot] " NAME " PS4 %s build %s starting", version_name,
          build_number);

  if (launch_latest())
    return 0;

  UpdateRecovery recovery;

  if (!recovery.prepare())
    return 1;

  if (!stop_shellui())
    return 1;

  if (!extract_assets()) {
    hen_log(ERROR, NAME " PS4: asset extraction failed");
    return 1;
  }

  const bool goldhen = goldhen_loaded();

  if (goldhen)
    stop_goldhen_hosts();

  const bool stub_loader =
      stub_loader_flag[sizeof(stub_loader_flag) - 2] == '1';

  if (stub_loader)
    hen_log(INFO, "[Boot] The stub started the bundled loader; keeping it");

  if (!start_elfldr(!stub_loader)) {
    hen_log(ERROR, NAME " PS4: elfldr startup failed; check klog");
    return 1;
  }

  if (goldhen) {
    hen_log(INFO, "[Boot] GoldHEN's kernel patches stay and kstuff is skipped");
  } else {
    kstuff_set_logger(log_line);
    kstuff_set_patch_hook(record_patch);

    if (kstuff_apply())
      hen_log(WARN, "[Boot] kstuff incomplete: errno=%d (%s); continuing",
              errno, strerror(errno));
  }

  if (!start_daemon())
    return 1;

  recovery.replacement = find_proc_by_name(NAME " Daemon");
  hen_log(DEBUG, "[Boot] Daemon is pid %d; waiting for ShellUI to acknowledge",
          (int)recovery.replacement);

  if (!wait_shellui(recovery.replacement)) {
    hen_log(FAIL, "[Boot] ShellUI startup was not acknowledged");
    return 1;
  }

  hen_log(PASS, "[Boot] Daemon and ShellUI startup acknowledged");

  recovery.complete = true;
  unlink(UPDATE_PENDING_MARKER);
  cleanup_update_files();

  return 0;
}

#endif

