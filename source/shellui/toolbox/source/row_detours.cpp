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

unsigned settings_press_hook, settings_create_hook;
uint32_t setting_elements[SHELLUI_SETTING_COUNT];
bool setting_fresh[SHELLUI_SETTING_COUNT];
uint32_t payload_elements[640];
uint32_t package_elements[67];
unsigned menu_add_hook, menu_insert_hook;

static bool foreign_menu_item(MonoObject *element) {
  static const char *const ids[] = {"goldhen", "hen", "sistro", "-2-"};
  const std::string id = get_property_value(element, "Id");

  for (const char *foreign : ids)
    if (id == foreign)
      return true;

  return false;
}

static bool drop_menu_item(MonoObject *element) {
  return !stopping() && element && foreign_menu_item(element);
}

uint64_t menu_add_detour(MonoObject *manager, MonoObject *element,
                         MonoString *where) {
  MonoHookScope active;

  if (drop_menu_item(element))
    return 0;

  return original<uint64_t (*)(MonoObject *, MonoObject *, MonoString *)>(
      menu_add_hook)(manager, element, where);
}

uint64_t menu_insert_detour(MonoObject *manager, MonoObject *element,
                            MonoString *where) {
  MonoHookScope active;

  if (drop_menu_item(element))
    return 0;

  return original<uint64_t (*)(MonoObject *, MonoObject *, MonoString *)>(
      menu_insert_hook)(manager, element, where);
}

void set_setting_element_value(MonoObject *element, uint64_t bit) {
  MonoRoot value((MonoObject *)mono_string_new(
      Root_Domain, (shellui_options() & bit) ? "1" : "0"));

  set_property_value(element, "Value", value.get());
}

void open_debug_settings() {
  MonoRoot manager(app_singleton("Sce.Vsh.ShellUI.Settings.Core", "UIManager"));
  MonoClass *push =
      manager.get() ? find_method_class(manager.get(), "Push", 3) : nullptr;

  if (!push) {
    hen_log(FAIL, "[Settings] No Push(xml, root, anim) on the UI manager");
    return;
  }

  Invoke<void>(pui_img, push, manager.get(), "Push",
               mono_string_new(Root_Domain, debug_settings_file()),
               mono_string_new(Root_Domain, debug_settings_root()), 0);
}

void settings_press_detour(MonoObject *instance, MonoObject *element,
                           MonoObject *event) {
  MonoHookScope active;

  if (!stopping() && element) {
    std::string id = get_property_value(element, "Id");

    if (id == "id_orbishen_debug_settings" && debug_row_needs_notice(element)) {
      MonoRoot manager(
          app_singleton("Sce.Vsh.ShellUI.Settings.Core", "UIManager"));
      MonoRoot scene(manager.get() ? get_property_object(
                                         mono_object_get_class(manager.get()),
                                         manager.get(), "CurrentScene")
                                   : nullptr);

      if (debug_settings_pressed(scene.get()))
        open_debug_settings();

      return;
    }

    if (id == "id_remote_play") {
      MonoRoot manager(
          app_singleton("Sce.Vsh.ShellUI.Settings.Core", "UIManager"));
      MonoRoot scene(manager.get() ? get_property_object(
                                         mono_object_get_class(manager.get()),
                                         manager.get(), "CurrentScene")
                                   : nullptr);

      show_remote_play(scene.get(), element);

      return;
    }

    if (queue_package_action(id)) {
      refresh_soon();
      return;
    }

    if (queue_toolbox_action(id)) {
      if (id == "id_clear_pkg_queue")
        refresh_soon();

      return;
    }

    if (queue_cheat_action(id, get_property_value(element, "Value")))
      return;

    if (queue_payload_action(id, get_property_value(element, "Value")))
      return;

    if (apply_overlay_choice(id, get_property_value(element, "Value")))
      return;

    if (uint64_t bit = setting_bit(id)) {
      std::string value = get_property_value(element, "Value");

      if (value == "0" || value == "1")
        queue_setting(bit, value == "1");

      return;
    }

    if (is_toolbox_placeholder(id))
      return;
  }

  original<void (*)(MonoObject *, MonoObject *, MonoObject *)>(
      settings_press_hook)(instance, element, event);
}

uint32_t overlay_list_elements[OVERLAY_DROPDOWN_COUNT];

void set_overlay_list_value(MonoObject *element, const char *id) {
  char value[4];

  snprintf(value, sizeof(value), "%d", overlay_choice_value(id));
  set_property_value(element, "Value", mono_string_new(Root_Domain, value));
}

void settings_create_detour(MonoObject *instance, MonoObject *element,
                            MonoObject *event) {
  MonoHookScope active;

  if (!stopping() && element) {
    std::string id = get_property_value(element, "Id");

    if (uint64_t bit = setting_bit(id)) {
      for (unsigned index = 0; index < SHELLUI_SETTING_COUNT; ++index)
        if (shellui_settings[index].bit == bit) {
          release_handle(&setting_elements[index]);
          setting_elements[index] = mono_gchandle_new(element, 0);
          setting_fresh[index] = true;
          break;
        }

      set_setting_element_value(element, bit);
    } else if (int integer = overlay_integer_index(id); integer >= 0) {
      create_slider_row(element, (unsigned)integer);
    } else if (is_overlay_choice(id)) {
      for (unsigned i = 0; i < OVERLAY_DROPDOWN_COUNT; ++i) {
        if (id != OverlayListId(i))
          continue;

        release_handle(&overlay_list_elements[i]);
        overlay_list_elements[i] = mono_gchandle_new(element, 0);
        set_overlay_list_value(element, OverlayListId(i));
      }
    } else if (is_toolbox_placeholder(id)) {
      Set_Property(mono_object_get_class(element), element, "Enabled", false);
    }
  }

  original<void (*)(MonoObject *, MonoObject *, MonoObject *)>(
      settings_create_hook)(instance, element, event);

  if (!stopping() && element) {
    bool enabled;
    std::string id = get_property_value(element, "Id");
    std::string package_text;

    if (package_element_text(id, package_text)) {
      uint32_t *slot = nullptr;

      for (auto &handle : package_elements) {
        MonoRoot existing(handle_target(handle));

        if (existing.get() && get_property_value(existing.get(), "Id") == id) {
          slot = &handle;
          break;
        }

        if (!existing.get() && !slot)
          slot = &handle;
      }

      if (slot) {
        release_handle(slot);
        *slot = mono_gchandle_new_weakref(element, 0);
      }
    }

    if (is_overlay_choice(id) && overlay_integer_index(id) < 0)
      set_overlay_list_value(element, id.c_str());

    if (is_cheat_page_row(id)) {
      MonoRoot page(get_property_object(mono_object_get_class(element), element,
                                        "Parent"));
      const std::string title = cheat_page_title();

      if (page.get() && get_property_value(page.get(), "Title") != title)
        set_property_value(page.get(), "Title",
                           mono_string_new(Root_Domain, title.c_str()));
    }

    if (payload_toggle_value(id, enabled)) {
      set_property_value(element, "Value",
                         mono_string_new(Root_Domain, enabled ? "1" : "0"));

      uint32_t *slot = nullptr;

      for (auto &handle : payload_elements) {
        MonoObject *existing = handle_target(handle);

        if (existing && get_property_value(existing, "Id") == id) {
          slot = &handle;
          break;
        }

        if (!existing && !slot)
          slot = &handle;
      }

      if (slot) {
        release_handle(slot);
        *slot = mono_gchandle_new(element, 0);
      }
    }
  }
}

#endif

