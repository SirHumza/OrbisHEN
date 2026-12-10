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

#include "config.h"
#include "globals.h"
#include "log.h"
#include "process.h"
#include "system.h"
#include "system_includes.h"

namespace {

constexpr size_t kHmdScan = 0x100;
constexpr size_t kHmdStores = 8;

size_t byte_stores(pid_t pid, intptr_t function, uint8_t value,
                   uintptr_t (&found)[kHmdStores]) {
  uint8_t code[kHmdScan];
  size_t count = 0;

  if (function <= 0 || pt_copyout(pid, function, code, sizeof(code)))
    return 0;

  for (size_t i = 0; i + 7 <= sizeof(code) && count < kHmdStores; i++) {
    if (code[i] != 0xc6 || code[i + 1] != 0x05 || code[i + 6] != value)
      continue;

    int32_t displacement = 0;

    memcpy(&displacement, code + i + 2, sizeof(displacement));
    found[count++] = (uintptr_t)function + i + 7 + displacement;
  }

  return count;
}

}

bool headset_loaded(pid_t pid) {
  uint32_t handle = 0;

  return !kernel_dynlib_handle(pid, "libSceHmd.sprx", &handle);
}

bool headset_open(pid_t pid) {
  uint32_t handle = 0;

  if (kernel_dynlib_handle(pid, "libSceHmd.sprx", &handle))
    return false;

  uintptr_t opens[kHmdStores], closes[kHmdStores];
  size_t open_count = byte_stores(
      pid, kernel_dynlib_dlsym(pid, handle, "sceHmdOpen"), 1, opens);
  size_t close_count = byte_stores(
      pid, kernel_dynlib_dlsym(pid, handle, "sceHmdClose"), 0, closes);
  uintptr_t flag = 0;

  for (size_t i = 0; i < open_count; i++)
    for (size_t j = 0; j < close_count; j++)
      if (opens[i] == closes[j]) {
        if (flag && flag != opens[i])
          return false;

        flag = opens[i];
      }

  uint8_t opened = 0;

  return flag && !pt_copyout(pid, flag, &opened, sizeof(opened)) && opened;
}

