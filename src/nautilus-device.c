/*
 * SPDX-FileCopyrightText: 2026 Khalid Abu Shawarib <kas@gnome.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "nautilus-device.h"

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
