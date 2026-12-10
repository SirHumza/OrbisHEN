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
#include "ipc.h"
#include "shellui.h"
#include "system_includes.h"

#include "defs.h"
#include "funcs.h"
#include "helpers.h"
#include "shellui_hooks.h"
#include "toolbox_internal.h"

bool toolbox_root_row(const std::string &id) {
  for (const ToolboxItem &item : toolbox_items)
    if (!*item.parent && id == item.id)
      return true;

  return false;
}

#ifdef __ORBIS__

bool toolbox_slider_text(const std::string &id, std::string &text) {
  int index = overlay_integer_index(id);

  if (index < 0)
    return false;

  const char *detail = item_for(id.c_str()).detail;
  unsigned value = shellui_integer_value(index);

  if (index == SHELLUI_FAN_INDEX && value < FAN_TARGET_MIN) {
    text = std::string(detail) + " - reading the stock target";
    return true;
  }

  text = detail;

  return true;
}

uint64_t setting_bit(const std::string &id) {
  for (const ShellUISetting &setting : shellui_settings)
    if (*setting.id && id == setting.id)
      return setting.bit;

  return 0;
}

int toolbox_command(const std::string &id) {
  if (id == "id_close_app")
    return EXIT_APP;

  if (id == "id_restart_shellui")
    return ACTION | ACTION_RESTART_SHELLUI << kToolboxShift;

  if (id == "id_restart_daemon")
    return ACTION | ACTION_RESTART_DAEMON << kToolboxShift;

  if (id == "id_dl_cheats")
    return ACTION | ACTION_CHEAT_DOWNLOAD << kToolboxShift;

  if (id == "id_dl_all_cheats")
    return ACTION | ACTION_CHEAT_DOWNLOAD_ALL << kToolboxShift;

  if (id == "id_clear_pkg_queue")
    return ACTION | ACTION_PKG_QUEUE_REMOVE << kToolboxShift;

  if (id == "id_button_update_toolbox")
    return ACTION | ACTION_UPDATE << kToolboxShift;

  if (id == "id_datetime_update")
    return ACTION | ACTION_SYNC_CLOCK << kToolboxShift;

  return -1;
}

bool is_toolbox_placeholder(const std::string &id) {
  for (const ToolboxItem &item : toolbox_items)
    if (id == item.id)
      return !setting_bit(id) && !is_overlay_choice(id) &&
             id != "id_config_fan_reset" && id != "id_remote_play" &&
             toolbox_command(id) < 0 && strcmp(item.type, "setting_list") &&
             strcmp(item.type, "link") && strcmp(item.type, "message") &&
             strcmp(item.type, "list_item");

  return false;
}

#endif

