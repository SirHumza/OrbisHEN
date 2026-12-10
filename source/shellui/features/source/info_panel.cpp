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
#include "sdk_defs.h"
#include "system.h"
#include "system_includes.h"
#include "version.h"

#include "defs.h"
#include "funcs.h"

#include "overlay.h"
#include "utilities.h"

#include <time.h>


namespace {
enum InfoSection { kInfoSection, kNetworkSection, kSystemSection };

enum InfoKind {
  kSoftware,
  kReleaseMode,
  kStorage,
  kTrcCheck,
  kNpDebug,
  kOperationMode,
  kAddress,
  kMacAddress,
  kHostName,
  kSerial,
  kModel,
  kSystemName,
  kHenVersion,
  kInfoCount
};

struct InfoField {
  const char *label;
  InfoSection section;
};

constexpr InfoField info_fields[kInfoCount] = {
    {"System Software", kInfoSection},
    {"Release Check Mode", kInfoSection},
    {"HDD", kInfoSection},
    {"TRC Check Notifications", kInfoSection},
    {"NP Debug", kInfoSection},
    {"Operation Mode", kInfoSection},
    {"IP Address", kNetworkSection},
    {"MAC Address", kNetworkSection},
    {"DHCP Host Name", kNetworkSection},
    {"Serial No", kSystemSection},
    {"Model Name", kSystemSection},
    {"System Name", kSystemSection},
    {NAME_SYM, kSystemSection},
};

std::string device_value(size_t kind, const std::string &native);

std::string info_value(size_t kind, const std::string &native) {
  switch (kind) {
  case kTrcCheck:
    return "Disable";

  case kNpDebug:
    return "Off";

  case kHenVersion:
    return std::string(version_name) + "b" + build_number;

  default:
    return device_value(kind, native);
  }
}

std::vector<std::string> info_rows(int section, const std::string &native) {
  std::vector<std::string> lines;

  for (size_t kind = 0; kind < kInfoCount; kind++) {
    if (section >= 0 && info_fields[kind].section != section)
      continue;

    std::string value = info_value(kind, native);

    if (!value.empty())
      lines.push_back(std::string(info_fields[kind].label) +
                      (kind == kHenVersion ? " " : ": ") + value);
  }

  return lines;
}

#ifdef __ORBIS__

constexpr unsigned kStatusFrames = 60;
constexpr unsigned kPanelChildren = 32;

uint32_t area_handle;
uint32_t panel_handle;
uint32_t timer_handle;
bool was_visible;
bool timer_was_running;
unsigned panel_frames;

char status_address[64];
char status_host_name[256];
char status_system_name[65];

struct PanelLabel {
  uint32_t widget;
  uint32_t original;
  uint32_t replacement;
};

PanelLabel info_label;
PanelLabel network_label;
PanelLabel system_label;

std::string native_value(const std::string &text, const char *label) {
  std::string prefix = std::string(label) + ':';
  size_t start = text.find(prefix);

  if (start == std::string::npos || (start && text[start - 1] != '\n'))
    return "";

  start += prefix.size();

  size_t end = text.find_first_of("\r\n", start);

  if (end == std::string::npos)
    end = text.size();

  while (start < end && text[start] == ' ')
    start++;

  while (end > start && text[end - 1] == ' ')
    end--;

  return text.substr(start, end - start);
}

std::string device_value(size_t kind, const std::string &native) {
  switch (kind) {
  case kAddress:
    return status_address;

  case kHostName:
    return status_host_name;

  case kSystemName:
    return status_system_name;

  default:
    return native_value(native, info_fields[kind].label);
  }
}

void read_status() {
  snprintf(status_address, sizeof(status_address), "%s",
           net_text(NET_CTL_INFO_IP_ADDRESS).c_str());
  snprintf(status_host_name, sizeof(status_host_name), "%s",
           net_text(NET_CTL_INFO_DHCP_HOSTNAME).c_str());
  snprintf(status_system_name, sizeof(status_system_name), "%s",
           system_name_text().c_str());
}

MonoObject *label_text(MonoObject *widget) {
  return widget ? get_property_object(mono_object_get_class(widget), widget,
                                      "Text")
                : nullptr;
}

void restore_label(PanelLabel &label) {
  MonoObject *widget = handle_target(label.widget);

  if (widget && label.original &&
      label_text(widget) == handle_target(label.replacement))
    set_property_value(widget, "Text", handle_target(label.original));

  release_handle(&label.replacement);
  release_handle(&label.original);
  release_handle(&label.widget);
}

void update_label(PanelLabel &label, InfoSection section, bool refresh) {
  MonoObject *widget = handle_target(label.widget);
  MonoObject *current = label_text(widget);

  if (!current)
    return;

  MonoObject *replacement = handle_target(label.replacement);

  if (current == replacement && !refresh)
    return;

  if (current != replacement) {
    release_handle(&label.original);
    label.original = mono_gchandle_new(current, 0);
  }

  std::string text;

  for (const std::string &line :
       info_rows(section,
                 Mono_to_String((MonoString *)handle_target(label.original)))) {
    if (!text.empty())
      text += '\n';

    text += line;
  }

  if (!replacement || Mono_to_String((MonoString *)replacement) != text) {
    MonoRoot next((MonoObject *)mono_string_new(Root_Domain, text.c_str()));

    if (!next.get())
      return;

    release_handle(&label.replacement);
    label.replacement = mono_gchandle_new(next.get(), 0);
  }

  set_property_value(widget, "Text", handle_target(label.replacement));
}

void find_labels(MonoObject *panel) {
  MonoObject *child = get_field_value(panel, "firstChild");

  for (unsigned i = 0; child && i < kPanelChildren; i++) {
    std::string text = Mono_to_String((MonoString *)label_text(child));
    PanelLabel *slot = nullptr;

    if (text.rfind("System Software:", 0) == 0)
      slot = &info_label;
    else if (text.rfind("IP Address:", 0) == 0)
      slot = &network_label;
    else if (text.rfind("Serial No:", 0) == 0)
      slot = &system_label;

    if (slot && !slot->widget)
      slot->widget = mono_gchandle_new(child, 0);

    MonoObject *next = get_field_value(child, "nextSibling");

    if (next == child)
      break;

    child = next;
  }
}

void show_info_panel() {
  MonoObject *area = app_singleton("Sce.Vsh.ShellUI.TopMenu", "AreaManager");

  if (!area)
    return;

  if (handle_target(area_handle) != area)
    remove_info_panel();

  if (!panel_handle) {
    MonoObject *panel = get_field_value(area, "m_devKitPanel");
    MonoObject *timer = get_field_value(area, "m_updatePanelTimer");

    was_visible = panel && Get_Property<bool>(mono_object_get_class(panel),
                                              panel, "Visible");
    timer_was_running =
        timer &&
        !Get_Property<bool>(mono_object_get_class(timer), timer, "IsStopped");

    if (!panel) {
      int ok = 0;

      invoke_managed(
          find_method(mono_object_get_class(area), "createDevKitPanel", 0),
          area, nullptr, &ok);

      if (!ok)
        return;

      panel = get_field_value(area, "m_devKitPanel");
      timer = get_field_value(area, "m_updatePanelTimer");
    }

    if (!panel)
      return;

    area_handle = mono_gchandle_new(area, 0);
    panel_handle = mono_gchandle_new(panel, 0);

    if (timer) {
      timer_handle = mono_gchandle_new(timer, 0);
      call_method(timer, "Start", 0);
    }

    Set_Property<bool>(mono_object_get_class(panel), panel, "Visible", true);
    find_labels(panel);
  }

  bool refresh = (panel_frames++ % kStatusFrames) == 0;

  if (refresh) {
    read_status();

    if (!info_label.widget || !network_label.widget || !system_label.widget)
      find_labels(handle_target(panel_handle));
  }

  update_label(info_label, kInfoSection, refresh);
  update_label(network_label, kNetworkSection, refresh);
  update_label(system_label, kSystemSection, refresh);
}

void hide_info_panel() {
  remove_info_panel();

  MonoRoot area(app_singleton("Sce.Vsh.ShellUI.TopMenu", "AreaManager"));

  if (!area.get())
    return;

  MonoRoot panel(get_field_value(area.get(), "m_devKitPanel"));
  MonoRoot timer(get_field_value(area.get(), "m_updatePanelTimer"));

  if (timer.get())
    call_method(timer.get(), "Stop", 0);

  if (panel.get())
    Set_Property<bool>(mono_object_get_class(panel.get()), panel.get(),
                       "Visible", false);
}

#endif

}

void remove_info_panel() {
#ifdef __ORBIS__
  restore_label(info_label);
  restore_label(network_label);
  restore_label(system_label);

  MonoObject *timer = handle_target(timer_handle);

  if (timer && !timer_was_running)
    call_method(timer, "Stop", 0);

  MonoObject *panel = handle_target(panel_handle);

  if (panel && !was_visible)
    Set_Property<bool>(mono_object_get_class(panel), panel, "Visible", false);

  release_handle(&timer_handle);
  release_handle(&panel_handle);
  release_handle(&area_handle);

  was_visible = timer_was_running = false;
  panel_frames = 0;
#endif
}

void update_info_panel(bool wanted) {
#ifdef __ORBIS__
  if (wanted)
    show_info_panel();
  else
    hide_info_panel();
#endif
}
