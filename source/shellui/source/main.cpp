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
#include "ipc.h"
#include "log.h"
#include "sdk_defs.h"
#include "system.h"
#include "system_includes.h"
#include "version.h"

#include "core.h"
#include "defs.h"
#include "folders.h"
#include "funcs.h"
#include "helpers.h"
#include "nav_patch.h"
#include "overlay.h"
#include "shellui_hooks.h"
#include "utilities.h"

#include <sys/syscall.h>
#include <time.h>

#ifdef __ORBIS__

struct shellui_context *api;

extern "C" int __cxa_atexit(void (*)(void *), void *, void *) { return 0; }

extern "C" __attribute__((visibility("default"))) void *
shellui_entry(void *argument) {
  auto *c = static_cast<shellui_context *>(argument);

  api = c;
  c->thr_self_fn(
      reinterpret_cast<long *>(reinterpret_cast<uintptr_t>(c) + 0x800));
  c->pthread_detach_fn(c->pthread_self_fn());
  c->ready = 1;

  uintptr_t attr = 0, thread = 0;
  int result = c->attr_init(&attr);

  if (!result) {
    result = c->attr_stack(&attr, 512 * 1024);

    if (!result)
      result = c->attr_detach(&attr, 1);

    if (!result) {
      c->ready = 2;
      result = c->pthread_create(&thread, &attr, shellui_worker, c,
                                 "OrbisHEN ShellUI");
    }

    c->attr_destroy(&attr);
  }

  c->create_result = result;

  if (result)
    c->ready = 4;

  return nullptr;
}

#endif

