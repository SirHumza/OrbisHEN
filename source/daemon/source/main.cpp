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
#include "daemon.h"
#include "globals.h"
#include "log.h"
#include "payload.h"
#include "process.h"
#include "sdk_defs.h"
#include "shellui.h"
#include "system.h"
#include "system_includes.h"
#include "version.h"

#ifdef __ORBIS__

#include <sys/mman.h>
#include <sys/proc.h>

std::atomic_bool daemon_stopping{false};
std::atomic_bool shellui_restarting{false};
std::atomic_bool shellui_online{false};
std::atomic_bool daemon_relaunch{false};
std::atomic_bool daemon_payload_takeover{false};
std::atomic_bool daemon_loader_reload{false};

static void stop_daemon(int) { daemon_stopping = true; }

static unsigned bounded(const config_map &settings, const std::string &key,
                        unsigned fallback, unsigned maximum) {
  int value = config_number(settings, key, (int)fallback);

  return value >= 0 && (unsigned)value <= maximum ? (unsigned)value : fallback;
}

static uint64_t shellui_options() {
  static uint64_t previous = SHELLUI_OPTION_OVERLAY | SHELLUI_OPTION_TITLE_IDS;
  config_map settings = read_config();

  previous = 0;

  for (const auto &setting : shellui_settings)
    if (config_flag(settings, setting.key))
      previous |= setting.bit;

  uint32_t colors[SHELLUI_COLOR_COUNT];

  for (unsigned i = 0; i < SHELLUI_COLOR_COUNT; ++i)
    colors[i] = bounded(settings, shellui_integer_settings[i].key,
                        shellui_integer_default(i),
                        shellui_integer_settings[i].maximum);

  worker_set_colors(colors);
  worker_set_fan(bounded(settings, "fan.target", 0, FAN_TARGET_MAX),
                 bounded(settings, "fan.stock", 0, FAN_TARGET_MAX));

  uint32_t numbers[SHELLUI_NUMBER_COUNT];

  for (unsigned i = 0; i < SHELLUI_NUMBER_COUNT; ++i)
    numbers[i] = bounded(settings, shellui_numbers[i].key,
                         config_default_number(shellui_numbers[i].key),
                         shellui_numbers[i].maximum);

  worker_set_numbers(numbers);

  return previous;
}

static constexpr int SHELLUI_REINJECT_ATTEMPTS = 24;
static constexpr unsigned SHELLUI_REINJECT_WAIT = 5;

#endif

static constexpr long SHELLUI_CRASH_WINDOW = 30;
static constexpr long SHELLUI_SETTLE_SECONDS = 10;

static process_info shell_process() {
  pid_t pid = find_proc_by_name("SceShellUI");

  if (pid > 0)
    for (const auto &p : proc_list())
      if (p.process_id == pid)
        return p;

  return {};
}

static bool shell_settled(const process_info &p) {
  const uint64_t unsafe =
      P_PPWAIT | P_WEXIT | P_WKILLED | P_INEXEC | P_TRACED | P_STOPPED;

  return p.process_id > 0 && !(p.flags & unsafe) &&
         (p.state == SRUN || p.state == SSLEEP) &&
         time(nullptr) - p.start_seconds >= SHELLUI_SETTLE_SECONDS;
}

#ifdef __ORBIS__

static void *shellui_thread(void *) {
  int reinject_attempt = 1;
  bool first_injection = true;
  process_info lost_shell;

  while (!daemon_stopping) {
    bool active = shellui_active();
    bool ready = active && adopt_shellui();

    for (int retry = 0; active && !ready && retry < 3; ++retry) {
      sleep(2);
      active = shellui_active();
      ready = active && adopt_shellui();
    }

    if (active && !ready) {
      const pid_t stuck = find_proc_by_name("SceShellUI");

      hen_log(ERROR,
              "[ShellUI] Existing worker does not answer; restarting "
              "SceShellUI (pid %d) to inject a fresh one",
              (int)stuck);

      if (stop_shellui()) {
        worker_forget();
        continue;
      }

      if (stuck > 0)
        kill(stuck, SIGKILL);

      sleep(2);
      continue;
    }

    if (!active && reinject_attempt) {
      if (rest_active()) {
        sleep(1);
        continue;
      }

      process_info current = shell_process();

      if (same_instance(current, lost_shell) || !shell_settled(current)) {
        if (++reinject_attempt > SHELLUI_REINJECT_ATTEMPTS) {
          hen_log(WARN,
                  "[ShellUI] No settled replacement SceShellUI after %d "
                  "checks; leaving it alone",
                  SHELLUI_REINJECT_ATTEMPTS);
          return nullptr;
        }

        hen_log(WARN, "[ShellUI] Waiting for a settled SceShellUI (%d/%d)",
                reinject_attempt - 1, SHELLUI_REINJECT_ATTEMPTS);
        sleep(SHELLUI_REINJECT_WAIT);
        continue;
      }
    }

    if (!active) {
      std::vector<uint8_t> elf;

      if (first_injection)
        arm_disc_pass();

      first_injection = false;
      worker_set_options(shellui_options());
      ready = read_payload(ASSETS_DIR "shellui.elf", elf) &&
              inject_shellui(elf.data(), elf.size());

      if (ready)
        LOG_PUTS("[ShellUI] Injected shellui.elf into SceShellUI");
    }

    if (!ready) {
      stop_fps();

      if (!reinject_attempt) {
        hen_log(ERROR,
                "[ShellUI] Injection did not complete (errno=%d, %s); leaving "
                "SceShellUI as it is",
                errno, strerror(errno));

        return nullptr;
      }

      if (++reinject_attempt > SHELLUI_REINJECT_ATTEMPTS) {
        hen_log(ERROR,
                "[ShellUI] SceShellUI did not accept a worker after %d "
                "attempts; leaving it alone",
                SHELLUI_REINJECT_ATTEMPTS);
        return nullptr;
      }

      hen_log(WARN, "[ShellUI] SceShellUI is not ready yet; retrying (%d/%d)",
              reinject_attempt - 1, SHELLUI_REINJECT_ATTEMPTS);
      sleep(SHELLUI_REINJECT_WAIT);
      continue;
    }

    reinject_attempt = 0;
    shellui_online = true;

    bool worker_lost = false;
    const process_info injected_shell = shell_process();
    const long injected_at = uptime_ms() / 1000;

    while (!daemon_stopping && !shellui_restarting) {
      const uint64_t options = shellui_options();

      worker_set_options(options);

      if (rest_pending())
        stop_fps();
      else
        update_fps(options);

      worker_flush_logs();
      sleep(1);

      if (!shellui_active()) {
        const long lived = uptime_ms() / 1000 - injected_at;
        const process_info current = shell_process();
        const bool resting = rest_active();

        hen_log(ERROR,
                "[ShellUI] Worker is gone %lds after injection (system state "
                "%d); SceShellUI was pid=%d, now pid=%d state=%d flags=%#llx",
                lived, sceSystemStateMgrGetCurrentState(),
                (int)injected_shell.process_id, (int)current.process_id,
                current.state, (unsigned long long)current.flags);

        if (resting)
          hen_log(INFO,
                  "[ShellUI] The console is resting; SceShellUI is injected "
                  "again once it wakes");

        if (lived < SHELLUI_CRASH_WINDOW && !resting) {
          hen_log(ERROR,
                  "[ShellUI] SceShellUI did not survive injection on this "
                  "firmware; leaving it stock until the next load");
          stop_fps();
          shellui_online = false;
          worker_forget();

          return nullptr;
        }

        lost_shell = injected_shell;
        worker_lost = true;
        break;
      }
    }

    stop_fps();

    if (shellui_restarting.exchange(false) || worker_lost) {
      shellui_online = false;

      if (!stop_shellui()) {
        hen_log(ERROR, "[ShellUI] Restart aborted: worker cleanup failed");
        return nullptr;
      }

      worker_forget();

      if (worker_lost)
        reinject_attempt = 1;
    }
  }

  stop_fps();
  shellui_online = false;

  return nullptr;
}

#endif


int main() {
  hen_tmp_prepare();
  sceKernelSetProcessName(NAME " Daemon");

  set_logger([](const char *line) { hen_log(INFO, "%s", line); });

#ifdef __ORBIS__
  hen_log_init("daemon");
#endif

  hen_log(INFO, "[Daemon] %s build %s starting; IPC ports %d and %d (local)",
          version_name, build_number, PORT, LOCAL_PORT);

  init_plugins_ini();

  start_rest_watch();

  start_early_load_watch();

  start_zombie_reaper();

#ifdef __ORBIS__
  signal(SIGPIPE, SIG_IGN);
  signal(SIGCHLD, SIG_DFL);
  signal(SIGTERM, stop_daemon);
  signal(SIGINT, stop_daemon);

  IpcListeners listeners;

  if (!ipc_listen(listeners)) {
    LOG_PERROR("IPC bind");
    return 1;
  }
#endif

#ifdef __ORBIS__
  pid_t own_pid = getpid();

  write_asset(SYS_TMP "daemon.pid", reinterpret_cast<const uint8_t *>(&own_pid),
              sizeof(own_pid));
  block_updates();

  bool inject_enabled = config_enabled("debug.inject_shellui");
  pthread_t injector;

  if (inject_enabled &&
      pthread_create(&injector, nullptr, shellui_thread, nullptr)) {
    daemon_stopping = true;
    ipc_close(listeners);

    return 1;
  }

  start_services();
  sync_clock_at_start();
  update_fan_control();
  mkdir(PKGS_DIR, 0755);
#endif

  start_pkg_server();


  autoload_payloads();
  apply_elfldr_setting();
  start_update_check();

#ifdef __ORBIS__
  if (!inject_enabled)
    hen_log(INFO, "[Daemon] ShellUI injection is disabled by marker");

  for (;;) {
    ipc_serve(listeners);

    if (daemon_stopping) {
      if (daemon_payload_takeover && daemon_loader_reload) {
        std::vector<uint8_t> image;

        bool handed_off = start_elfldr(true) &&
                          read_payload(ASSETS_DIR "daemon.elf", image) &&
                          relay_elf(image.data(), image.size());

        if (handed_off)
          break;

        hen_log(FAIL, "[Payload] Loader or daemon restart failed after "
                      "reload; keeping this daemon running");
        daemon_stopping = false;
        daemon_payload_takeover = false;
        daemon_loader_reload = false;

        continue;
      }

      break;
    }

    ipc_close(listeners);

    while (!daemon_stopping && !ipc_listen(listeners))
      sleep(1);

    if (listeners.network >= 0)
      hen_log(PASS, "[IPC] Listening again on ports %d and %d", PORT,
              LOCAL_PORT);
  }

  daemon_stopping = true;
  stop_pkg_server();
  ipc_close(listeners);

  if (inject_enabled)
    pthread_join(injector, nullptr);

  if (daemon_payload_takeover)
    _exit(1);

  if (daemon_relaunch) {
    std::vector<uint8_t> image;
    bool sent = read_payload(ASSETS_DIR "daemon.elf", image) &&
                relay_elf(image.data(), image.size());

    LOG_PUTS(sent ? "[Daemon] Restart handed to the loader"
                  : "[Daemon] Restart could not be handed to the loader");
  }
#endif

  return 0;
}
