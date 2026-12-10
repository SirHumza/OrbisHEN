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

// Mono/PUI features ported from OSM-Made/Orbis-Toolbox.

#include "system.h"
#include "config.h"
#include "ipc.h"
#include "log.h"
#include "payload.h"
#include "process.h"
#include "sdk_defs.h"
#include "system_includes.h"
#include "version.h"

#include "defs.h"
#include "folders.h"
#include "funcs.h"
#include "helpers.h"
#include "hooks_internal.h"
#include "nav_patch.h"
#include "overlay.h"
#include "shellui_hooks.h"
#include "ui.h"
#include "utilities.h"

#include <cmath>
#include <sys/syscall.h>

#ifdef __ORBIS__

unsigned power_terminate_hook;

void power_terminate_detour() {
  MonoHookScope active;

  notify_rest_prepare();
  original<void (*)()>(power_terminate_hook)();
}

#endif

