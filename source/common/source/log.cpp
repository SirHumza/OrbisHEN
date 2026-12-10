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

#include "log.h"
#include "globals.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>


#ifdef __ORBIS__
#include <atomic>
#endif

static constexpr size_t LOG_LINE_MAX = 2048;

static void echo_to_klog(log_level level, const char *line, size_t prefix) {
  static const char *const level_colours[] = {
      "\033[90m", "\033[36m", "\033[32m",     "\033[33m",
      "\033[35m", "\033[31m", "\033[1;97;41m"};

  klog_printf("%s%.*s\033[0m%s", level_colours[level], (int)prefix, line,
              line + prefix);
}

static void store_line(log_level level, const char *line, size_t size);

void hen_log(log_level level, const char *format, ...) {
  int saved = errno;
  char line[LOG_LINE_MAX];
  size_t prefix = 0;
  va_list args;

  level = hen_log_clamp(level);

  va_start(args, format);

  const size_t size =
      hen_log_format(level, format, args, line, sizeof(line), &prefix);

  va_end(args);

  echo_to_klog(level, line, prefix);
  store_line(level, line, size);

  errno = saved;
}

#ifdef __ORBIS__

static char log_path[256] = HEN_DIRECTORY "logs/bootstrapper.txt";

static std::atomic<int> log_holds{0};
static std::atomic_flag held_lock = ATOMIC_FLAG_INIT;
static char held_text[16384];
static size_t held_size;

static void lock_held() {
  while (held_lock.test_and_set(std::memory_order_acquire))
    usleep(1000);
}

static void unlock_held() { held_lock.clear(std::memory_order_release); }

static void append_text(const char *text, size_t size, bool sync) {
  int fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);

  if (fd < 0) {
    klog_printf("[Log] Cannot open %s: errno %d\n", log_path, errno);
    return;
  }

  size_t offset = 0;

  while (offset < size) {
    ssize_t result = write(fd, text + offset, size - offset);

    if (result < 0 && errno == EINTR)
      continue;

    if (result <= 0)
      break;

    offset += result;
  }

  if (sync)
    fsync(fd);

  close(fd);
}

static void drain_held(bool sync) {
  if (!held_size)
    return;

  append_text(held_text, held_size, sync);
  held_size = 0;
}

void hen_log_init(const char *component) {
  int saved = errno;

  mkdir(HEN_DIRECTORY, 0755);
  mkdir(HEN_DIRECTORY "logs", 0755);
  snprintf(log_path, sizeof(log_path), HEN_DIRECTORY "logs/%s.txt", component);

  struct stat st;

  if (!stat(log_path, &st) && st.st_size > 4 * 1024 * 1024) {
    char previous[272];

    snprintf(previous, sizeof(previous), "%s.old", log_path);
    rename(log_path, previous);
  }

  errno = saved;
}

static void store_line(log_level, const char *line, size_t size) {
  if (log_holds.load() > 0) {
    lock_held();

    if (log_holds.load() > 0) {
      if (held_size + size > sizeof(held_text))
        drain_held(false);

      if (size <= sizeof(held_text) - held_size) {
        memcpy(held_text + held_size, line, size);
        held_size += size;
      } else {
        append_text(line, size, false);
      }

      unlock_held();

      return;
    }

    drain_held(true);
    unlock_held();
  }

  append_text(line, size, true);
}

void hen_log_hold(void) { log_holds.fetch_add(1); }

void hen_log_release(void) {
  int saved = errno;

  if (log_holds.fetch_sub(1) == 1) {
    lock_held();
    drain_held(true);
    unlock_held();
  }

  errno = saved;
}

void clear_logs(void) {
  static int kept;
  int saved = errno;

  static const char *const names[] = {"bootstrapper", "daemon", "shellui",
                                      "SceShellUI"};

  mkdir(HEN_DIRECTORY "logs/previous", 0755);

  for (const char *name : names) {
    char path[256], previous[256];

    snprintf(path, sizeof(path), HEN_DIRECTORY "logs/%s.txt", name);
    snprintf(previous, sizeof(previous), HEN_DIRECTORY "logs/previous/%s.txt",
             name);

    if (!kept) {
      unlink(previous);
      rename(path, previous);
    }

    unlink(path);
    snprintf(path, sizeof(path), HEN_DIRECTORY "logs/%s.txt.old", name);
    unlink(path);
  }

  kept = 1;
  errno = saved;
}

#endif

