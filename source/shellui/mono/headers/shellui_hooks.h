/*
Copyright (C) 2025 etaHEN / LightningMods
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

#pragma once
#include "shellui.h"

#ifdef __ORBIS__

extern shellui_context *api;
void notify_line(const char *text);
bool install_mono_hooks();
void shutdown_mono();
uint64_t shellui_options();
bool home_finished();
void queue_setting(uint64_t bit, bool enabled);
unsigned shellui_integer_value(unsigned index);
void queue_integer_setting(unsigned index, unsigned value);
unsigned shellui_number_value(unsigned index);
void queue_number(unsigned index, unsigned value);

class MonoHookScope {
public:
  MonoHookScope() { __atomic_add_fetch(&api->ui_active, 1, __ATOMIC_ACQ_REL); }
  ~MonoHookScope() { __atomic_sub_fetch(&api->ui_active, 1, __ATOMIC_RELEASE); }

  MonoHookScope(const MonoHookScope &) = delete;
  MonoHookScope &operator=(const MonoHookScope &) = delete;
};

#endif

