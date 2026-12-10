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

#include "config.h"
#include "ipc.h"
#include "log.h"
#include "payload.h"
#include "process.h"
#include "sdk_defs.h"
#include "system.h"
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

void on_render_detour(MonoObject *instance) {
  MonoHookScope active;

  ((void (*)(MonoObject *))api->ui_trampoline)(instance);

  static unsigned frames;
  static int initialized;

  if (__atomic_load_n(&api->ui_stop, __ATOMIC_ACQUIRE)) {
    if (!api->ui_clean) {
      remove_title_ids();
      update_psn_tiles(false);
      release_toolbox_shortcut();
      refresh_quick_menu(true);
      remove_info_panel();
      remove_game_overlay();
      restore_version_string();

      for (auto &handle : payload_elements)
        release_handle(&handle);

      for (auto &handle : package_elements)
        release_handle(&handle);

      for (auto &handle : overlay_list_elements)
        release_handle(&handle);

      for (unsigned i = 0; i < SHELLUI_INTEGER_COUNT; ++i)
        release_slider_row(i);

      for (auto &handle : setting_elements)
        release_handle(&handle);

      __atomic_store_n(&api->ui_clean, 1, __ATOMIC_RELEASE);
    }
  } else {
    update_quick_menu();

    sync_slider_rows();
    handle_pad_buttons();
    run_shortcut();
    sync_footer_hints();
    sync_debug_row();
    run_clock_pass();

    if (debug_notice_accepted())
      open_debug_settings();

    if (!initialized) {
      set_version_string((display_version() + " (" NAME " " + version_name +
                          "b" + build_number + ")")
                             .c_str());
      run_disc_pass();
      initialized = 1;
    }

    unsigned options = shellui_options();

    update_info_panel(options & SHELLUI_OPTION_OVERLAY);
    refresh_ps_plus_caption();

    if ((frames++ % 15) == 0) {
      sync_debug_gates();
      refresh_toolbox_shortcut();
      refresh_quick_menu();
      update_game_overlay();
      sync_setting_elements();

      if (options & SHELLUI_OPTION_TITLE_IDS)
        update_title_ids();
      else
        remove_title_ids();

      update_psn_tiles(shellui_options() & SHELLUI_OPTION_HIDE_PSN);
    } else {
      if (game_overlay_settling())
        update_game_overlay();

      if (options & SHELLUI_OPTION_TITLE_IDS)
        place_title_ids();
    }
  }
}

#endif

