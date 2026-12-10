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
#include "globals.h"
#include "log.h"
#include "pkg.h"
#include "sdk_defs.h"
#include "system.h"
#include "system_includes.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <climits>
#include <memory>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <sys/mman.h>


#ifdef __ORBIS__

constexpr uint32_t bgft_task_missing = 0x80990019;
constexpr uint32_t bgft_task_queued = 0x80990086;
constexpr int bgft_sub_types = 5;
constexpr int missing_polls = 3;

static struct Backend {
  int (*init)(BgftHeap *) = nullptr;
  int (*term)() = nullptr;
  int (*local)(BgftParamEx *, int *) = nullptr;
  int (*remote)(BgftParam *, int *) = nullptr;
  int (*start)(int) = nullptr;
  int (*progress)(int, BgftProgress *) = nullptr;

  int (*pause)(int) = nullptr;
  int (*resume)(int) = nullptr;
  int (*stop)(int) = nullptr;
  int (*unregister)(int) = nullptr;
  int (*find)(const char *, int, int *) = nullptr;
  bool ready = false;
  BgftHeap memory{MAP_FAILED, 1024 * 1024};
} backend;

static std::string error_text(const char *operation, int code) {
  char out[160];

  snprintf(out, sizeof(out), "%s: 0x%08x", operation, (unsigned)code);

  std::string result(out);

  if ((uint32_t)code == 0x80990088 || (uint32_t)code == 0x80990015)
    result = "Conflicts with installed title";

  if ((uint32_t)code == bgft_task_queued)
    result += " (already in the system download queue)";

  return result;
}

template <typename T>
static bool resolve(uint32_t handle, const char *name, T &fn,
                    std::string &error) {
  void *address = nullptr;
  int rc = sceKernelDlsym(handle, name, &address);

  if (rc || !address) {
    error = error_text(name, rc);
    return false;
  }

  fn = reinterpret_cast<T>(address);

  return true;
}

template <typename T>
static void resolve_optional(uint32_t handle, const char *name, T &fn,
                             const char *what) {
  std::string ignored;

  if (!resolve(handle, name, fn, ignored))
    hen_log(WARN, "[PKG] No %s export found (queue-level only)", what);
}

static bool init_backend(std::string &error) {
  if (backend.ready)
    return true;

  uint32_t handle = 0;

  if (kernel_dynlib_handle(getpid(), "libSceBgft.sprx", &handle)) {
    int rc = sceSysmoduleLoadModuleInternal(0x8000002a);

    if (rc || kernel_dynlib_handle(getpid(), "libSceBgft.sprx", &handle)) {
      error = error_text("Load BGFT", rc);
      return false;
    }
  }

  if (!resolve(handle, "sceBgftServiceInit", backend.init, error) ||
      !resolve(handle, "sceBgftServiceTerm", backend.term, error) ||
      !resolve(handle, "sceBgftServiceIntDownloadRegisterTaskByStorageEx",
               backend.local, error) ||
      !resolve(handle, "sceBgftServiceIntDebugDownloadRegisterPkg",
               backend.remote, error) ||
      !resolve(handle, "sceBgftServiceDownloadStartTask", backend.start,
               error) ||
      !resolve(handle, "sceBgftServiceDownloadGetProgress", backend.progress,
               error))
    return false;

  backend.memory.heap =
      mmap(nullptr, backend.memory.size, PROT_READ | PROT_WRITE,
           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

  if (backend.memory.heap == MAP_FAILED) {
    error = "Cannot allocate BGFT heap";
    return false;
  }

  int rc = backend.init(&backend.memory);

  if (rc) {
    munmap(backend.memory.heap, backend.memory.size);
    backend.memory.heap = MAP_FAILED;
    error = error_text("Initialize BGFT", rc);

    return false;
  }

  resolve_optional(handle, "sceBgftServiceDownloadPauseTask", backend.pause,
                   "pause");
  resolve_optional(handle, "sceBgftServiceDownloadResumeTask", backend.resume,
                   "resume");
  resolve_optional(handle, "sceBgftServiceDownloadStopTask", backend.stop,
                   "cancel");
  resolve_optional(handle, "sceBgftServiceIntDownloadUnregisterTask",
                   backend.unregister, "unregister");
  resolve_optional(handle, "sceBgftServiceDownloadFindTaskByContentId",
                   backend.find, "find task");
  backend.ready = true;

  return true;
}

static bool clear_queued_task(const std::string &content) {
  if (content.empty() || !backend.find || !backend.unregister)
    return false;

  bool cleared = false;

  for (int sub_type = 0; sub_type < bgft_sub_types; sub_type++) {
    int task = -1;
    const int rc = backend.find(content.c_str(), sub_type, &task);

    if (rc || task < 0)
      continue;

    if (backend.stop)
      backend.stop(task);

    const int removed = backend.unregister(task);

    hen_log(removed ? WARN : INFO,
            "[PKG] Stale task %d for %s (sub type %d) %s", task,
            content.c_str(), sub_type,
            removed ? "could not be removed" : "removed from system Downloads");

    cleared |= removed == 0;
  }

  if (!cleared)
    hen_log(INFO, "[PKG] No stale task found for %s", content.c_str());

  return cleared;
}

static bool local_info(std::string &path, uint64_t &size, std::string &content,
                       std::string &error) {
  char canonical[PATH_MAX];

  if (!realpath(path.c_str(), canonical)) {
    error = "Package path: " + std::string(strerror(errno));
    return false;
  }

  path = canonical;

  if (!valid_target(path)) {
    error = "Invalid package path";
    return false;
  }

  int fd = open(path.c_str(), O_RDONLY);

  if (fd < 0) {
    error = "Open package: " + std::string(strerror(errno));
    return false;
  }

  struct stat st {};

  unsigned char header[0x438]{};
  bool ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 0x2000 &&
            read_all(fd, header, sizeof(header)) == sizeof(header);

  close(fd);

  uint64_t declared = 0;

  for (unsigned i = 0x430; i < 0x438; ++i)
    declared = (declared << 8) | header[i];

  // flatz/ps4_remote_pkg_installer/pkg.h
  if (!ok ||
      memcmp(header,
             "\x7f"
             "CNT",
             4) ||
      declared != (uint64_t)st.st_size) {
    error = "Invalid or incomplete PS4 PKG (header/file size mismatch)";
    return false;
  }

  content.assign(reinterpret_cast<char *>(header + 0x40), 36);

  for (unsigned char c : content)
    if (!(isalnum(c) || c == '-' || c == '_')) {
      error = "Invalid package content ID";
      return false;
    }

  size = declared;

  return true;
}

bool run_install(int id, const std::string &target, const std::string &label) {
  int owned = -1;

  auto fail = [&](const std::string &message) {
    if (owned >= 0) {
      if (backend.stop)
        backend.stop(owned);

      if (backend.unregister)
        backend.unregister(owned);

      hen_log(INFO, "[PKG] Removed task %d from system Downloads", owned);
    }

    hen_log(INFO, "[PKG] %s: %s", label.c_str(), message.c_str());
    set_state(id, QState::Error, message);
    notify("Install failed: %s", label.c_str());

    return false;
  };

  std::string path = target, content, error;
  uint64_t size = 0;

  if (!remote_target(target) && !local_info(path, size, content, error))
    return fail(error);

  if (!init_backend(error))
    return fail(error);

  int user = 0;
  int rc = sceUserServiceGetForegroundUser(&user);

  if (rc < 0) {
    user_service_params params{0x100};

    sceUserServiceInitialize(&params);
    rc = sceUserServiceGetForegroundUser(&user);
  }

  if (rc < 0)
    return fail(error_text("Get foreground user", rc));

  std::string name = label.substr(label.find_last_of('/') + 1).substr(0, 255);

  if (name.empty())
    name = "Package";

  BgftParamEx params{};

  params.param = {user, 5,   content.c_str(), path.c_str(), "", name.c_str(),
                  "",   "",  0x10000,         "0",          "", "",
                  "",   size};

  int task = -1;

  auto register_task = [&]() {
    task = -1;

    return remote_target(target) ? backend.remote(&params.param, &task)
                                 : backend.local(&params, &task);
  };

  rc = register_task();

  if ((uint32_t)rc == bgft_task_queued && clear_queued_task(content))
    rc = register_task();

  if (rc || task < 0)
    return fail(error_text("Register package", rc));

  owned = task;
  rc = backend.start(task);

  if (rc)
    return fail(error_text("Start package", rc));

  hen_log(INFO, "[PKG] Install started: %s (task %d)", target.c_str(), task);

  int misses = 0, missing = 0;

  while (item_exists(id) && !stopping) {
    bool want_cancel = false, want_pause = false;

    item_requests(id, &want_cancel, &want_pause);

    if (want_cancel) {
      if (backend.stop)
        backend.stop(task);

      if (backend.unregister)
        backend.unregister(task);

      remove_item(id);
      hen_log(INFO, "[PKG] Cancelled %s", label.c_str());

      return false;
    }

    if (want_pause) {
      if (backend.pause)
        backend.pause(task);

      set_state(id, QState::Paused,
                backend.pause ? "" : "Paused (console keeps downloading)");

      if (!wait_while_paused(id))
        continue;

      if (backend.resume)
        backend.resume(task);

      set_state(id, QState::Installing);
      continue;
    }

    BgftProgress p{};

    rc = backend.progress(task, &p);

    if (rc) {
      if ((uint32_t)rc == bgft_task_missing && ++missing >= missing_polls) {
        remove_item(id);
        hen_log(INFO, "[PKG] %s was cancelled in system Downloads; removed",
                label.c_str());
        return false;
      }

      if (++misses >= 15) {
        owned = -1;
        return fail("Lost track of install");
      }

      sleep(1);
      continue;
    }

    if (p.error)
      return fail(error_text("Install error", p.error));

    misses = missing = 0;

    uint64_t total = p.length_total ? p.length_total : p.length;
    uint64_t sent = p.length_total ? p.transferred_total : p.transferred;

    set_pct(id, total ? std::min(100.0, 100.0 * (double)sent / total) : 0);

    if (total && sent >= total && p.copying == 100 &&
        (!p.count || p.index + uint64_t(1) >= p.count)) {
      set_state(id, QState::Done);
      hen_log(PASS, "[PKG] Installed %s", label.c_str());
      return true;
    }

    sleep(1);
  }

  return false;
}

void stop_pkg_backend() {
  if (backend.ready) {
    int rc = backend.term();

    if (!rc)
      munmap(backend.memory.heap, backend.memory.size);
    else
      hen_log(INFO, "[PKG] BGFT termination: 0x%08x", rc);

    backend.ready = false;
  }
}

#endif
