/*
 * SPDX-FileCopyrightText: 2026 Khalid Abu Shawarib <kas@gnome.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <glib/gi18n.h>

#include "nautilus-device.h"

void
nautilus_device_add_drive_capabilities (NautilusDeviceCapabilities *caps,
                                        GDrive                     *drive)
{
    caps->can_start |= g_drive_can_start (drive);
    caps->can_start_degraded |= g_drive_can_start_degraded (drive);
    caps->can_stop |= g_drive_can_stop (drive);
    caps->can_poll_for_media |= g_drive_can_poll_for_media (drive);
    caps->is_media_check_automatic |= g_drive_is_media_check_automatic (drive);
    if (caps->start_stop_type == G_DRIVE_START_STOP_TYPE_UNKNOWN)
    {
        caps->start_stop_type = g_drive_get_start_stop_type (drive);
    }
}

/* Note the difference between this function and
 * nautilus_file_get_device_capabilities(): this function additionally checks
 * g_drive_can_eject() and gates polling on removable media for sidebar rows,
 * while nautilus_file_get_device_capabilities() intentionally keeps the files
 * view's older behavior: eject comes from the file's mountable attributes or
 * mount, and polling is not gated on media removability. */
NautilusDeviceCapabilities
nautilus_device_get_capabilities (const NautilusDevice *device)
{
    NautilusDeviceCapabilities caps = { 0 };
    GDrive *drive = device->drive;
    GVolume *volume = device->volume;
    GMount *mount = device->mount;

    if (drive != NULL)
    {
        caps.can_eject = g_drive_can_eject (drive);
        nautilus_device_add_drive_capabilities (&caps, drive);
        caps.can_poll_for_media &= g_drive_is_media_removable (drive);
    }

    if (volume != NULL)
    {
        caps.can_mount = mount == NULL && g_volume_can_mount (volume);
        caps.can_eject |= g_volume_can_eject (volume);
    }

    if (mount != NULL)
    {
        caps.can_eject |= g_mount_can_eject (mount);
        caps.can_unmount = g_mount_can_unmount (mount);
    }

    return caps;
}

NautilusDeviceActions
nautilus_device_get_removal_action (const NautilusDeviceCapabilities *caps)
{
    if (caps->can_eject)
    {
        return NAUTILUS_DEVICE_ACTION_EJECT;
    }

    return caps->can_unmount ? NAUTILUS_DEVICE_ACTION_UNMOUNT : NAUTILUS_DEVICE_ACTION_NONE;
}

NautilusDeviceActions
nautilus_device_get_menu_actions (const NautilusDeviceCapabilities *caps)
{
    NautilusDeviceActions actions = nautilus_device_get_removal_action (caps);

    if (caps->can_mount)
    {
        actions |= NAUTILUS_DEVICE_ACTION_MOUNT;
    }
    if (caps->can_start || caps->can_start_degraded)
    {
        actions |= NAUTILUS_DEVICE_ACTION_START;
    }
    if (caps->can_stop)
    {
        /* Avoid offering both unmount and stop. */
        actions &= ~NAUTILUS_DEVICE_ACTION_UNMOUNT;
        actions |= NAUTILUS_DEVICE_ACTION_STOP;
    }
    if (caps->can_poll_for_media &&
        !caps->is_media_check_automatic)
    {
        actions |= NAUTILUS_DEVICE_ACTION_DETECT_MEDIA;
    }

    return actions;
}

gboolean
nautilus_device_icon_is_network (GIcon *icon)
{
    /* HACK: It would be nice to have a "mountable::remote" attribute or
     * something like that. Until then, rely on icon name to guess. */
    if (G_IS_THEMED_ICON (icon))
    {
        const gchar * const *names = g_themed_icon_get_names (G_THEMED_ICON (icon));

        for (gsize i = 0; names[i] != NULL; i++)
        {
            if (strstr (names[i], "network") ||
                strstr (names[i], "remote"))
            {
                return TRUE;
            }
        }
    }

    return FALSE;
}

gboolean
nautilus_volume_is_network (GVolume *volume)
{
    g_autofree char *id = g_volume_get_identifier (volume, G_VOLUME_IDENTIFIER_KIND_CLASS);

    return g_strcmp0 (id, "network") == 0;
}

gboolean
nautilus_volume_is_external (GVolume *volume)
{
    g_autoptr (GDrive) drive = g_volume_get_drive (volume);
    g_autofree char *id = g_volume_get_identifier (volume, G_VOLUME_IDENTIFIER_KIND_CLASS);

    /* NULL volume identifier only happens on removable devices. */
    return g_volume_can_eject (volume) || id == NULL ||
           (drive != NULL && g_drive_is_removable (drive));
}

NautilusDeviceLabels
nautilus_device_get_labels (GDriveStartStopType type,
                            gboolean            sidebar)
{
    switch (type)
    {
        case G_DRIVE_START_STOP_TYPE_SHUTDOWN:
        {
            return (NautilusDeviceLabels) {
                       sidebar ? _("_Power On") : _("_Start"),
                       _("_Safely Remove Drive")
            };
        }

        case G_DRIVE_START_STOP_TYPE_NETWORK:
        {
            return (NautilusDeviceLabels) {
                       sidebar ? _("_Connect Drive") : _("_Connect"),
                       sidebar ? _("_Disconnect Drive") : _("_Disconnect")
            };
        }

        case G_DRIVE_START_STOP_TYPE_MULTIDISK:
        {
            return (NautilusDeviceLabels) {
                       sidebar ? _("_Start Multi-disk Device") : _("_Start Multi-disk Drive"),
                       sidebar ? _("_Stop Multi-disk Device") : _("_Stop Multi-disk Drive")
            };
        }

        case G_DRIVE_START_STOP_TYPE_PASSWORD:
        {
            return (NautilusDeviceLabels) {
                       sidebar ? _("_Unlock Device") : _("U_nlock Drive"),
                       sidebar ? _("_Lock Device") : _("_Lock Drive")
            };
        }

        default:
        {
            return (NautilusDeviceLabels) {
                       _("_Start"),
                       sidebar ? _("_Stop") : _("Stop Drive")
            };
        }
    }
}
