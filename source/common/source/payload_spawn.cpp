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

#include "globals.h"
#include "log.h"
#include "payload.h"
#include "process.h"
#include "system.h"
#include "system_includes.h"


#ifdef __ORBIS__

pid_t spawn_payload(const char *name, const uint8_t *data, size_t size) {
  if (!relay_elf(data, size))
    return -1;

  for (int i = 0; i < 100; ++i) {
    pid_t pid = find_proc_by_name(name);

    if (pid > 0)
      return pid;

    usleep(100000);
  }

  hen_log(WARN, "[Relay] Forwarded %s, but its process did not appear", name);

  errno = ETIMEDOUT;

  return -1;
}

bool is_legacy_elf(const uint8_t *data, size_t size) {
  Elf64_Ehdr header;

  if (!is_elf_header(data, size) || size < sizeof(header))
    return false;

  memcpy(&header, data, sizeof(header));

  if (header.e_ident[EI_CLASS] != ELFCLASS64 ||
      header.e_phentsize != sizeof(Elf64_Phdr) || !header.e_phnum ||
      header.e_phoff > size ||
      (size - header.e_phoff) / sizeof(Elf64_Phdr) < header.e_phnum)
    return false;

  for (unsigned i = 0; i < header.e_phnum; ++i) {
    Elf64_Phdr segment;

    memcpy(&segment, data + header.e_phoff + i * sizeof(segment),
           sizeof(segment));

    if (segment.p_type != PT_DYNAMIC)
      continue;

    if (segment.p_offset > size || size - segment.p_offset < segment.p_filesz)
      return false;

    for (uint64_t at = 0; at + sizeof(Elf64_Dyn) <= segment.p_filesz;
         at += sizeof(Elf64_Dyn)) {
      Elf64_Dyn entry;

      memcpy(&entry, data + segment.p_offset + at, sizeof(entry));

      if (entry.d_tag == DT_NULL)
        break;

      if (entry.d_tag == DT_NEEDED)
        return false;
    }
  }

  return true;
}

bool relay_bin(const uint8_t *data, size_t size) {
  int fd = connect_local(ORBISHEN_PAYLOAD_PORT, 15);

  if (fd < 0) {
    hen_log(FAIL, "[Relay] binldr is not accepting connections on port %d: %s",
            ORBISHEN_PAYLOAD_PORT, strerror(errno));
    return false;
  }

  const std::string header =
      "POST /payload HTTP/1.1\r\nHost: localhost\r\nContent-Length: " +
      std::to_string(size) + "\r\n\r\n";
  bool ok =
      send_all(fd, header.data(), header.size()) && send_all(fd, data, size);
  std::string response;
  char block[256];

  while (ok && response.size() < 4096) {
    ssize_t count = recv(fd, block, sizeof(block), 0);

    if (count < 0 && errno == EINTR)
      continue;

    if (count <= 0)
      break;

    response.append(block, count);
  }

  close(fd);

  if (!ok || !response.starts_with("HTTP/1.1 202 ")) {
    hen_log(FAIL, "[Relay] binldr did not start the BIN payload: %s",
            response.empty() ? "no answer" : response.c_str());
    return false;
  }

  return true;
}

static bool wait_for_loader(pid_t previous_pid, bool restart) {
  pid_t current_pid = -1;
  bool previous_running = false;

  for (int i = 0; i < 150; ++i) {
    current_pid = find_proc_by_name("elfldr.elf");
    previous_running =
        previous_pid > 0 && !(kill(previous_pid, 0) && errno == ESRCH);

    if (current_pid <= 0 || (restart && current_pid == previous_pid) ||
        (restart && previous_running)) {
      usleep(100000);
      continue;
    }

    int fd = connect_local(ELFLDR_PORT, 10);

    if (fd >= 0) {
      close(fd);
      hen_log(PASS, "[Boot] elfldr listening on 9021");
      return true;
    }

    usleep(100000);
  }

  hen_log(
      FAIL,
      "[Boot] elfldr did not open port 9021: the previous loader pid %d %s, "
      "the elfldr.elf process is pid %d",
      (int)previous_pid, previous_running ? "is still running" : "is gone",
      (int)current_pid);

  return false;
}

void *map_executable(size_t size) {
  register long r10 __asm__("r10") = MAP_PRIVATE | MAP_ANONYMOUS;
  register long r8 __asm__("r8") = -1;
  register long r9 __asm__("r9") = 0;
  unsigned long result;
  char failed;

  __asm__ __volatile__(
      "syscall"
      : "=a"(result), "=@ccc"(failed), "+r"(r10), "+r"(r8), "+r"(r9)
      : "a"(477L), "D"(0L), "S"(size), "d"(PROT_READ | PROT_WRITE | PROT_EXEC)
      : "rcx", "r11", "memory");

  if (failed) {
    errno = (int)result;

    return MAP_FAILED;
  }

  return (void *)result;
}

static bool start_loader(pid_t previous_pid) {
  std::vector<uint8_t> bin;

  if (!read_payload(ASSETS_DIR "elfldr.bin", bin)) {
    LOG_PERROR("read bundled elfldr.bin");
    return false;
  }

  size_t size = (bin.size() + 0x3fff) & ~size_t(0x3fff);
  void *mapping = map_executable(size);

  if (mapping == MAP_FAILED) {
    LOG_PERROR("map elfldr.bin");
    return false;
  }

  memcpy(mapping, bin.data(), bin.size());

  struct sigaction previous {};

  if (sigaction(SIGCHLD, nullptr, &previous)) {
    munmap(mapping, size);
    return false;
  }

  int result = reinterpret_cast<int (*)(void)>(mapping)();

  int restored = sigaction(SIGCHLD, &previous, nullptr);
  pid_t spawned = find_proc_by_name("elfldr.elf");
  bool listening = port_open(ELFLDR_PORT);

  munmap(mapping, size);
  if (result || restored) {
    hen_log(ERROR,
            "[Boot] Bundled elfldr returned %d; loader pid %d, port 9021 %s; "
            "SIGCHLD restore=%d",
            result, (int)spawned, listening ? "open" : "closed", restored);
    return false;
  }

  return true;
}

bool start_elfldr(bool restart) {
  pid_t previous_pid = find_proc_by_name("elfldr.elf");
  int fd = connect_local(ELFLDR_PORT, 10);

  if (fd >= 0 && !restart) {
    close(fd);
    return true;
  }

  if (fd >= 0) {
    close(fd);

    std::vector<uint8_t> elf;

    if (read_payload(ASSETS_DIR "elfldr.elf", elf) &&
        relay_elf(elf.data(), elf.size())) {
      if (wait_for_loader(previous_pid, true))
        return true;
    }

    if (port_open(ELFLDR_PORT)) {
      hen_log(INFO, "[Boot] The running loader was not replaced; keeping it");
      return true;
    }

    hen_log(WARN,
            "[Boot] No loader is listening after the replacement; starting "
            "the bundled one");
  }

  return start_loader(previous_pid) && wait_for_loader(previous_pid, restart);
}

bool revive_daemon() {
  static std::mutex mutex;
  static pid_t owned_pid = -1;
  std::lock_guard<std::mutex> guard(mutex);

  if (owned_pid > 0) {
    int status;
    pid_t result = waitpid(owned_pid, &status, WNOHANG);

    if (result == owned_pid || (result < 0 && errno == ECHILD))
      owned_pid = -1;
  }

  pid_t pid = find_proc_by_name(NAME " Daemon");

  if (pid > 0) {
    hen_log(WARN,
            "[IPC] Not reviving the daemon: pid %d is running but its port "
            "is closed",
            (int)pid);
    return false;
  }

  std::vector<uint8_t> elf;

  if (!read_payload(ASSETS_DIR "daemon.elf", elf)) {
    hen_log(ERROR, "[IPC] Cannot revive the daemon: " ASSETS_DIR
                   "daemon.elf is unreadable");
    return false;
  }

  pid = spawn_payload(NAME " Daemon", elf.data(), elf.size());

  if (pid <= 0)
    return false;

  owned_pid = pid;
  hen_log(INFO, "[IPC] Revived the daemon");

  return true;
}

#endif

