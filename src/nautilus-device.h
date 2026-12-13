/*
 * SPDX-FileCopyrightText: 2026 Khalid Abu Shawarib <kas@gnome.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

gboolean nautilus_device_icon_is_network (GIcon *icon);
gboolean nautilus_volume_is_network (GVolume *volume);
gboolean nautilus_volume_is_external (GVolume *volume);

G_END_DECLS
