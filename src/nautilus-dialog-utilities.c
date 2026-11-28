/*
 * SPDX-FileCopyrightText: 2023 The GNOME project contributors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Original Author: Peter Eisenmann <p3732@getgoogleoff.me>
 */

#include "nautilus-dialog-utilities.h"

#include "nautilus-operations-ui-manager.h"

#include <adwaita.h>
#include <glib/gi18n.h>
#include <gtk/gtk.h>


static const char *CANCEL = "cancel";
static const char *COPY_FORCE = "copy_force";
static const char *DELETE = "delete";
static const char *DELETE_ALL = "delete_all";
static const char *EMPTY_TRASH = "empty_trash";
static const char *MERGE = "merge";
static const char *OK = "ok";
static const char *PROCEED = "proceed";
static const char *REPLACE = "replace";
static const char *RETRY = "retry";
static const char *SKIP = "skip";
static const char *SKIP_ALL = "skip_all";
static const char *SKIP_FILES = "skip_files";


NautilusDialogResponse
nautilus_dialog_response_from_string (const char *response)
{
    if (g_str_equal (response, CANCEL))
    {
        return RESPONSE_CANCEL;
    }
    else if (g_str_equal (response, COPY_FORCE))
    {
        return RESPONSE_COPY_FORCE;
    }
    else if (g_str_equal (response, DELETE))
    {
        return RESPONSE_DELETE;
    }
    else if (g_str_equal (response, DELETE_ALL))
    {
        return RESPONSE_DELETE_ALL;
    }
    else if (g_str_equal (response, EMPTY_TRASH))
    {
        return RESPONSE_EMPTY_TRASH;
    }
    else if (g_str_equal (response, MERGE))
    {
        return RESPONSE_MERGE;
    }
    else if (g_str_equal (response, OK))
    {
        return RESPONSE_OK;
    }
    else if (g_str_equal (response, PROCEED))
    {
        return RESPONSE_PROCEED;
    }
    else if (g_str_equal (response, REPLACE))
    {
        return RESPONSE_REPLACE;
    }
    else if (g_str_equal (response, RETRY))
    {
        return RESPONSE_RETRY;
    }
    else if (g_str_equal (response, SKIP))
    {
        return RESPONSE_SKIP;
    }
    else if (g_str_equal (response, SKIP_ALL))
    {
        return RESPONSE_SKIP_ALL;
    }
    else if (g_str_equal (response, SKIP_FILES))
    {
        return RESPONSE_SKIP_FILES;
    }
    else
    {
        /* Treat unknown responses as cancel */
        return RESPONSE_CANCEL;
    }
}

static void
add_dialog_responses (AdwAlertDialog         *dialog,
                      NautilusDialogResponse  response)
{
    if (response & RESPONSE_OK)
    {
        /* Informational dialogs only have an OK response */
        g_warn_if_fail (response == RESPONSE_OK);
        adw_alert_dialog_add_response (dialog, OK, _("_OK"));
        adw_alert_dialog_set_default_response (dialog, OK);
        adw_alert_dialog_set_close_response (dialog, OK);
        return;
    }

    /* Cancel response is always available and the default response */
    adw_alert_dialog_add_response (dialog, CANCEL, _("_Cancel"));
    adw_alert_dialog_set_default_response (dialog, CANCEL);
    adw_alert_dialog_set_close_response (dialog, CANCEL);

    /* The order here affects the order the dialog shows the responses. */
    if (response & RESPONSE_COPY_FORCE)
    {
        adw_alert_dialog_add_response (dialog, COPY_FORCE, _("Copy _Anyway"));
    }
    if (response & RESPONSE_PROCEED)
    {
        adw_alert_dialog_add_response (dialog, PROCEED, _("Proceed _Anyway"));
    }
    if (response & RESPONSE_EMPTY_TRASH)
    {
        adw_alert_dialog_add_response (dialog, EMPTY_TRASH, _("Empty _Trash"));
        adw_alert_dialog_set_response_appearance (dialog, EMPTY_TRASH, ADW_RESPONSE_DESTRUCTIVE);
        adw_alert_dialog_set_default_response (dialog, EMPTY_TRASH);
    }
    if (response & RESPONSE_MERGE)
    {
        adw_alert_dialog_add_response (dialog, MERGE, _("_Merge"));
    }
    if (response & RESPONSE_REPLACE)
    {
        adw_alert_dialog_add_response (dialog, REPLACE, _("_Replace"));
    }
    if (response & RESPONSE_SKIP_ALL)
    {
        adw_alert_dialog_add_response (dialog, SKIP_ALL, _("S_kip All"));
        adw_alert_dialog_set_default_response (dialog, SKIP_ALL);
    }
    if (response & RESPONSE_SKIP)
    {
        adw_alert_dialog_add_response (dialog, SKIP, _("_Skip"));
        adw_alert_dialog_set_default_response (dialog, SKIP);
    }
    if (response & RESPONSE_SKIP_FILES)
    {
        adw_alert_dialog_add_response (dialog, SKIP_FILES, _("_Skip Files"));
        adw_alert_dialog_set_default_response (dialog, SKIP_FILES);
    }
    if (response & RESPONSE_DELETE_ALL)
    {
        adw_alert_dialog_add_response (dialog, DELETE_ALL, _("Delete _All"));
        adw_alert_dialog_set_response_appearance (dialog, DELETE_ALL, ADW_RESPONSE_DESTRUCTIVE);
    }
    if (response & RESPONSE_DELETE || response & RESPONSE_TRASHLESS_DELETE)
    {
        adw_alert_dialog_add_response (dialog, DELETE, _("_Delete"));
        adw_alert_dialog_set_response_appearance (dialog, DELETE, ADW_RESPONSE_DESTRUCTIVE);

        if (response & RESPONSE_DELETE)
        {
            adw_alert_dialog_set_default_response (dialog, DELETE);
        }
    }
    if (response & RESPONSE_RETRY)
    {
        adw_alert_dialog_add_response (dialog, RETRY, _("_Retry"));
        adw_alert_dialog_set_default_response (dialog, RETRY);
    }
}

static void
remove_timeout_on_weak_notify (gpointer  data,
                               GObject  *ex_object)
{
    g_source_remove (GPOINTER_TO_UINT (data));
}

static void
enable_interactivity (gpointer widget)
{
    gtk_widget_set_sensitive (GTK_WIDGET (widget), TRUE);
}

AdwAlertDialog *
nautilus_dialog_with_responses (const char             *heading,
                                const char             *body,
                                const char             *details,
                                gboolean                delay_interactivity,
                                NautilusDialogResponse  responses)
{
    AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (heading, body));

    if (delay_interactivity)
    {
        guint timeout_id;

        gtk_widget_set_sensitive (GTK_WIDGET (dialog), FALSE);
        timeout_id = g_timeout_add_seconds_once (BUTTON_ACTIVATION_DELAY_IN_SECONDS,
                                                 enable_interactivity,
                                                 dialog);
        g_object_weak_ref (G_OBJECT (dialog), remove_timeout_on_weak_notify,
                           GUINT_TO_POINTER (timeout_id));
    }

    if (details)
    {
        GtkLabel *label = GTK_LABEL (gtk_label_new (details));
        gtk_label_set_wrap (label, TRUE);
        gtk_label_set_selectable (label, TRUE);
        gtk_label_set_xalign (label, 0);
        gtk_widget_set_can_focus (GTK_WIDGET (label), FALSE);

        adw_alert_dialog_set_extra_child (dialog, GTK_WIDGET (label));
    }

    add_dialog_responses (dialog, responses);

    return dialog;
}
