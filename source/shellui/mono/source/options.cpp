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

unsigned option_quit_hook, option_build_hook, option_add_hook;
static MonoObject *option_cheats_owner;
void (*option_add)(MonoObject *, MonoString *, uint64_t, uint64_t, MonoString *,
                   MonoString *);

static bool game_title(const std::string &id) {
  static constexpr const char *games[] = {"CUSA", "SCES", "SCUS", "SLES",
                                          "SLPM", "SLPS", "SLUS"};

  for (const char *prefix : games)
    if (id.compare(0, 4, prefix) == 0)
      return true;

  return false;
}

static void add_cheats_option(MonoObject *factory, MonoString *title) {
  MonoRoot label(
      (MonoObject *)mono_string_new(Root_Domain, "★ " NAME_SYM " Cheats"));
  MonoRoot uri((MonoObject *)mono_string_new(
      Root_Domain, "pssettings:play?mode=settings&function=orbishen_toolbox&"
                   "section=cheats"));

  if (!label.get() || !uri.get())
    return;

  option_add(factory, (MonoString *)label.get(), 0, 0, title,
             (MonoString *)uri.get());
  option_cheats_owner = factory;
}

static void add_delete_update_option(MonoObject *factory, MonoString *title,
                                     const std::string &id) {
  if (id.size() != 9)
    return;

  for (char c : id)
    if (!isalnum((unsigned char)c))
      return;

  MonoRoot label((MonoObject *)mono_string_new(Root_Domain, "★ Delete Update"));
  MonoRoot uri((MonoObject *)mono_string_new(
      Root_Domain, ("appinst:pat-uninstall?titleid=" + id).c_str()));

  if (!label.get() || !uri.get())
    return;

  option_add(factory, (MonoString *)label.get(), 0, 0, title,
             (MonoString *)uri.get());
}

uint64_t option_quit_detour(MonoObject *factory, MonoString *title) {
  MonoHookScope active;

  if (!stopping() && factory && title && option_add &&
      factory != option_cheats_owner && game_title(Mono_to_String(title)))
    add_cheats_option(factory, title);

  return original<uint64_t (*)(MonoObject *, MonoString *)>(option_quit_hook)(
      factory, title);
}

uint64_t option_build_detour(MonoObject *factory) {
  MonoHookScope active;
  const bool ours =
      !stopping() && factory && option_add && factory != option_cheats_owner;
  const std::string id =
      ours ? get_property_value(factory, "TitleId") : std::string();
  MonoRoot title(game_title(id)
                     ? (MonoObject *)mono_string_new(Root_Domain, id.c_str())
                     : nullptr);

  if (title.get())
    add_cheats_option(factory, (MonoString *)title.get());

  uint64_t result =
      original<uint64_t (*)(MonoObject *)>(option_build_hook)(factory);

  if (title.get() && !stopping())
    add_delete_update_option(factory, (MonoString *)title.get(), id);

  option_cheats_owner = nullptr;

  return result;
}

static bool foreign_option_label(const std::string &label) {
  std::string lower = label;

  for (char &c : lower)
    c = (char)tolower((unsigned char)c);

  return lower.find("goldhen") != std::string::npos;
}

void option_add_detour(MonoObject *factory, MonoString *label, uint64_t first,
                       uint64_t second, MonoString *title, MonoString *uri) {
  MonoHookScope active;

  const std::string text = label ? Mono_to_String(label) : std::string();
  const bool foreign = !stopping() && foreign_option_label(text);

  if (foreign)
    return;

  original<void (*)(MonoObject *, MonoString *, uint64_t, uint64_t,
                    MonoString *, MonoString *)>(option_add_hook)(
      factory, label, first, second, title, uri);
}
