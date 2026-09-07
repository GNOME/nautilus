
/*
 * SPDX-FileCopyrightText: 2004 Novell, Inc.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Authors: Dave Camp <dave@ximian.com>
 */

#pragma once

#include "nautilus-types.h"

#include <adwaita.h>
#include <gtk/gtk.h>

#define NAUTILUS_TYPE_VIEW_CONFIGURE_DIALOG nautilus_view_configure_dialog_get_type()

G_DECLARE_FINAL_TYPE (NautilusViewConfigureDialog, nautilus_view_configure_dialog, NAUTILUS, VIEW_CONFIGURE_DIALOG, AdwDialog);

typedef void (*ViewConfigChangedCallback) (const GStrv  *values,
                                           NautilusFile *file,
                                           gpointer      user_data);

AdwDialog *
nautilus_view_configure_dialog_new (NautilusFile *file,
                                    guint         view_id);
