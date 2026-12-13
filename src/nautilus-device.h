/*
 * SPDX-FileCopyrightText: 2026 Khalid Abu Shawarib <kas@gnome.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

/* The objects represented by a row. Any of them may be absent. */
typedef struct
{
    GDrive *drive;
    GVolume *volume;
    GMount *mount;
} NautilusDevice;

typedef struct
{
    gboolean can_mount;
    gboolean can_unmount;
    gboolean can_eject;
    gboolean can_start;
    gboolean can_start_degraded;
    gboolean can_stop;
    gboolean can_poll_for_media;
    gboolean is_media_check_automatic;
    GDriveStartStopType start_stop_type;
} NautilusDeviceCapabilities;

typedef enum
{
    NAUTILUS_DEVICE_ACTION_NONE = 0,
    NAUTILUS_DEVICE_ACTION_MOUNT = 1 << 0,
    NAUTILUS_DEVICE_ACTION_UNMOUNT = 1 << 1,
    NAUTILUS_DEVICE_ACTION_EJECT = 1 << 2,
    NAUTILUS_DEVICE_ACTION_START = 1 << 3,
    NAUTILUS_DEVICE_ACTION_STOP = 1 << 4,
    NAUTILUS_DEVICE_ACTION_DETECT_MEDIA = 1 << 5,
} NautilusDeviceActions;

void nautilus_device_add_drive_capabilities (NautilusDeviceCapabilities *caps,
                                             GDrive                     *drive);
NautilusDeviceCapabilities nautilus_device_get_capabilities (const NautilusDevice *device);
NautilusDeviceActions nautilus_device_get_menu_actions (const NautilusDeviceCapabilities *caps);
NautilusDeviceActions nautilus_device_get_removal_action (const NautilusDeviceCapabilities *caps);

gboolean nautilus_device_icon_is_network (GIcon *icon);
gboolean nautilus_volume_is_network (GVolume *volume);
gboolean nautilus_volume_is_external (GVolume *volume);

typedef struct
{
    const char *start;
    const char *stop;
} NautilusDeviceLabels;

NautilusDeviceLabels nautilus_device_get_labels (GDriveStartStopType type,
                                                  gboolean            sidebar);

G_END_DECLS
