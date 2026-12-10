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
#include "globals.h"
#include "shellui.h"
#include "system_includes.h"
#include "xml.h"

#include "defs.h"
#include "folders.h"
#include "funcs.h"
#include "helpers.h"
#include "shellui_hooks.h"
#include "toolbox_internal.h"


namespace {

const char *linked_file(const char *id) {
  if (!strcmp(id, "id_orbishen_debug_settings"))
    return kDebugSettingsFile;

  if (!strcmp(id, "id_overlay_order"))
    return kOverlayOrderFile;


  return nullptr;
}

std::string fan_reset_text() {
#ifdef __ORBIS__
  unsigned stock = __atomic_load_n(&api->fan_stock, __ATOMIC_ACQUIRE);
#endif

  if (stock >= FAN_TARGET_MIN && stock <= FAN_TARGET_MAX)
    return "Back to the stock " + std::to_string(stock) + " °C";

  return "The stock target is not known yet";
}

std::string item_detail(const ToolboxItem &item) {
  if (!strcmp(item.id, "id_config_fan_reset"))
    return fan_reset_text();

#ifdef __ORBIS__
  std::string text;

  if (toolbox_slider_text(item.id, text))
    return text;

  if (is_toolbox_placeholder(item.id))
    return std::string("Placeholder - ") + item.detail;
#endif

  return item.detail;
}

void append_page(XMLDocument &doc, XMLElement *list, const char *page);

static void set_confirm(XMLElement *element, const char *text) {
  element->SetAttribute("confirm", text);
  element->SetAttribute("confirm_phrase", kConfirmPhrase);
}

void append_item(XMLDocument &doc, XMLElement *list, const ToolboxItem &item,
                 int &list_value) {
  const char *file = linked_file(item.id);
  bool section = !strcmp(item.type, "setting_list");
  bool dropdown = !strcmp(item.type, "list");
  bool gated = !strcmp(item.id, "id_orbishen_debug_settings") &&
               !number_setting(SHELLUI_NUMBER_DEBUG_WARNED);

  if (gated)
    file = nullptr;

  XMLElement *element =
      add_row(doc, list,
              file    ? "link"
              : gated ? "button"
                      : item.type,
              item.id, item.title, item_detail(item), icon_for(item));

  if (file) {
    element->SetAttribute("file", file);
    return;
  }


  if (!strcmp(item.id, "id_services"))
    element->SetAttribute("initial_focus_to", "id_config_services_elfldr");

  if (!strcmp(item.id, "id_button_update_toolbox"))
    set_confirm(element, update_confirm_text);

  if (!strcmp(item.id, "id_dl_all_cheats"))
    set_confirm(element, "Download every cheat? This can take a while, and "
                         "it keeps going in the background.");

  if (!strcmp(item.type, "list_item"))
    element->SetAttribute("value", list_value++);

#ifdef __ORBIS__
  if (is_toolbox_placeholder(item.id))
    element->SetAttribute("enabled", false);

  if (!strcmp(item.type, "toggle_switch"))
    element->SetAttribute(
        "value", (shellui_options() & setting_bit(item.id)) ? "1" : "0");

  if (dropdown)
    element->SetAttribute("value", is_overlay_choice(item.id)
                                       ? overlay_choice_value(item.id)
                                       : 0);
#endif

  append_about_page(doc, element, item.id);

  if (section || dropdown)
    append_page(doc, element, item.id);
}

void append_page(XMLDocument &doc, XMLElement *list, const char *page) {
  int list_value = 0;

  append_qr_text(doc, list, page);

  if (!strcmp(page, "id_plugins"))
    append_plugins(doc, list);

  if (!strcmp(page, "id_cheats"))
    append_cheats(doc, list);

  if (!strcmp(page, "id_pkg_queue"))
    append_queue(doc, list);

  if (!strcmp(page, "id_payload_list") || !strcmp(page, "id_auto_payloads"))
    append_payloads(doc, list, !strcmp(page, "id_auto_payloads"));


  for (const ToolboxItem &item : toolbox_items) {
    if (strcmp(page, item.parent))
      continue;

    if (!strcmp(item.id, "id_orbishen_debug_settings") &&
        number_setting(SHELLUI_NUMBER_DEBUG_MENU) == SHELLUI_DEBUG_MENU_OFF)
      continue;


    append_item(doc, list, item, list_value);
  }

  if (!strcmp(page, "id_pkg_installer"))
    append_packages(doc, list);

#ifdef __ORBIS__
  if (!strcmp(page, "id_payload_list") || !strcmp(page, "id_auto_payloads") ||
      !strcmp(page, "id_plugins") || !strcmp(page, "id_cheats") ||
      !strcmp(page, "id_pkg_installer") || !strcmp(page, "id_pkg_queue"))
    append_footer(doc, list);
#endif
}
}

#ifdef __ORBIS__

static unsigned drop_rows(XMLElement *parent,
                          const std::vector<const char *> &rows) {
  unsigned dropped = 0;

  for (XMLElement *row = parent->FirstChildElement(); row;) {
    XMLElement *next = row->NextSiblingElement();
    const char *id = row->Attribute("id");
    bool drop = false;

    for (const char *hidden : rows)
      drop = drop || (id && !strcmp(id, hidden));

    if (drop) {
      parent->DeleteChild(row);
      dropped++;
    } else {
      dropped += drop_rows(row, rows);
    }

    row = next;
  }

  return dropped;
}

std::string settings_root_xml(const std::string &stock) {
  XMLDocument doc;

  if (stock.empty() || doc.Parse(stock.c_str(), stock.size()) != XML_SUCCESS)
    return {};

  XMLElement *root = doc.RootElement();
  XMLElement *list = root ? root->FirstChildElement("setting_list") : nullptr;

  if (!list)
    return {};

  XMLElement *debug = nullptr;

  if (shellui_options() & SHELLUI_OPTION_HIDE_PSN)
    drop_rows(list, {"update"});

  for (XMLElement *row = list->FirstChildElement(); row;
       row = row->NextSiblingElement()) {
    const char *id = row->Attribute("id");

    if (id && !strcmp(id, "id_orbishen_toolbox_link"))
      return {};

    if (id && !strcmp(id, "debug_settings"))
      debug = row;
  }

  XMLElement *link = doc.NewElement("link");

  link->SetAttribute("id", "id_orbishen_toolbox_link");
  link->SetAttribute("title", TOOLBOX_TITLE);
  link->SetAttribute("icon", LOGO_URI);
  link->SetAttribute("file", "orbishen_toolbox.xml");

  if (debug) {
    list->InsertAfterChild(debug, link);
    list->DeleteChild(debug);
  } else {
    list->InsertEndChild(link);
  }

  doc.SetBOM(true);

  XMLPrinter printer;

  doc.Print(&printer);

  return printer.CStr();
}

std::string build_toolbox_xml() {
  XMLDocument doc;
  XMLElement *list =
      begin_settings_doc(doc, "id_orbishen_toolbox", TOOLBOX_TITLE);

  list->SetAttribute("icon", LOGO_URI);
  list->SetAttribute("initial_focus_to", "id_pkg_installer");

  append_page(doc, list, "");

  return print_settings_doc(doc);
}

bool toolbox_page_rows(const std::string &page, std::vector<ToolboxRow> &rows,
                       bool any_page) {
  static constexpr const char *dynamic[] = {
      "id_payload_list", "id_auto_payloads", "id_plugins",
      "id_cheats",       "id_pkg_installer", "id_pkg_queue"};

  const size_t source = strlen(kPackagePagePrefix);
  std::string xml;

  if (!page.compare(0, source, kPackagePagePrefix)) {
    xml = package_source_xml(page.substr(source));
  } else if (!page.compare(0, strlen(kPluginAutoPage), kPluginAutoPage)) {
    xml = plugin_auto_xml(page.substr(strlen(kPluginAutoPage)));
  } else {
    bool known = any_page;

    for (const char *id : dynamic)
      known |= page == id;

    if (known)
      xml = build_toolbox_xml();
  }

  XMLDocument doc;

  if (xml.size() < 3 || doc.Parse(xml.c_str() + 3) != tinyxml2::XML_SUCCESS)
    return false;

  XMLElement *list = nullptr;
  std::vector<XMLElement *> pending{doc.RootElement()};

  while (!pending.empty() && !list) {
    XMLElement *element = pending.back();

    pending.pop_back();

    for (XMLElement *child = element ? element->FirstChildElement() : nullptr;
         child; child = child->NextSiblingElement()) {
      if (strcmp(child->Name(), "setting_list"))
        continue;

      const char *id = child->Attribute("id");

      if (id && page == id) {
        list = child;
        break;
      }

      pending.push_back(child);
    }
  }

  if (!list)
    return false;

  for (XMLElement *child = list->FirstChildElement(); child;
       child = child->NextSiblingElement()) {
    const char *tag = child->Name(), *id = child->Attribute("id");

    if (!id || !strcmp(tag, "footer") || !strcmp(tag, "option") ||
        !strcmp(tag, "navi"))
      continue;

    auto text = [&](const char *name) {
      const char *value = child->Attribute(name);

      return std::string(value ? value : "");
    };

    rows.push_back({tag, id, text("title"), text("second_title"), text("icon"),
                    text("file"), text("confirm")});
  }

  return true;
}

#endif

