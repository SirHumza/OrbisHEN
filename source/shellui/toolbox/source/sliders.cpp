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
#include "system_includes.h"

#include "defs.h"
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

constexpr float kSliderX = 0.0f;
constexpr float kSliderY = 26.0f;
constexpr float kSliderWidth = 560.0f;

constexpr float kSliderValueRise = 34.0f;
constexpr float kSliderBoundDrop = 46.0f;
constexpr float kSliderValueHeight = 30.0f;
constexpr float kSliderBoundHeight = 22.0f;
constexpr int kSliderValueSize = 26;
constexpr int kSliderBoundSize = 18;
constexpr int kAlignLeft = 0;
constexpr int kAlignCenter = 1;
constexpr int kAlignRight = 2;

constexpr int kSliderSettleFrames = 20;

static uint32_t slider_elements[SHELLUI_INTEGER_COUNT];
static uint32_t slider_widgets[SHELLUI_INTEGER_COUNT];
static uint32_t slider_values[SHELLUI_INTEGER_COUNT];
static int slider_seen[SHELLUI_INTEGER_COUNT];
static int slider_settle[SHELLUI_INTEGER_COUNT];
static unsigned slider_stored[SHELLUI_INTEGER_COUNT];

void release_slider_row(unsigned index) {
  release_handle(&slider_widgets[index]);
  release_handle(&slider_elements[index]);
  release_handle(&slider_values[index]);
  slider_settle[index] = 0;
}

static MonoObject *slider_label(MonoObject *slider, const char *id,
                                const char *suffix, float y, float height,
                                int size, int alignment, int value) {
  char name[112], text[16];

  snprintf(name, sizeof(name), "%s_%s", id, suffix);
  snprintf(text, sizeof(text), "%d", value);

  MonoRoot label(create_label(name, 0.0f, y, text, create_ui_font(size, 0, 0),
                              alignment, 0, 1.0f, 1.0f, 1.0f, 1.0f));

  if (!label.get())
    return nullptr;

  MonoClass *klass = mono_object_get_class(label.get());

  Set_Property(klass, label.get(), "FitWidthToText", false);
  Set_Property(klass, label.get(), "FitHeightToText", false);
  Set_Property(klass, label.get(), "Width", kSliderWidth);
  Set_Property(klass, label.get(), "Height", height);

  if (!widget_append_child(slider, label.get()))
    return nullptr;

  return label.get();
}

static void set_slider_label(unsigned index, int value) {
  MonoRoot label(handle_target(slider_values[index]));

  if (!label.get())
    return;

  char text[16];

  snprintf(text, sizeof(text), "%d", value);
  set_property_value(label.get(), "Text", mono_string_new(Root_Domain, text));
}

void create_slider_row(MonoObject *element, unsigned index) {
  const auto &setting = shellui_integer_settings[index];
  unsigned current = shellui_integer_value(index);

  if (current < setting.minimum)
    current = setting.minimum;

  if (current > setting.maximum)
    current = setting.maximum;

  auto *field = mono_class_get_field_from_name(mono_object_get_class(element),
                                               "CustomWidget");

  if (!field)
    return;

  MonoRoot slider(create_slider(setting.id, kSliderX, kSliderY, kSliderWidth,
                                (int)setting.minimum, (int)setting.maximum,
                                (int)setting.step, (int)current));

  if (!slider.get()) {
    hen_log(WARN, "[Slider] Control unavailable on this firmware");
    return;
  }

  mono_field_set_value(element, field, slider.get());
  release_slider_row(index);
  slider_widgets[index] = mono_gchandle_new_weakref(slider.get(), 0);
  slider_elements[index] = mono_gchandle_new_weakref(element, 0);
  slider_seen[index] = (int)current;
  slider_stored[index] = shellui_integer_value(index);

  MonoRoot value(slider_label(slider.get(), setting.id, "value",
                              -kSliderValueRise, kSliderValueHeight,
                              kSliderValueSize, kAlignCenter, (int)current));

  if (value.get())
    slider_values[index] = mono_gchandle_new_weakref(value.get(), 0);
  else
    hen_log(WARN, "[Slider] Value label unavailable");

  slider_label(slider.get(), setting.id, "min", kSliderBoundDrop,
               kSliderBoundHeight, kSliderBoundSize, kAlignLeft,
               (int)setting.minimum);
  slider_label(slider.get(), setting.id, "max", kSliderBoundDrop,
               kSliderBoundHeight, kSliderBoundSize, kAlignRight,
               (int)setting.maximum);
}

void sync_slider_rows() {
  for (unsigned i = 0; i < SHELLUI_INTEGER_COUNT; ++i) {
    MonoRoot widget(handle_target(slider_widgets[i]));
    MonoRoot element(handle_target(slider_elements[i]));

    if (!widget.get() || !element.get()) {
      if (slider_widgets[i] || slider_elements[i])
        release_slider_row(i);

      continue;
    }

    const auto &setting = shellui_integer_settings[i];
    float reading = get_slider_value(widget.get());

    if (!std::isfinite(reading) || reading < (float)setting.minimum ||
        reading > (float)setting.maximum)
      continue;

    int value = (int)reading;

    if (value != slider_seen[i]) {
      slider_seen[i] = value;
      slider_settle[i] = kSliderSettleFrames;
      set_slider_label(i, value);
      continue;
    }

    unsigned stored = shellui_integer_value(i);

    if (slider_settle[i] > 0) {
      if (--slider_settle[i] == 0 && (unsigned)value != stored)
        queue_integer_setting(i, (unsigned)value);

      continue;
    }

    if (stored == slider_stored[i])
      continue;

    slider_stored[i] = stored;

    unsigned shown = stored < setting.minimum   ? setting.minimum
                     : stored > setting.maximum ? setting.maximum
                                                : stored;

    if ((int)shown != value) {
      MonoClass *klass = mono_object_get_class(widget.get());

      Set_Property(klass, widget.get(), "Value", (float)shown);
      Set_Property(klass, widget.get(), "CurrentValue", (float)shown);
      slider_seen[i] = (int)shown;
      set_slider_label(i, (int)shown);
    }

    std::string text;

    if (!toolbox_slider_text(setting.id, text) ||
        get_property_value(element.get(), "SecondTitle") == text)
      continue;

    if (!set_property_value(element.get(), "SecondTitle",
                            mono_string_new(Root_Domain, text.c_str())))
      continue;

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

