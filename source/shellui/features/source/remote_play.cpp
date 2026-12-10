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
#include "system.h"
#include "system_includes.h"

#include "defs.h"
#include "funcs.h"
#include "helpers.h"
#include "shellui_hooks.h"
#include "utilities.h"

#include "core.h"

void show_remote_play(MonoObject *scene, MonoObject *) {
  show_message_dialog(
      scene, "Remote Play",
      "Remote Play is unlocked each time " NAME " loads.\n\nTo pair a "
      "device, open Settings > Remote Play Connection Settings > Add Device "
      "and enter the code shown there in your Remote Play app. The user's "
      "account has to be activated first.",
      "OK");
}
