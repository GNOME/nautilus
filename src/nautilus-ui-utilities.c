/*
 * SPDX-FileCopyrightText: 2000 Eazel, Inc.
 * SPDX-FileCopyrightText: 2004 Red Hat, Inc.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Authors: Darin Adler <darin@eazel.com>
 *          Alexander Larsson <alexl@redhat.com>
 */

#include "nautilus-ui-utilities.h"
#include "nautilus-application.h"

#include <gio/gio.h>
#include <gtk/gtk.h>
#include <string.h>
#include <glib/gi18n.h>


char *
nautilus_capitalize_str (const char *string)
{
    char *capitalized = NULL;

    if (string == NULL)
    {
        return NULL;
    }

    if (g_utf8_validate (string, -1, NULL))
    {
        g_autofree gunichar *ucs4 = NULL;
        ucs4 = g_utf8_to_ucs4 (string, -1, NULL, NULL, NULL);
        if (ucs4 != NULL)
        {
            ucs4[0] = g_unichar_toupper (ucs4[0]);
            capitalized = g_ucs4_to_utf8 (ucs4, -1, NULL, NULL, NULL);
        }
    }

    if (capitalized == NULL)
    {
        return g_strdup (string);
    }

    return capitalized;
}

/**
 * nautilus_gmenu_set_from_model:
 * @target_menu: the #GMenu to be filled
 * @source_model: (nullable): a #GMenuModel to copy items from
 *
 * This will replace the content of @target_menu with a copy of all items from
 * @source_model.
 *
 * If the @source_model is empty (i.e., its item count is 0), or if it is %NULL,
 * then the @target_menu is left empty.
 */
void
nautilus_gmenu_set_from_model (GMenu      *target_menu,
                               GMenuModel *source_model)
{
    g_return_if_fail (G_IS_MENU (target_menu));
    g_return_if_fail (source_model == NULL || G_IS_MENU_MODEL (source_model));

    /* First, empty the menu... */
    g_menu_remove_all (target_menu);

    /* ...then, repopulate it (maybe). */
    if (source_model != NULL)
    {
        gint n_items;

        n_items = g_menu_model_get_n_items (source_model);
        for (gint i = 0; i < n_items; i++)
        {
            g_autoptr (GMenuItem) item = NULL;
            item = g_menu_item_new_from_model (source_model, i);
            g_menu_append_item (target_menu, item);
        }
    }
}

/**
 * nautilus_g_menu_model_find_by_string:
 * @model: the #GMenuModel with items to search
 * @attribute: the menu item attribute to compare with
 * @string: the string to match the value of @attribute
 *
 * This will search for an item in the model which has got the @attribute and
 * whose value is equal to @string.
 *
 * It is assumed that @attribute has the a GVariant format string "s".
 *
 * Returns: The index of the first match in the model, or -1 if no item matches.
 */
static gint
nautilus_g_menu_model_find_by_string (GMenuModel  *model,
                                      const gchar *attribute,
                                      const gchar *string)
{
    gint item_index = -1;
    gint n_items;

    n_items = g_menu_model_get_n_items (model);
    for (gint i = 0; i < n_items; i++)
    {
        g_autofree gchar *value = NULL;
        if (g_menu_model_get_item_attribute (model, i, attribute, "s", &value) &&
            g_strcmp0 (value, string) == 0)
        {
            item_index = i;
            break;
        }
    }
    return item_index;
}

typedef struct
{
    NautilusMode mode;
    const char *name;
} ModeAndName;

static ModeAndName mode_map[] =
{
    { NAUTILUS_MODE_BROWSE, "browse" },
    { NAUTILUS_MODE_OPEN_FILE, "open-file" },
    { NAUTILUS_MODE_OPEN_FILES, "open-files" },
    { NAUTILUS_MODE_OPEN_FOLDER, "open-folder" },
    { NAUTILUS_MODE_OPEN_FOLDERS, "open-folders" },
    { NAUTILUS_MODE_SAVE_FILE, "save-file" },
    { NAUTILUS_MODE_SAVE_FILES, "save-files" },
    { 0, NULL }
};

static const char *
get_name_for_mode (NautilusMode mode)
{
    for (guint i = 0; mode_map[i].name != NULL; i++)
    {
        if (mode_map[i].mode == mode)
        {
            return mode_map[i].name;
        }
    }

    g_return_val_if_reached (NULL);
}

static void
filter_menu_model (GMenuModel *model,
                   const char *filter_key,
                   const char *filter_value)
{
    for (gint i = g_menu_model_get_n_items (model) - 1; i >= 0; i--)
    {
        g_autoptr (GMenuModel) section = NULL;
        g_autofree char *value = NULL;

        if (g_menu_model_get_item_attribute (model, i, filter_key, "s", &value))
        {
            g_auto (GStrv) tokens = g_strsplit (value, ",", 0);

            if (!g_strv_contains ((const gchar * const *) tokens, filter_value))
            {
                g_menu_remove (G_MENU (model), i);
                continue;
            }
        }

        section = g_menu_model_get_item_link (model, i, G_MENU_LINK_SECTION);

        if (section != NULL)
        {
            filter_menu_model (section, filter_key, filter_value);
        }
    }
}

void
nautilus_g_menu_model_set_for_mode (GMenuModel   *model,
                                    NautilusMode  mode)
{
    const char *mode_name = get_name_for_mode (mode);
    filter_menu_model (model, "show-in-mode", mode_name);
}

void
nautilus_g_menu_model_set_for_view (GMenuModel *model,
                                    const char *view_name)
{
    filter_menu_model (model, "show-in-view", view_name);
}

/**
 * nautilus_g_menu_replace_string_in_item:
 * @model: the #GMenuModel whic contains the item
 * @item_name: the menu item whose attribute to change
 * @attribute: the menu item attribute to change
 * @string: the string to change the value of @attribute to
 *
 * This will replace the item at @position with a new item which is identical
 * except that it has @attribute set to @string.
 *
 * This is useful e.g. when want to change the menu model of a #GtkPopover and
 * you have a pointer to its menu model but not to the popover itself, so you
 * can't just set a new model. With this method, the GtkPopover is notified of
 * changes in its model and updates its contents accordingly.
 *
 * It is assumed that @attribute has the a GVariant format string "s".
 */
void
nautilus_menu_item_change_attribute (GMenuModel  *menu_model,
                                     const gchar *item_name,
                                     const gchar *attribute,
                                     const gchar *string)
{
    int i = nautilus_g_menu_model_find_by_string (menu_model, "nautilus-menu-item", item_name);

    g_return_if_fail (i > -1 && i < g_menu_model_get_n_items (menu_model));

    g_autofree gchar *old_string = NULL;

    if (g_menu_model_get_item_attribute (menu_model, i, attribute, "s", &old_string) &&
        g_strcmp0 (old_string, string) == 0)
    {
        /* Value is already set */
        return;
    }

    g_autoptr (GMenuItem) item = g_menu_item_new_from_model (menu_model, i);
    g_return_if_fail (item != NULL);

    if (string != NULL)
    {
        g_menu_item_set_attribute (item, attribute, "s", string);
    }
    else
    {
        g_menu_item_set_attribute (item, attribute, NULL);
    }

    g_menu_remove (G_MENU (menu_model), i);
    g_menu_insert_item (G_MENU (menu_model), i, item);
}

static GdkTexture *filmholes_left = NULL;

static gboolean
ensure_filmholes (void)
{
    if (filmholes_left == NULL)
    {
        filmholes_left = gdk_texture_new_from_resource ("/org/gnome/nautilus/image/filmholes.png");
    }

    return filmholes_left != NULL;
}

void
nautilus_ui_frame_video (GtkSnapshot *snapshot,
                         gdouble      width,
                         gdouble      height)
{
    int holes_width, holes_height;
    graphene_matrix_t matrix = { 0 };

    if (!ensure_filmholes ())
    {
        return;
    }

    holes_width = gdk_texture_get_width (filmholes_left);
    holes_height = gdk_texture_get_height (filmholes_left);

    /* Left */
    gtk_snapshot_push_repeat (snapshot,
                              &GRAPHENE_RECT_INIT (0, 0, holes_width, height),
                              NULL);
    gtk_snapshot_append_texture (snapshot,
                                 filmholes_left,
                                 &GRAPHENE_RECT_INIT (0, 0, holes_width, holes_height));
    gtk_snapshot_pop (snapshot);

    /* Right */
    gtk_snapshot_push_repeat (snapshot,
                              &GRAPHENE_RECT_INIT (width - holes_width, 0, holes_width, height),
                              NULL);
    graphene_matrix_init_identity (&matrix);
    graphene_matrix_rotate_y (&matrix, 180.0);
    gtk_snapshot_transform_matrix (snapshot, &matrix);
    gtk_snapshot_append_texture (snapshot,
                                 filmholes_left,
                                 &GRAPHENE_RECT_INIT (-width, 0, holes_width, holes_height));
    graphene_matrix_inverse (&matrix, &matrix);
    gtk_snapshot_transform_matrix (snapshot, &matrix);
    gtk_snapshot_pop (snapshot);
}

gboolean
nautilus_date_time_is_between_dates (GDateTime *date,
                                     GDateTime *initial_date,
                                     GDateTime *end_date)
{
    gboolean in_between;

    /* Silently ignore errors */
    if (date == NULL || g_date_time_to_unix (date) == 0)
    {
        return FALSE;
    }

    /* For the end date, we want to make end_date inclusive,
     * for that the difference between the start of the day and the in_between
     * has to be more than -1 day
     */
    in_between = g_date_time_difference (date, initial_date) > 0 &&
                 g_date_time_difference (end_date, date) / G_TIME_SPAN_DAY > -1;

    return in_between;
}

static void
show_ok_dialog_idle (gpointer user_data)
{
    AdwDialog *dialog = user_data;
    GtkWidget *parent = g_object_get_data (G_OBJECT (dialog), "parent-widget");

    if (gtk_widget_get_mapped (parent))
    {
        adw_dialog_present (dialog, parent);
    }
}

void
nautilus_show_ok_dialog (const char *heading,
                         const char *body,
                         GtkWidget  *parent)
{
    AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (heading, body));

    adw_alert_dialog_add_response (dialog, "ok", _("_OK"));
    adw_alert_dialog_set_default_response (dialog, "ok");

    if (parent == NULL)
    {
        GtkApplication *app = GTK_APPLICATION (g_application_get_default ());

        parent = GTK_WIDGET (gtk_application_get_active_window (app));
    }

    if (g_main_context_is_owner (g_main_context_default ()))
    {
        adw_dialog_present (ADW_DIALOG (dialog), parent);
    }
    else
    {
        g_object_set_data_full (G_OBJECT (dialog), "parent-widget", parent, g_object_unref);

        g_idle_add_once (show_ok_dialog_idle, dialog);
    }
}

#define TIMED_WAIT_STANDARD_DURATION 2000
#define TIMED_WAIT_MIN_TIME_UP 3000

#define TIMED_WAIT_MINIMUM_DIALOG_WIDTH 300

#define RESPONSE_DETAILS 1000

typedef struct
{
    TimedWaitCancelCallback cancel_callback;
    gpointer callback_data;

    /* Parameters for creation of the window. */
    char *wait_message;
    GtkWindow *parent_window;

    /* Timer to determine when we need to create the window. */
    guint timeout_handler_id;

    /* Window, once it's created. */
    AdwAlertDialog *dialog;

    /* system time (microseconds) when dialog was created */
    gint64 dialog_creation_time;
} TimedWait;

static GHashTable *timed_wait_hash_table;

static void timed_wait_dialog_destroy_callback (AdwAlertDialog *object,
                                                gpointer        callback_data);

static guint
timed_wait_hash (gconstpointer value)
{
    const TimedWait *wait = value;

    return GPOINTER_TO_UINT (wait->cancel_callback)
           ^ GPOINTER_TO_UINT (wait->callback_data);
}

static gboolean
timed_wait_hash_equal (gconstpointer value1,
                       gconstpointer value2)
{
    const TimedWait *wait1 = value1, *wait2 = value2;

    return wait1->cancel_callback == wait2->cancel_callback
           && wait1->callback_data == wait2->callback_data;
}

static void
timed_wait_delayed_close_destroy_dialog_callback (AdwAlertDialog *object,
                                                  gpointer        callback_data)
{
    g_source_remove (GPOINTER_TO_UINT (callback_data));
}

static void
timed_wait_delayed_close_timeout_callback (gpointer callback_data)
{
    guint handler_id;

    handler_id = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (callback_data),
                                                      "stock-dialogs/delayed_close_handler_timeout_id"));

    g_signal_handlers_disconnect_by_func (G_OBJECT (callback_data),
                                          G_CALLBACK (timed_wait_delayed_close_destroy_dialog_callback),
                                          GUINT_TO_POINTER (handler_id));

    adw_dialog_close (ADW_DIALOG (callback_data));
}

static void
timed_wait_free (TimedWait *wait)
{
    guint delayed_close_handler_id;
    guint64 time_up;

    g_assert (g_hash_table_lookup (timed_wait_hash_table, wait) != NULL);

    g_hash_table_remove (timed_wait_hash_table, wait);

    g_free (wait->wait_message);
    if (wait->parent_window != NULL)
    {
        g_object_unref (wait->parent_window);
    }
    if (wait->timeout_handler_id != 0)
    {
        g_source_remove (wait->timeout_handler_id);
    }
    if (wait->dialog != NULL)
    {
        /* Make sure to detach from the "destroy" signal, or we'll
         * double-free.
         */
        g_signal_handlers_disconnect_by_func (G_OBJECT (wait->dialog),
                                              G_CALLBACK (timed_wait_dialog_destroy_callback),
                                              wait);

        /* compute time up in milliseconds */
        time_up = (g_get_monotonic_time () - wait->dialog_creation_time) / 1000;

        if (time_up < TIMED_WAIT_MIN_TIME_UP)
        {
            delayed_close_handler_id =
                g_timeout_add_once (TIMED_WAIT_MIN_TIME_UP - time_up,
                                    timed_wait_delayed_close_timeout_callback,
                                    wait->dialog);
            g_object_set_data (G_OBJECT (wait->dialog),
                               "stock-dialogs/delayed_close_handler_timeout_id",
                               GUINT_TO_POINTER (delayed_close_handler_id));
            g_signal_connect (wait->dialog, "destroy",
                              G_CALLBACK (timed_wait_delayed_close_destroy_dialog_callback),
                              GUINT_TO_POINTER (delayed_close_handler_id));
        }
        else
        {
            adw_dialog_close (ADW_DIALOG (wait->dialog));
        }
    }

    /* And the wait object itself. */
    g_free (wait);
}

static void
timed_wait_dialog_destroy_callback (AdwAlertDialog *object,
                                    gpointer        callback_data)
{
    TimedWait *wait = callback_data;

    g_assert (object == wait->dialog);

    wait->dialog = NULL;

    /* When there's no cancel_callback, the originator will/must call
     * nautilus_ui_timed_wait_stop which will call timed_wait_free.
     */

    if (wait->cancel_callback != NULL)
    {
        (*wait->cancel_callback)(wait->callback_data);
        timed_wait_free (wait);
    }
}

static void
timed_wait_callback (gpointer callback_data)
{
    TimedWait *wait = callback_data;
    AdwAlertDialog *dialog;

    /* Put up the timed wait window. */
    dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (wait->wait_message,
                                                     _("You can stop this operation by clicking cancel.")));

    adw_alert_dialog_add_response (dialog, "cancel", _("_Cancel"));
    adw_alert_dialog_set_default_response (dialog, "cancel");

    wait->dialog_creation_time = g_get_monotonic_time ();
    adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (wait->parent_window));

    /* FIXME bugzilla.eazel.com 2441:
     * Could parent here, but it's complicated because we
     * don't want this window to go away just because the parent
     * would go away first.
     */

    /* Make the dialog cancel the timed wait when it goes away.
     * Connect to "destroy" instead of "response" since we want
     * to be called no matter how the dialog goes away.
     */
    g_signal_connect (dialog, "destroy",
                      G_CALLBACK (timed_wait_dialog_destroy_callback),
                      wait);

    wait->timeout_handler_id = 0;
    wait->dialog = dialog;
}

void
nautilus_ui_timed_wait_start_full (int                      duration,
                                   TimedWaitCancelCallback  cancel_callback,
                                   gpointer                 callback_data,
                                   const char              *wait_message,
                                   GtkWindow               *parent_window)
{
    g_return_if_fail (cancel_callback != NULL);
    g_return_if_fail (callback_data != NULL);
    g_return_if_fail (wait_message != NULL);
    g_return_if_fail (parent_window == NULL || GTK_IS_WINDOW (parent_window));

    /* Create the timed wait record. */
    TimedWait *wait = g_new0 (TimedWait, 1);
    wait->wait_message = g_strdup (wait_message);
    wait->cancel_callback = cancel_callback;
    wait->callback_data = callback_data;
    wait->parent_window = parent_window;

    if (parent_window != NULL)
    {
        g_object_ref (parent_window);
    }

    /* Start the timer. */
    wait->timeout_handler_id = g_timeout_add_once (duration, timed_wait_callback, wait);

    /* Put in the hash table so we can find it later. */
    if (timed_wait_hash_table == NULL)
    {
        timed_wait_hash_table = g_hash_table_new (timed_wait_hash, timed_wait_hash_equal);
    }
    g_assert (g_hash_table_lookup (timed_wait_hash_table, wait) == NULL);
    g_hash_table_insert (timed_wait_hash_table, wait, wait);
    g_assert (g_hash_table_lookup (timed_wait_hash_table, wait) == wait);
}

void
nautilus_ui_timed_wait_start (TimedWaitCancelCallback  cancel_callback,
                              gpointer                 callback_data,
                              const char              *wait_message,
                              GtkWindow               *parent_window)
{
    nautilus_ui_timed_wait_start_full (TIMED_WAIT_STANDARD_DURATION,
                                       cancel_callback, callback_data,
                                       wait_message, parent_window);
}

void
nautilus_ui_timed_wait_stop (TimedWaitCancelCallback cancel_callback,
                             gpointer                callback_data)
{
    TimedWait key;
    TimedWait *wait;

    g_return_if_fail (callback_data != NULL);

    if (timed_wait_hash_table == NULL)
    {
        return;
    }

    key.cancel_callback = cancel_callback;
    key.callback_data = callback_data;
    wait = g_hash_table_lookup (timed_wait_hash_table, &key);

    if (wait == NULL)
    {
        return;
    }

    timed_wait_free (wait);
}

#define UNMOUNT_NOTIFICATION_TIMEOUT 30

static void
withdraw_notification_cb (gpointer user_data)
{
    g_autofree gchar *notification_id = user_data;
    NautilusApplication *application = nautilus_application_get_default ();

    nautilus_application_withdraw_notification (application, notification_id);
}

static void
notify_unmount_done (GMountOperation *op,
                     const gchar     *message,
                     gpointer         user_data)
{
    NautilusApplication *application;
    gchar *notification_id;

    application = nautilus_application_get_default ();
    notification_id = g_strdup_printf ("nautilus-mount-operation-%p", op);
    nautilus_application_withdraw_notification (application, notification_id);

    if (message != NULL)
    {
        GNotification *unplug;
        GIcon *icon;
        gchar **strings;

        strings = g_strsplit (message, "\n", 0);
        icon = g_mount_get_symbolic_icon (G_MOUNT (user_data));
        unplug = g_notification_new (strings[0]);
        g_notification_set_body (unplug, strings[1]);
        g_notification_set_icon (unplug, icon);
        g_notification_set_category (unplug, XDG_NOTIFICATION_CATEGORY_DEVICE_REMOVED);

        nautilus_application_send_notification (application, notification_id, unplug);

        g_timeout_add_seconds_once (UNMOUNT_NOTIFICATION_TIMEOUT,
                                    withdraw_notification_cb,
                                    g_strdup (notification_id));

        g_object_unref (unplug);
        g_object_unref (icon);
        g_strfreev (strings);
    }

    g_free (notification_id);
}

static void
notify_unmount_show (GMountOperation *op,
                     const gchar     *message,
                     gpointer         user_data)
{
    NautilusApplication *application;
    GNotification *unmount;
    gchar *notification_id;
    GIcon *icon;
    gchar **strings;

    application = nautilus_application_get_default ();
    strings = g_strsplit (message, "\n", 0);
    icon = g_mount_get_icon (G_MOUNT (user_data));

    unmount = g_notification_new (strings[0]);
    g_notification_set_body (unmount, strings[1]);
    g_notification_set_icon (unmount, icon);
    g_notification_set_category (unmount, XDG_NOTIFICATION_CATEGORY_DEVICE);
    g_notification_set_priority (unmount, G_NOTIFICATION_PRIORITY_URGENT);

    notification_id = g_strdup_printf ("nautilus-mount-operation-%p", op);
    nautilus_application_send_notification (application, notification_id, unmount);
    g_object_unref (unmount);
    g_object_unref (icon);
    g_strfreev (strings);
    g_free (notification_id);
}

void
show_unmount_progress_cb (GMountOperation *op,
                          const gchar     *message,
                          gint64           time_left,
                          gint64           bytes_left,
                          gpointer         user_data)
{
    if (bytes_left == 0)
    {
        notify_unmount_done (op, message, user_data);
    }
    else
    {
        notify_unmount_show (op, message, user_data);
    }
}

void
show_unmount_progress_aborted_cb (GMountOperation *op,
                                  gpointer         user_data)
{
    notify_unmount_done (op, NULL, user_data);
}

static float
get_dash_width (guint size)
{
    switch (size)
    {
        case NAUTILUS_LIST_ICON_SIZE_SMALL:
        {
            /* We don't want to draw borders for the smallest size. */
            g_assert_not_reached ();
        }

        case NAUTILUS_LIST_ICON_SIZE_MEDIUM:
        {
            return 1.5;
        }

        case NAUTILUS_GRID_ICON_SIZE_SMALL:
        {
            return 2.0;
        }

        /* case NAUTILUS_LIST_ICON_SIZE_LARGE */
        case NAUTILUS_GRID_ICON_SIZE_SMALL_PLUS:
        {
            return 2.0;
        }

        case NAUTILUS_GRID_ICON_SIZE_MEDIUM:
        {
            return 3.0;
        }

        case NAUTILUS_GRID_ICON_SIZE_LARGE:
        {
            return 4.0;
        }

        case NAUTILUS_GRID_ICON_SIZE_EXTRA_LARGE:
        {
            return 5.0;
        }

        default:
        {
            g_assert_not_reached ();
        }
        break;
    }
}

static float
get_dash_length (guint size)
{
    switch (size)
    {
        case NAUTILUS_LIST_ICON_SIZE_SMALL:
        {
            /* We don't want to draw borders for the smallest size. */
            g_assert_not_reached ();
        }

        case NAUTILUS_LIST_ICON_SIZE_MEDIUM:
        {
            return 6.0;
        }

        case NAUTILUS_GRID_ICON_SIZE_SMALL:
        {
            return 10.0;
        }

        /* case NAUTILUS_LIST_ICON_SIZE_LARGE */
        case NAUTILUS_GRID_ICON_SIZE_SMALL_PLUS:
        {
            return 10.0;
        }

        case NAUTILUS_GRID_ICON_SIZE_MEDIUM:
        {
            return 15.0;
        }

        case NAUTILUS_GRID_ICON_SIZE_LARGE:
        {
            return 20;
        }

        case NAUTILUS_GRID_ICON_SIZE_EXTRA_LARGE:
        {
            return 25;
        }

        default:
        {
            g_assert_not_reached ();
        }
        break;
    }
}

static float
get_dash_radius (guint size)
{
    switch (size)
    {
        case NAUTILUS_LIST_ICON_SIZE_SMALL:
        {
            /* We don't want to draw borders for the smallest size. */
            g_assert_not_reached ();
        }

        case NAUTILUS_LIST_ICON_SIZE_MEDIUM:
        {
            return 4;
        }

        case NAUTILUS_GRID_ICON_SIZE_SMALL:
        {
            return 5.33;
        }

        /* case NAUTILUS_LIST_ICON_SIZE_LARGE */
        case NAUTILUS_GRID_ICON_SIZE_SMALL_PLUS:
        {
            return 5.33;
        }

        case NAUTILUS_GRID_ICON_SIZE_MEDIUM:
        {
            return 8.0;
        }

        case NAUTILUS_GRID_ICON_SIZE_LARGE:
        {
            return 10.66;
        }

        case NAUTILUS_GRID_ICON_SIZE_EXTRA_LARGE:
        {
            return 13.33;
        }

        default:
        {
            g_assert_not_reached ();
        }
        break;
    }
}

#define DASH_STROKE_FRACTION 13.0 / 20.0

void
nautilus_ui_draw_icon_dashed_border (GtkSnapshot     *snapshot,
                                     graphene_rect_t *rect,
                                     GdkRGBA          color)
{
    float width = rect->size.width;
    float stroke_width = get_dash_width (width);
    const float ideal_dash_length = get_dash_length (width) + stroke_width;
    const float radius = get_dash_radius (width);
    /* Need to inset the rectangle and the dash length by the dash width. */
    graphene_rect_t *dash_bounds = graphene_rect_inset (rect,
                                                        stroke_width / 2.0,
                                                        stroke_width / 2.0);
    /* Calculate the path length and divide it by the number of dashes to have
     * an exact fractional dash length with no overlap at the start/end point.
     */
    float border_length = dash_bounds->size.width * 2 +
                          dash_bounds->size.height * 2 +
                          2 * G_PI * radius - 8 * radius;
    const float number_of_dashes = round (border_length / ideal_dash_length);
    float dash_length = border_length / number_of_dashes;
    float dash_pattern[] =
    {
        dash_length * DASH_STROKE_FRACTION,
        dash_length * (1 - DASH_STROKE_FRACTION),
    };
    graphene_size_t arc_size = GRAPHENE_SIZE_INIT (radius, radius);
    GskRoundedRect round_rect;
    GskPathBuilder *path_builder = gsk_path_builder_new ();
    g_autoptr (GskStroke) stroke = gsk_stroke_new (stroke_width);

    gsk_rounded_rect_init (&round_rect, dash_bounds, &arc_size, &arc_size, &arc_size, &arc_size);

    gsk_path_builder_add_rounded_rect (path_builder, &round_rect);
    gsk_path_builder_close (path_builder);

    g_autoptr (GskPath) path = gsk_path_builder_free_to_path (path_builder);

    gsk_stroke_set_dash (stroke, dash_pattern, G_N_ELEMENTS (dash_pattern));
    gsk_stroke_set_line_cap (stroke, GSK_LINE_CAP_ROUND);

    gtk_snapshot_append_stroke (snapshot, path, stroke, &color);
}

GtkSvg *
nautilus_ui_get_cut_svg (gboolean large)
{
    if (large)
    {
        static GtkSvg *svg_large = NULL;

        if (G_UNLIKELY (svg_large == NULL))
        {
            const char *resource =
                "/org/gnome/nautilus/icons/scalable/actions/cut-large-symbolic.svg";

            svg_large = gtk_svg_new_from_resource (resource);
        }

        return svg_large;
    }
    else
    {
        static GtkSvg *svg_small = NULL;

        if (G_UNLIKELY (svg_small == NULL))
        {
            const char *resource =
                "/org/gnome/nautilus/icons/scalable/actions/cut-symbolic.svg";

            svg_small = gtk_svg_new_from_resource (resource);
        }

        return svg_small;
    }
}

void
nautilus_ui_draw_svg (GtkSnapshot           *snapshot,
                      GtkSvg                *svg,
                      const graphene_rect_t *rect,
                      GdkRGBA                color)
{
    const GdkRGBA colors[] = {color};

    gtk_snapshot_save (snapshot);
    gtk_snapshot_translate (snapshot, &rect->origin);
    gtk_symbolic_paintable_snapshot_symbolic (GTK_SYMBOLIC_PAINTABLE (svg),
                                              snapshot,
                                              rect->size.width,
                                              rect->size.height,
                                              colors,
                                              G_N_ELEMENTS (colors));
    gtk_snapshot_restore (snapshot);
}

#define STACK_SHADOW_RADIUS 10

static GdkPaintable *
draw_drag_count_badge (GdkPaintable *stacked_icons,
                       GtkWidget    *widget,
                       guint         n_items)
{
    if (n_items <= 1)
    {
        return stacked_icons;
    }

    int width = gdk_paintable_get_intrinsic_width (stacked_icons);
    int height = gdk_paintable_get_intrinsic_height (stacked_icons);

    g_autoptr (GtkSnapshot) snapshot = gtk_snapshot_new ();

    gdk_paintable_snapshot (stacked_icons, GDK_SNAPSHOT (snapshot), width, height);
    g_object_unref (stacked_icons);

    /* Determine badge colors. The matching foreground for the accent is white. */
    GdkRGBA badge_fg = { 1.f, 1.f, 1.f, 1.f };
    AdwStyleManager *style_manager = adw_style_manager_get_default ();
    g_autofree GdkRGBA *badge_bg = adw_style_manager_get_accent_color_rgba (style_manager);

    /* Set up badge geometry constants and limits. */
    const float badge_height = 22.f;
    const float offset_x = 7.f;
    const float offset_y = 11.f;
    const guint count_limit = 9999;

    /* Create the label for the item count, capping it at the limit. */
    g_autofree gchar *count_label = (n_items > count_limit)
                                    /* Translators: This refers to a capped amount of items */
                                    ? g_strdup_printf (C_("badge_count", "%u+"), count_limit)
                                    : g_strdup_printf ("%u", n_items);

    g_autoptr (PangoLayout) layout = gtk_widget_create_pango_layout (widget, count_label);

    g_autoptr (PangoAttrList) attrs = pango_attr_list_new ();
    const float font_scale = 0.55f;

    pango_attr_list_insert (attrs, pango_attr_weight_new (PANGO_WEIGHT_SEMIBOLD));
    pango_attr_list_insert (attrs,
                            pango_attr_size_new_absolute ((int) roundf (badge_height * font_scale * PANGO_SCALE)));
    pango_layout_set_attributes (layout, attrs);

    /* Measure text dimensions for centering and to determine if the badge needs to expand into a pill shape. */
    PangoRectangle ink_rect;
    pango_layout_get_pixel_extents (layout, &ink_rect, NULL);

    const float horizontal_padding = 4.f;
    float badge_width = MAX (badge_height, ink_rect.width + 2.0f * horizontal_padding);
    float badge_x = width - badge_width - offset_x;
    float badge_y = height - badge_height - offset_y;

    /* Create rounded rectangle for the badge shape (circle or pill). */
    graphene_rect_t badge_rect = GRAPHENE_RECT_INIT (badge_x, badge_y, badge_width, badge_height);
    GskRoundedRect rounded_rect;

    gsk_rounded_rect_init_from_rect (&rounded_rect, &badge_rect, badge_height / 2.0f);

    /* Draw the badge background with a rounded clip. */
    gtk_snapshot_push_rounded_clip (snapshot, &rounded_rect);
    gtk_snapshot_append_color (snapshot, badge_bg, &badge_rect);
    gtk_snapshot_pop (snapshot);

    /* Draw the count text centered within the badge. */
    gtk_snapshot_save (snapshot);
    gtk_snapshot_translate (snapshot,
                            &GRAPHENE_POINT_INIT (
                                badge_x + (badge_width - ink_rect.width) / 2.0f - ink_rect.x,
                                badge_y + (badge_height - ink_rect.height) / 2.0f - ink_rect.y));
    gtk_snapshot_append_layout (snapshot, layout, &badge_fg);
    gtk_snapshot_restore (snapshot);

    return gtk_snapshot_to_paintable (snapshot, NULL);
}

GdkPaintable *
nautilus_ui_draw_stacked_icons (GQueue    *icons,
                                uint       size,
                                GtkWidget *widget,
                                guint      n_items)
{
    g_autoptr (GtkSnapshot) snapshot = gtk_snapshot_new ();
    /* A wide shadow for the pile of icons gives a sense of floating. */
    GskShadow stack_shadow =
    {
        .color = {0, 0, 0, .alpha = 0.15}, .dx = 0, .dy = 2,
        .radius = STACK_SHADOW_RADIUS
    };
    /* A slight shadow swhich makes each icon in the stack look separate. */
    GskShadow icon_shadow = {.color = {0, 0, 0, .alpha = 0.30}, .dx = 0, .dy = 1, .radius = 1 };

    /* When there are 2 or 3 identical icons, we need to space them more,
     * otherwise it would be hard to tell there is more than one icon at all.
     * The more icons we have, the easier it is to notice multiple icons are
     * stacked, and the more compact we want to be.
     *
     *  1 icon          2 icons         3 icons         4+ icons
     *  .--------.      .--------.      .--------.      .--------.
     *  |        |      |        |      |        |      |        |
     *  |        |      |        |      |        |      |        |
     *  |        |      |        |      |        |      |        |
     *  |        |      |        |      |        |      |        |
     *  '--------'      |--------|      |--------|      |--------|
     *                  |        |      |        |      |--------|
     *                  |        |      |--------|      |--------|
     *                  '--------'      |        |      |--------|
     *                                  '--------'      '--------'
     */
    guint n_icons = g_queue_get_length (icons);
    float dx = (n_icons % 2 == 1) ? 6 : -6;
    float dy = (n_icons == 2) ? 10 : (n_icons == 3) ? 6 : (n_icons >= 4) ? 4 : 0;

    /* We want the first icon on top of every other. So we need to start drawing
     * the stack from the bottom, that is, from the last icon. This requires us
     * to jump to the last position and then move upwards one step at a time.
     * Also, add an offset for the shadow itself.
     */
    graphene_point_t shadow_offset = GRAPHENE_POINT_INIT (STACK_SHADOW_RADIUS + (dx / 2),
                                                          STACK_SHADOW_RADIUS + dy * n_icons);

    gtk_snapshot_translate (snapshot, &shadow_offset);
    gtk_snapshot_push_shadow (snapshot, &stack_shadow, 1);
    for (GList *l = g_queue_peek_tail_link (icons); l != NULL; l = l->prev)
    {
        double w = gdk_paintable_get_intrinsic_width (l->data);
        double h = gdk_paintable_get_intrinsic_height (l->data);
        /* Offsets needed to center thumbnails. Floored to keep images sharp. */
        float x = floor ((size - w) / 2);
        float y = floor ((size - h) / 2);

        gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (-dx, -dy));

        /* Alternate horizontal offset direction to give a rough pile look. */
        dx = -dx;

        gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (x, y));
        gtk_snapshot_push_shadow (snapshot, &icon_shadow, 1);

        gdk_paintable_snapshot (l->data, snapshot, w, h);

        gtk_snapshot_pop (snapshot); /* End of icon shadow */
        gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (-x, -y));
    }
    gtk_snapshot_pop (snapshot); /* End of stack shadow */

    return draw_drag_count_badge (gtk_snapshot_to_paintable (snapshot, NULL), widget, n_items);
}
