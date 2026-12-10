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

#include "log.h"
#include "payload.h"
#include "system.h"
#include "system_includes.h"

#include "xml.h"

#include "defs.h"
#include "folders.h"
#include "funcs.h"
#include "helpers.h"
#include "nav_patch.h"
#include "overlay.h"
#include "shellui_hooks.h"
#include "ui.h"
#include "utilities.h"

#include <cmath>
#include <sys/syscall.h>

#ifdef __ORBIS__

constexpr int kPadSquare = 0x10;
constexpr int kPadTriangle = 0x20;
constexpr int kPadL1 = 0x400;
constexpr int kPadR1 = 0x800;

static std::vector<std::string> page_field_ids(MonoObject *page,
                                               const char *field) {
  std::vector<std::string> ids;
  MonoRoot items(get_field_value(page, field));

  if (!items.get())
    return ids;

  int count = MonoResult<int>(call_method(items.get(), "get_Count", 0));

  for (int i = 0; i < count && i < 256; ++i) {
    void *args[] = {&i};
    MonoRoot child(call_method(items.get(), "get_Item", 1, args));

    if (child.get())
      ids.push_back(get_property_value(child.get(), "Id"));
  }

  return ids;
}

static std::vector<std::string> page_row_ids(MonoObject *page) {
  return page_field_ids(page, "listItems");
}

static bool movable_row(const std::string &id) {
  std::string prefix, key;

  return payload_row_key(id, prefix, key) || overlay_row_number(id) >= 0;
}

static std::vector<std::string> live_payload_rows(MonoObject *element) {
  std::vector<std::string> ids;
  MonoRoot parent(
      get_property_object(mono_object_get_class(element), element, "Parent"));

  if (!parent.get()) {
    hen_log(WARN, "[Payload] Row has no parent page");
    return ids;
  }

  for (const auto &id : page_row_ids(parent.get()))
    if (movable_row(id))
      ids.push_back(id);

  return ids;
}

static bool queue_overlay_rows(const std::vector<std::string> &ids) {
  unsigned rows[overlay_row_count];
  unsigned seen = 0;

  if (ids.size() != overlay_row_count)
    return false;

  for (size_t i = 0; i < ids.size(); ++i) {
    int row = overlay_row_number(ids[i]);

    if (row < 0 || row >= (int)overlay_row_count || (seen & (1u << row)))
      return false;

    seen |= 1u << row;
    rows[i] = (unsigned)row;
  }

  queue_number(SHELLUI_NUMBER_ORDER, overlay_order_code(rows));

  return true;
}

static bool move_payload_row(MonoObject *manager, MonoObject *element,
                             const std::string &id, bool up) {
  if (!movable_row(id))
    return false;

  const bool overlay = overlay_row_number(id) >= 0;
  const auto rows = live_payload_rows(element);
  size_t index = rows.size();

  for (size_t i = 0; i < rows.size(); ++i)
    if (rows[i] == id) {
      index = i;
      break;
    }

  if (index == rows.size() || (up ? index == 0 : index + 1 >= rows.size()))
    return false;

  const std::string neighbour = rows[up ? index - 1 : index + 1];
  const char *place = up ? "InsertMenuItem" : "AddMenuItem";
  MonoClass *remove = find_method_class(manager, "RemoveMenuItem", 1);
  MonoClass *add = find_method_class(manager, place, 2);
  MonoRoot data(
      get_property_object(mono_object_get_class(element), element, "Data"));

  if (!remove || !add || !data.get()) {
    hen_log(WARN, "[Payload] Move unavailable: remove=%d %s=%d data=%d",
            remove != nullptr, place, add != nullptr, data.get() != nullptr);

    return false;
  }

  Invoke<void>(pui_img, remove, manager, "RemoveMenuItem",
               mono_string_new(Root_Domain, id.c_str()));
  Invoke<void>(pui_img, add, manager, place, data.get(),
               mono_string_new(Root_Domain, neighbour.c_str()));

  if (MonoClass *focus = find_method_class(manager, "FocusTo", 1))
    Invoke<void>(pui_img, focus, manager, "FocusTo",
                 mono_string_new(Root_Domain, id.c_str()));

  MonoClass *get = find_method_class(manager, "GetElement", 1);
  MonoRoot moved(
      get ? Invoke<MonoObject *>(pui_img, get, manager, "GetElement",
                                 mono_string_new(Root_Domain, id.c_str()))
          : nullptr);
  const auto after = moved.get() ? live_payload_rows(moved.get()) : rows;

  if (overlay) {
    const bool queued = queue_overlay_rows(after);

    if (!queued)
      hen_log(WARN, "[Overlay] Display order could not be queued");

    return true;
  }

  if (!queue_payload_order(after))
    hen_log(ERROR, "[Payload] Load order could not be queued");

  return true;
}

static MonoObject *static_field(MonoClass *klass, const char *name) {
  auto *field = klass ? mono_class_get_field_from_name(klass, name) : nullptr;

  return field ? mono_field_get_value_object(Root_Domain, field, nullptr)
               : nullptr;
}

static void set_scene_hint(MonoObject *scene, const char *key_name,
                           const char *text) {
  MonoRoot key(static_field(pui_class(pui_ui2, "FrameScene"), key_name));

  if (!key.get())
    return;

  void *get_args[] = {key.get()};
  MonoRoot current(call_method(scene, "GetExtendedProperty", 1, get_args));
  std::string shown;

  if (current.get() &&
      !strcmp(mono_class_get_name(mono_object_get_class(current.get())),
              "String"))
    shown = Mono_to_String(reinterpret_cast<MonoString *>(current.get()));

  if (shown == (text ? text : "") && (text || !current.get()))
    return;

  MonoRoot value(text ? (MonoObject *)mono_string_new(Root_Domain, text)
                      : nullptr);
  void *set_args[] = {key.get(), value.get()};
  int ok = 0;

  invoke_managed(
      find_method(mono_object_get_class(scene), "SetExtendedProperty", 2),
      scene, set_args, &ok);

  if (!ok)
    hen_log(WARN, "[Footer] %s %s FAILED", key_name, text ? text : "cleared");
}

static MonoObject *framed_scene(MonoObject *manager) {
  MonoRoot frame(get_property_object(mono_object_get_class(manager), manager,
                                     "FrameScene"));

  if (frame.get())
    if (MonoObject *target =
            get_property_object(mono_object_get_class(frame.get()), frame.get(),
                                "ExtendetPropertyTarget"))
      return target;

  return get_property_object(mono_object_get_class(manager), manager,
                             "CurrentScene");
}

static unsigned refresh_countdown;

void refresh_soon() { refresh_countdown = 90; }

static MonoObject *make_element_data(const ToolboxRow &row) {
  auto *base = mono_class_from_name(
      AppSystem_img, "Sce.Vsh.ShellUI.Settings.Core", "ElementData");
  auto *create = find_method(base, "Create", 1);

  if (!create)
    return nullptr;

  void *args[] = {mono_string_new(Root_Domain, row.tag.c_str())};
  MonoObject *data = invoke_managed(create, nullptr, args);

  if (!data)
    return nullptr;

  MonoRoot held(data);

  const std::pair<const char *, const std::string *> fields[] = {
      {"Id", &row.id},
      {"Title", &row.title},
      {"SecondTitle", &row.second_title},
      {"Icon", &row.icon},
      {"File", &row.file},
      {"Confirm", &row.confirm}};

  for (const auto &[property, value] : fields)
    if (!value->empty())
      set_property_value(data, property,
                         mono_string_new(Root_Domain, value->c_str()));

  return data;
}

static std::string current_page_id(MonoObject *manager) {
  MonoRoot history(call_method(manager, "GetPageHistory", 0));
  int depth = history.get()
                  ? MonoResult<int>(call_method(history.get(), "get_Count", 0))
                  : 0;

  if (depth <= 0)
    return {};

  int last = depth - 1;
  void *index_args[] = {&last};
  MonoRoot entry(call_method(history.get(), "get_Item", 1, index_args));
  auto *page_id = entry.get() ? get_field_value(entry.get(), "Id") : nullptr;

  return page_id ? Mono_to_String(reinterpret_cast<MonoString *>(page_id))
                 : std::string();
}

static void refresh_page_rows(MonoObject *manager) {
  const std::string page = current_page_id(manager);

  if (page.empty())
    return;

  std::vector<ToolboxRow> fresh;

  if (!toolbox_page_rows(page, fresh))
    return;

  MonoRoot scene(get_property_object(mono_object_get_class(manager), manager,
                                     "CurrentScene"));

  if (!scene.get())
    return;

  if (!get_field_value(scene.get(), "listItems")) {
    hen_log(WARN,
            "[Toolbox] Refresh: the current scene is not a settings page");
    return;
  }

  auto live = page_field_ids(scene.get(), "elements");

  if (live.empty())
    live = page_row_ids(scene.get());

  MonoClass *remove = find_method_class(manager, "RemoveMenuItem", 1);
  MonoClass *add = find_method_class(manager, "AddMenuItem", 2);
  MonoClass *insert = find_method_class(manager, "InsertMenuItem", 2);
  MonoClass *get = find_method_class(manager, "GetElement", 1);
  MonoClass *reset = find_method_class(manager, "ResetMenuItem", 1);

  if (!remove || !add || !insert || !get)
    return;

  auto shown = [&](const std::string &id) {
    if (std::find(live.begin(), live.end(), id) != live.end())
      return true;

    return Invoke<MonoObject *>(pui_img, get, manager, "GetElement",
                                mono_string_new(Root_Domain, id.c_str())) !=
           nullptr;
  };

  MonoRoot focused(call_method(manager, "GetFocusedMenuItem", 0));
  const std::string focus =
      focused.get() ? get_property_value(focused.get(), "Id") : std::string();
  unsigned dropped = 0, added = 0;
  std::string first_kept;

  for (const auto &id : live) {
    if (id.empty() || id[0] == '_')
      continue;

    bool wanted = false;

    for (const auto &row : fresh)
      wanted |= row.id == id;

    if (wanted) {
      if (first_kept.empty())
        first_kept = id;

      continue;
    }

    Invoke<void>(pui_img, remove, manager, "RemoveMenuItem",
                 mono_string_new(Root_Domain, id.c_str()));
    ++dropped;
  }

  std::string previous;

  for (const auto &row : fresh) {
    if (shown(row.id)) {
      MonoRoot element(
          Invoke<MonoObject *>(pui_img, get, manager, "GetElement",
                               mono_string_new(Root_Domain, row.id.c_str())));
      MonoRoot data(element.get() ? get_property_object(
                                        mono_object_get_class(element.get()),
                                        element.get(), "Data")
                                  : nullptr);

      if (data.get() &&
          (get_property_value(data.get(), "Title") != row.title ||
           get_property_value(data.get(), "SecondTitle") != row.second_title)) {
        set_property_value(data.get(), "Title",
                           mono_string_new(Root_Domain, row.title.c_str()));
        set_property_value(
            data.get(), "SecondTitle",
            mono_string_new(Root_Domain, row.second_title.c_str()));

        if (reset)
          Invoke<void>(pui_img, reset, manager, "ResetMenuItem",
                       mono_string_new(Root_Domain, row.id.c_str()));
      }
    } else if (row.tag == "toggle_switch" || row.tag == "label" ||
               row.tag == "button" || row.tag == "link") {
      MonoRoot data(make_element_data(row));

      if (data.get()) {
        if (previous.empty() && !first_kept.empty())
          Invoke<void>(pui_img, insert, manager, "InsertMenuItem", data.get(),
                       mono_string_new(Root_Domain, first_kept.c_str()));
        else
          Invoke<void>(pui_img, add, manager, "AddMenuItem", data.get(),
                       mono_string_new(Root_Domain, previous.c_str()));

        ++added;
      }
    } else {
      continue;
    }

    previous = row.id;

    if (first_kept.empty())
      first_kept = row.id;
  }

  const auto settled = page_row_ids(scene.get());
  std::vector<std::string> wanted_order;

  for (const auto &row : fresh)
    if (std::find(settled.begin(), settled.end(), row.id) != settled.end())
      wanted_order.push_back(row.id);

  unsigned reseated = 0;

  if (wanted_order.size() == settled.size() && wanted_order != settled)
    for (size_t i = 1; i < wanted_order.size(); ++i) {
      MonoRoot element(Invoke<MonoObject *>(
          pui_img, get, manager, "GetElement",
          mono_string_new(Root_Domain, wanted_order[i].c_str())));
      MonoRoot data(element.get() ? get_property_object(
                                        mono_object_get_class(element.get()),
                                        element.get(), "Data")
                                  : nullptr);

      if (!data.get())
        continue;

      Invoke<void>(pui_img, remove, manager, "RemoveMenuItem",
                   mono_string_new(Root_Domain, wanted_order[i].c_str()));
      Invoke<void>(pui_img, add, manager, "AddMenuItem", data.get(),
                   mono_string_new(Root_Domain, wanted_order[i - 1].c_str()));
      ++reseated;
    }

  if ((dropped || added || reseated) && !focus.empty())
    if (MonoClass *focus_to = find_method_class(manager, "FocusTo", 1)) {
      const auto final_rows = page_row_ids(scene.get());
      const std::string target = std::find(final_rows.begin(), final_rows.end(),
                                           focus) != final_rows.end()
                                     ? focus
                                 : final_rows.empty() ? std::string()
                                                      : final_rows.front();

      if (!target.empty())
        Invoke<void>(pui_img, focus_to, manager, "FocusTo",
                     mono_string_new(Root_Domain, target.c_str()));
    }
}

void sync_debug_row() {
  static constexpr const char *kRow = "id_orbishen_debug_settings";
  static unsigned ticks, checks, seen = ~0u;
  const unsigned wanted =
      shellui_number_value(SHELLUI_NUMBER_DEBUG_MENU) != SHELLUI_DEBUG_MENU_OFF;

  if (seen == ~0u)
    seen = wanted;

  if (wanted != seen) {
    seen = wanted;
    checks = 400;
  }

  if (!checks || ticks++ % 15)
    return;

  --checks;

  MonoRoot manager(app_singleton("Sce.Vsh.ShellUI.Settings.Core", "UIManager"));

  if (!manager.get())
    return;

  MonoRoot focused(call_method(manager.get(), "GetFocusedMenuItem", 0));

  if (!focused.get() ||
      !toolbox_root_row(get_property_value(focused.get(), "Id")))
    return;

  MonoClass *get = find_method_class(manager.get(), "GetElement", 1);
  MonoClass *remove = find_method_class(manager.get(), "RemoveMenuItem", 1);
  MonoClass *add = find_method_class(manager.get(), "AddMenuItem", 2);

  if (!get || !remove || !add)
    return;

  checks = 0;

  const bool shown =
      Invoke<MonoObject *>(pui_img, get, manager.get(), "GetElement",
                           mono_string_new(Root_Domain, kRow)) != nullptr;

  if (shown == (bool)wanted)
    return;

  if (!wanted) {
    Invoke<void>(pui_img, remove, manager.get(), "RemoveMenuItem",
                 mono_string_new(Root_Domain, kRow));
    return;
  }

  std::vector<ToolboxRow> rows;

  if (!toolbox_page_rows("id_orbishen_toolbox", rows, true))
    return;

  std::string previous;

  for (const auto &row : rows) {
    if (row.id != kRow) {
      previous = row.id;
      continue;
    }

    MonoRoot data(make_element_data(row));

    if (data.get() && !previous.empty()) {
      Invoke<void>(pui_img, add, manager.get(), "AddMenuItem", data.get(),
                   mono_string_new(Root_Domain, previous.c_str()));
    }

    return;
  }
}

static void sync_cheats_header(MonoObject *manager, MonoObject *framed) {
  MonoRoot page(get_property_object(mono_object_get_class(manager), manager,
                                    "CurrentScene"));
  const std::string id =
      page.get() ? get_property_value(page.get(), "Id") : std::string();

  if (id != "id_cheats" || page.get() != framed)
    return;

  const std::string title = cheat_page_title();

  if (get_property_value(page.get(), "Title") != title)
    set_property_value(page.get(), "Title",
                       mono_string_new(Root_Domain, title.c_str()));

  set_scene_hint(page.get(), "Title", title.c_str());
}

void sync_footer_hints() {
  static unsigned ticks;

  static unsigned cheats_seen;
  const unsigned cheats_now = cheat_catalogue_generation();

  if (cheats_now != cheats_seen) {
    cheats_seen = cheats_now;

    if (!refresh_countdown)
      refresh_countdown = 1;
  }

  bool refresh = false;

  if (refresh_countdown) {
    --refresh_countdown;
    refresh = refresh_countdown == 60 || refresh_countdown == 0;
  }

  if (!refresh && ticks++ % 15)
    return;

  MonoRoot manager(app_singleton("Sce.Vsh.ShellUI.Settings.Core", "UIManager"));

  if (!manager.get())
    return;

  if (refresh) {
    refresh_page_rows(manager.get());
    return;
  }

  static std::string shown;
  const std::string page = current_page_id(manager.get());

  if (page != shown) {
    shown = page;

    if (page == "id_pkg_installer" || page == "id_payload_list" ||
        page == "id_auto_payloads" || page == "id_plugins" ||
        !page.rfind(kPackagePagePrefix, 0) || !page.rfind(kPluginAutoPage, 0)) {
      request_storage_refresh();
      refresh_countdown = 90;
    }
  }

  MonoRoot scene(framed_scene(manager.get()));

  if (!scene.get())
    return;

  sync_qr_page(scene.get(), page);

  MonoRoot focused(call_method(manager.get(), "GetFocusedMenuItem", 0));
  std::string id =
      focused.get() ? get_property_value(focused.get(), "Id") : std::string();
  const bool wanted = movable_row(id);
  const bool cheats = page == "id_cheats";

  if (cheats)
    sync_cheats_header(manager.get(), scene.get());

  const bool tabs = cheats && cheat_tab_count() > 1;

  set_scene_hint(scene.get(), "Square",
                 queue_target(id).empty() ? nullptr : "Remove");
  set_scene_hint(scene.get(), "L1",
                 tabs     ? "Previous File"
                 : wanted ? "Move Up"
                          : nullptr);
  set_scene_hint(scene.get(), "R1",
                 tabs     ? "Next File"
                 : wanted ? "Move Down"
                          : nullptr);
}

void handle_pad_buttons() {
  static int previous;
  int down = read_pad_buttons_down();

  if (down == previous)
    return;

  previous = down;

  if (!(down & (kPadSquare | kPadTriangle | kPadL1 | kPadR1)) ||
      (down & kPadL1 && down & kPadR1))
    return;

  MonoRoot manager(app_singleton("Sce.Vsh.ShellUI.Settings.Core", "UIManager"));

  if (!manager.get())
    return;

  if (down & kPadSquare) {
    MonoRoot row(call_method(manager.get(), "GetFocusedMenuItem", 0));

    if (row.get() &&
        queue_package_removal(get_property_value(row.get(), "Id"))) {
      refresh_soon();
    }

    return;
  }

  if (down & kPadTriangle) {
    request_catalogue_refresh();
    refresh_countdown = 90;

    return;
  }

  const bool up = down & kPadL1;

  if (current_page_id(manager.get()) == "id_cheats") {
    if (step_cheat_tab(up ? -1 : 1)) {
      refresh_countdown = 1;
    }

    return;
  }

  MonoRoot focused(call_method(manager.get(), "GetFocusedMenuItem", 0));

  if (!focused.get()) {
    hen_log(WARN, "[Payload] No focused menu item to move");
    return;
  }

  const std::string id = get_property_value(focused.get(), "Id");

  move_payload_row(manager.get(), focused.get(), id, up);
}

void sync_setting_elements() {
  static unsigned package_ticks;

  if (!(package_ticks++ % 4))
    for (auto handle : package_elements) {
      MonoRoot element(handle_target(handle));

      if (!element.get())
        continue;

      std::string id = get_property_value(element.get(), "Id"), text;

      if (!package_element_text(id, text) || text.empty())
        continue;

      const char *property =
          id == "id_pkg_upload_hint" ? "Title" : "SecondTitle";

      if (get_property_value(element.get(), property) == text)
        continue;

      if (!set_property_value(element.get(), property,
                              mono_string_new(Root_Domain, text.c_str())))
        continue;

      MonoRoot manager(get_property_object(mono_object_get_class(element.get()),
                                           element.get(), "UIManager"));
      MonoRoot key(get_property_object(mono_object_get_class(element.get()),
                                       element.get(), "Id"));
      void *args[] = {key.get()};

      if (manager.get() && key.get())
        call_method(manager.get(), "ResetMenuItem", 1, args);
    }

  for (auto handle : payload_elements) {
    MonoRoot element(handle_target(handle));

    if (!element.get())
      continue;

    const std::string row = get_property_value(element.get(), "Id");
    bool enabled, changed = false;

    if (payload_toggle_value(row, enabled)) {
      const char *value = enabled ? "1" : "0";

      if (get_property_value(element.get(), "Value") != value) {
        set_property_value(element.get(), "Value",
                           mono_string_new(Root_Domain, value));
        changed = true;
      }
    }

    std::string title;

    if (payload_row_title(row, title) &&
        get_property_value(element.get(), "Title") != title &&
        set_property_value(element.get(), "Title",
                           mono_string_new(Root_Domain, title.c_str())))
      changed = true;

    if (!changed)
      continue;

    MonoRoot manager(get_property_object(mono_object_get_class(element.get()),
                                         element.get(), "UIManager"));
    MonoRoot id(get_property_object(mono_object_get_class(element.get()),
                                    element.get(), "Id"));
    void *args[] = {id.get()};

    if (manager.get() && id.get())
      call_method(manager.get(), "ResetMenuItem", 1, args);
  }

  static long elfldr_checked;
  const long now = uptime_ms();

  if (!(shellui_options() & SHELLUI_OPTION_ELFLDR) &&
      now - elfldr_checked >= 2000) {
    elfldr_checked = now;

    if (port_open(ELFLDR_PORT)) {
      queue_setting(SHELLUI_OPTION_ELFLDR, true);
    }
  }

  for (unsigned i = 0; i < SHELLUI_SETTING_COUNT; ++i) {
    MonoRoot element(handle_target(setting_elements[i]));

    if (!element.get())
      continue;

    const uint64_t bit = shellui_settings[i].bit;
    const char *value = (shellui_options() & bit) ? "1" : "0";
    const bool fresh = setting_fresh[i];

    setting_fresh[i] = false;

    if (!fresh && get_property_value(element.get(), "Value") == value)
      continue;

    set_setting_element_value(element.get(), bit);

    MonoRoot manager(get_property_object(mono_object_get_class(element.get()),
                                         element.get(), "UIManager"));
    MonoRoot id(get_property_object(mono_object_get_class(element.get()),
                                    element.get(), "Id"));
    void *args[] = {id.get()};

    if (manager.get() && id.get())
      call_method(manager.get(), "ResetMenuItem", 1, args);
  }

  for (unsigned i = 0; i < OVERLAY_DROPDOWN_COUNT; ++i) {
    MonoRoot element(handle_target(overlay_list_elements[i]));

    if (!element.get())
      continue;

    std::string value = std::to_string(overlay_choice_value(OverlayListId(i)));

    if (get_property_value(element.get(), "Value") == value)
      continue;

    set_overlay_list_value(element.get(), OverlayListId(i));

    MonoRoot manager(get_property_object(mono_object_get_class(element.get()),
                                         element.get(), "UIManager"));
    MonoRoot id(get_property_object(mono_object_get_class(element.get()),
                                    element.get(), "Id"));
    void *args[] = {id.get()};

    if (manager.get() && id.get())
      call_method(manager.get(), "ResetMenuItem", 1, args);
  }
}

#endif

