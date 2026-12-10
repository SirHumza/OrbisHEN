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

unsigned resource_hook, start_settings_hook;
unsigned topmenu_string_hook, topmenu_image_hook;

MonoObject *resource_stream_detour(MonoObject *instance, MonoString *name) {
  MonoHookScope active;
  auto stock =
      original<MonoObject *(*)(MonoObject *, MonoString *)>(resource_hook);

  if (stopping())
    return stock(instance, name);

  const std::string resource = Mono_to_String(name);

  if (resource == "Sce.Vsh.ShellUI.src.Sce.Vsh.ShellUI.Settings."
                  "Plugins.orbishen_toolbox.xml") {
    if (auto *stream = new_mono_xml_from_string(build_toolbox_xml())) {
      return stream;
    }
  }

  if (const std::string key = package_source_key(resource); !key.empty()) {
    const std::string xml = package_source_xml(key);

    if (auto *stream = xml.empty() ? nullptr : new_mono_xml_from_string(xml)) {
      return stream;
    }
  }

  if (is_overlay_order_resource(resource)) {
    const std::string xml = overlay_order_xml();

    if (auto *stream = xml.empty() ? nullptr : new_mono_xml_from_string(xml)) {
      return stream;
    }
  }

  if (const std::string key = plugin_auto_key(resource); !key.empty()) {
    const std::string xml = plugin_auto_xml(key);

    if (auto *stream = xml.empty() ? nullptr : new_mono_xml_from_string(xml)) {
      return stream;
    }
  }

  static constexpr char root_page[] = ".SettingsRoot.data.settings_root.xml";

  if (resource.size() > sizeof(root_page) - 1 &&
      !resource.compare(resource.size() - (sizeof(root_page) - 1),
                        std::string::npos, root_page)) {
    const std::string xml =
        settings_root_xml(stream_to_string(stock(instance, name)));
    MonoObject *stream = xml.empty() ? nullptr : new_mono_xml_from_string(xml);

    if (!stream)
      hen_log(WARN, "[Settings] Root page left as the firmware has it");

    if (stream)
      return stream;
  }

  return stock(instance, name);
}

void ps_plus_launch_detour(MonoObject *) {
  MonoHookScope active;

  if (stopping())
    return;

  MonoRoot uri((MonoObject *)mono_string_new(
      Root_Domain, "pssettings:play?mode=settings&function=orbishen_toolbox"));

  bool ok =
      uri.get() && boot_and_add((MonoString *)uri.get(), nullptr, nullptr);

  if (!ok)
    hen_log(FAIL, "[Toolbox] Settings launch failed");
}

MonoString *ps_plus_launch_url_detour(MonoObject *) {
  MonoHookScope active;

  return mono_string_new(
      Root_Domain, "pssettings:play?mode=settings&function=orbishen_toolbox");
}

void start_settings_detour(MonoObject *instance) {
  MonoHookScope active;

  if (!stopping()) {
    MonoRoot key((MonoObject *)mono_string_new(Root_Domain, "function"));
    void *key_args[] = {key.get()};
    auto *function =
        (MonoString *)call_method(instance, "get_Item", 1, key_args);

    if (Mono_to_String(function) == "orbishen_toolbox") {
      MonoRoot section_key(
          (MonoObject *)mono_string_new(Root_Domain, "section"));
      void *section_args[] = {section_key.get()};
      MonoRoot section(call_method(instance, "get_Item", 1, section_args));
      const char *page =
          toolbox_page(Mono_to_String((MonoString *)section.get()));
      MonoRoot manager(
          app_singleton("Sce.Vsh.ShellUI.Settings.Core", "UIManager"));

      auto *ui = manager.get() ? manager.get()
                               : get_field_value(instance, "uiManager");
      MonoRoot ui_root(ui);
      MonoRoot file(
          (MonoObject *)mono_string_new(Root_Domain, "orbishen_toolbox.xml"));
      MonoRoot root((MonoObject *)mono_string_new(Root_Domain, page));
      int transition = 0, ok = 0;
      void *args[] = {file.get(), root.get(), &transition};

      if (ui_root.get())
        invoke_managed(
            find_method(mono_object_get_class(ui_root.get()), "Push", 3),
            ui_root.get(), args, &ok);

      if (!ok)
        hen_log(WARN, "[Toolbox] UIManager.Push unavailable");

      return;
    }
  }

  original<void (*)(MonoObject *)>(start_settings_hook)(instance);
}

unsigned ps_plus_text_hook;
static uint32_t ps_plus_panel;
static constexpr const char *ps_plus_caption =
    "Payloads, plugins, cheats, packages and settings";

static void
collect_labels(MonoObject *widget,
               std::vector<std::pair<MonoObject *, std::string>> &out,
               int depth) {
  for (MonoObject *child =
           widget && depth < 8
               ? call_method(widget, "get_FirstChildBase", 0, nullptr)
               : nullptr;
       child; child = call_method(child, "get_NextSiblingBase", 0, nullptr)) {
    std::string text = get_property_value(child, "Text");

    if (!text.empty())
      out.emplace_back(child, text);

    collect_labels(child, out, depth + 1);
  }
}

MonoObject *ps_plus_panel_detour(MonoObject *plugin) {
  MonoHookScope active;
  MonoObject *widget =
      original<MonoObject *(*)(MonoObject *)>(ps_plus_text_hook)(plugin);

  if (ps_plus_panel)
    mono_gchandle_free(ps_plus_panel);

  ps_plus_panel = widget ? mono_gchandle_new_weakref(widget, false) : 0;
  return widget;
}

void refresh_ps_plus_caption() {
  MonoObject *widget =
      ps_plus_panel ? mono_gchandle_get_target(ps_plus_panel) : nullptr;

  if (!widget)
    return;

  MonoRoot root(widget);
  std::vector<std::pair<MonoObject *, std::string>> labels;

  collect_labels(widget, labels, 0);

  for (auto &label : labels) {
    if (label.second == ps_plus_caption ||
        label.second.find(" Toolbox") != std::string::npos)
      continue;

    static bool logged;

    if (!logged) {
      logged = true;
      hen_log(INFO, "[Toolbox] Replaced PS Plus panel text: %s",
              label.second.c_str());
    }

    set_property_value(label.first, "Text",
                       mono_string_new(Root_Domain, ps_plus_caption));
  }
}

MonoString *top_menu_string_detour(MonoString *name, MonoObject *list) {
  MonoHookScope active;

  const std::string key = stopping() ? std::string() : Mono_to_String(name);

  if (key == "msg_psplus_long")
    return mono_string_new(Root_Domain, TOOLBOX_TITLE);

  return original<MonoString *(*)(MonoString *, MonoObject *)>(
      topmenu_string_hook)(name, list);
}

void top_menu_image_detour(void *a, void *b, MonoString *uri, void *d, void *e,
                           void *f) {
  MonoHookScope active;
  MonoRoot replacement(
      !stopping() && Mono_to_String(uri) == "cxml://TopMenuPlugin/tex_plus"
          ? (MonoObject *)mono_string_new(Root_Domain, LOGO_URI)
          : nullptr);

  original<void (*)(void *, void *, MonoString *, void *, void *, void *)>(
      topmenu_image_hook)(
      a, b, replacement.get() ? (MonoString *)replacement.get() : uri, d, e, f);
}

#endif

