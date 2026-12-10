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

#pragma once

#ifdef __ORBIS__

inline shellui_feature *features() {
  return (shellui_feature *)((char *)api + SHELLUI_FEATURE_OFFSET);
}

template <typename T> inline T original(unsigned index) {
  return reinterpret_cast<T>(features()[index].code.hook.trampoline);
}

inline bool stopping() {
  return __atomic_load_n(&api->ui_stop, __ATOMIC_ACQUIRE) != 0;
}

bool add_feature(MonoImage *image, const char *space, const char *klass,
                 const char *method, int argc, void *callback,
                 unsigned *index = nullptr);
extern bool (*boot_and_add)(MonoString *, void *, void *);
void set_overlay_list_value(MonoObject *element, const char *id);
void set_setting_element_value(MonoObject *element, uint64_t bit);
extern uint32_t overlay_list_elements[OVERLAY_DROPDOWN_COUNT];
extern uint32_t package_elements[67];
extern uint32_t payload_elements[640];
extern uint32_t setting_elements[SHELLUI_SETTING_COUNT];
extern bool setting_fresh[SHELLUI_SETTING_COUNT];

const char *toolbox_page(const std::string &section);
void queue_quick_menu_hooks();
void refresh_quick_menu(bool remove = false);
void update_quick_menu();

void create_slider_row(MonoObject *element, unsigned index);
void release_slider_row(unsigned index);
void sync_slider_rows();

void handle_pad_buttons();
void refresh_soon();
void sync_debug_row();
void sync_footer_hints();
void sync_setting_elements();

#endif


bool is_qr_row(const std::string &id);
bool create_qr_row(MonoObject *owner, const std::string &id);
void sync_qr_page(MonoObject *scene, const std::string &page);
