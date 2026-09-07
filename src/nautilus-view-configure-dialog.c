/*
 * SPDX-FileCopyrightText: 2004 Novell, Inc.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Authors: Dave Camp <dave@ximian.com>
 *          Corey Berla <corey@berla.me>
 */

#include "nautilus-view-configure-dialog.h"

#include <adwaita.h>
#include <string.h>
#include <gtk/gtk.h>
#include <glib/gi18n.h>

#include "libnautilus-extension/nautilus-column-private.h"
#include "nautilus-file.h"
#include "nautilus-global-preferences.h"
#include "nautilus-grid-cell.h"
#include "nautilus-metadata.h"
#include "nautilus-tag-manager.h"
#include "nautilus-view-info.h"

#include "nautilus-column-utilities.h"

struct _NautilusViewConfigureDialog
{
    AdwDialog parent;

    GListModel *model;
    GtkWidget *list_box;
    GtkWidget *window_title;
    GtkWidget *banner;
    GtkWidget *use_custom_box;
    GtkWidget *use_custom_row;

    GMenuModel *row_button_menu;
    GtkSizeGroup *suffix_size_group;
    GActionGroup *action_group;

    NautilusColumn *drag_column;
    guint orig_drag_pos;

    NautilusFile *file;
    GtkListBoxRow *row_with_open_menu;

    gboolean show_name_row;
    gboolean show_starred_row;
    guint current_active;
    guint view_id;
    const char *title;
    guint max_active;
    const char *description;
};

enum
{
    PROP_DESCRIPTION = 1,
    PROP_FILE,
    PROP_MAX_REACHED,
    PROP_TITLE,
    PROP_VIEW_ID,
    NUM_PROPERTIES
};

static GParamSpec *properties[NUM_PROPERTIES];

enum
{
    CHANGED,
    LAST_SIGNAL
};
static guint signals[LAST_SIGNAL];

G_DEFINE_FINAL_TYPE (NautilusViewConfigureDialog, nautilus_view_configure_dialog, ADW_TYPE_DIALOG);

static GStrv
get_column_names (NautilusViewConfigureDialog *self,
                  gboolean                     only_visible)
{
    g_autoptr (GStrvBuilder) builder = g_strv_builder_new ();

    for (guint i = 0; i < g_list_model_get_n_items (self->model); i++)
    {
        g_autoptr (NautilusColumn) column = g_list_model_get_item (self->model, i);
        gboolean visible = nautilus_column_get_visible (column);

        if (!only_visible || visible)
        {
            g_strv_builder_add (builder, nautilus_column_peek_name (column));
        }
    }

    return g_strv_builder_end (builder);
}

static void
list_changed (NautilusViewConfigureDialog *self)
{
    g_auto (GStrv) column_order = get_column_names (self, FALSE);
    g_auto (GStrv) visible_columns = get_column_names (self, TRUE);

    g_signal_emit (self, signals[CHANGED], 0, column_order, visible_columns);
}

/**
 * @up: TRUE when moving up (decreasing position), FALSE when moving down
 */
static void
move_row (NautilusViewConfigureDialog *self,
          GtkListBoxRow               *row,
          gboolean                     up)
{
    guint i = gtk_list_box_row_get_index (row);
    g_autoptr (NautilusColumn) column = g_list_model_get_item (self->model, i);
    guint n_items = g_list_model_get_n_items (self->model);

    if ((up && i <= 0) || (!up && i >= n_items))
    {
        return;
    }

    g_list_store_remove (G_LIST_STORE (self->model), i);
    g_list_store_insert (G_LIST_STORE (self->model), i + (up ? -1 : 1), column);

    list_changed (self);
}

static gboolean
is_special_folder (NautilusViewConfigureDialog *self)
{
    return (nautilus_file_is_in_trash (self->file) ||
            nautilus_file_is_in_search (self->file) ||
            nautilus_file_is_in_recent (self->file));
}

static void action_move_row_up (GSimpleAction *action,
                                GVariant      *state,
                                gpointer       user_data)
{
    NautilusViewConfigureDialog *self = NAUTILUS_VIEW_CONFIGURE_DIALOG (user_data);

    g_assert (GTK_IS_LIST_BOX_ROW (self->row_with_open_menu));

    move_row (self, self->row_with_open_menu, TRUE);
}

static void action_move_row_down (GSimpleAction *action,
                                  GVariant      *state,
                                  gpointer       user_data)
{
    NautilusViewConfigureDialog *self = NAUTILUS_VIEW_CONFIGURE_DIALOG (user_data);

    g_assert (GTK_IS_LIST_BOX_ROW (self->row_with_open_menu));

    move_row (self, self->row_with_open_menu, FALSE);
}

static const GActionEntry actions[] =
{
    { .name = "move-up", .activate = action_move_row_up },
    { .name = "move-down", .activate = action_move_row_down }
};

static void
set_view_id (NautilusViewConfigureDialog *self,
             guint                        view_id)
{
    switch (view_id)
    {
        case NAUTILUS_VIEW_LIST_ID:
        {
            self->title = _("Visible Columns");
            self->description = NULL;
            self->show_name_row = TRUE;
            self->show_starred_row = TRUE;
            self->max_active = G_MAXUINT;
        }
        break;

        case NAUTILUS_VIEW_GRID_ID:
        {
            self->title = _("Grid View Captions");
            self->description = _("Add information to be displayed beneath file and folder names. "
                                  "More information will appear when zooming closer.");
            self->show_name_row = FALSE;
            self->show_starred_row = FALSE;
            self->max_active = NAUTILUS_GRID_CELL_N_CAPTIONS;
        }
        break;

        default:
        {
            g_assert_not_reached ();
        }
    }
}

static void
nautilus_view_configure_dialog_set_property (GObject      *object,
                                             guint         param_id,
                                             const GValue *value,
                                             GParamSpec   *pspec)
{
    NautilusViewConfigureDialog *self;

    self = NAUTILUS_VIEW_CONFIGURE_DIALOG (object);

    switch (param_id)
    {
        case PROP_FILE:
        {
            self->file = g_value_get_object (value);
        }
        break;

        case PROP_VIEW_ID:
        {
            set_view_id (self, g_value_get_uint (value));
            g_object_notify (object, "title");
            g_object_notify (object, "description");
        }
        break;

        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (object, param_id, pspec);
        }
        break;
    }
}

static void
nautilus_view_configure_dialog_get_property (GObject    *object,
                                             guint       param_id,
                                             GValue     *value,
                                             GParamSpec *pspec)
{
    NautilusViewConfigureDialog *self = NAUTILUS_VIEW_CONFIGURE_DIALOG (object);

    switch (param_id)
    {
        case PROP_DESCRIPTION:
        {
            g_value_set_string (value, self->description);
        }
        break;

        case PROP_MAX_REACHED:
        {
            g_value_set_boolean (value, self->current_active >= self->max_active);
        }
        break;

        case PROP_TITLE:
        {
            g_value_set_string (value, self->title);
        }
        break;

        default:
        {
            G_OBJECT_WARN_INVALID_PROPERTY_ID (object, param_id, pspec);
        }
        break;
    }
}

static void
notify_row_switch_cb (GObject    *object,
                      GParamSpec *pspec,
                      gpointer    user_data)
{
    NautilusViewConfigureDialog *self = user_data;
    guint active_rows = 0;    

    list_changed (self);

    for (guint i = 0; i < g_list_model_get_n_items (self->model); i++)
    {
        g_autoptr (NautilusColumn) column = g_list_model_get_item (self->model, i);
        gboolean visible;

        g_object_get (column, "visible", &visible, NULL);

        if (visible)
        {
            active_rows += 1;
        }
    }

    self->current_active = active_rows;
    g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_MAX_REACHED]);
}

static GdkContentProvider *
on_row_drag_prepare (GtkDragSource *source,
                     gdouble        x,
                     gdouble        y,
                     gpointer       user_data)
{
    GtkWidget *widget = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (source));
    NautilusColumn *column = user_data;
    NautilusViewConfigureDialog *self;

    self = NAUTILUS_VIEW_CONFIGURE_DIALOG (gtk_widget_get_ancestor (widget, NAUTILUS_TYPE_VIEW_CONFIGURE_DIALOG));
    if (!g_list_store_find (G_LIST_STORE (self->model), column, &self->orig_drag_pos))
    {
        return NULL;
    }

    self->drag_column = column;

    return gdk_content_provider_new_typed (NAUTILUS_TYPE_COLUMN, user_data);
}

static void
drag_begin_cb (GtkDragSource *source,
               GdkDrag       *drag)
{
    /* Use a dummy widget so that GTK doesn't automatically use a generic
     * placeholder icon. */
    gtk_drag_icon_set_child (GTK_DRAG_ICON (gtk_drag_icon_get_for_drag (drag)),
                             gtk_box_new (GTK_ORIENTATION_VERTICAL, 0));
}

static gboolean
on_row_drag_cancel (GtkDragSource       *source,
                    GdkDrag             *drag,
                    GdkDragCancelReason *reason,
                    gpointer             user_data)
{
    NautilusViewConfigureDialog *self = user_data;
    guint pos;

    if (g_list_store_find (G_LIST_STORE (self->model), self->drag_column, &pos))
    {
        g_list_store_remove (G_LIST_STORE (self->model), pos);
        g_list_store_insert (G_LIST_STORE (self->model), self->orig_drag_pos, self->drag_column);
        list_changed (self);

        return FALSE;
    }

    return TRUE;
}

static GdkDragAction
on_row_drop_enter (GtkDropTarget *target,
                   gdouble        x,
                   gdouble        y,
                   gpointer       user_data)
{
    NautilusColumn *drop_column = user_data;
    NautilusColumn *drag_column;
    NautilusViewConfigureDialog *self;
    GtkWidget *row = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (target));
    const GValue *value = gtk_drop_target_get_value (target);
    guint orig_pos, dest_pos = 0;

    if (value == NULL || !G_VALUE_HOLDS (value, NAUTILUS_TYPE_COLUMN))
    {
        return 0;
    }

    self = NAUTILUS_VIEW_CONFIGURE_DIALOG (gtk_widget_get_ancestor (row, NAUTILUS_TYPE_VIEW_CONFIGURE_DIALOG));
    drag_column = g_value_get_object (value);

    if (drop_column == drag_column)
    {
        return GDK_ACTION_MOVE;
    }

    if (g_list_store_find (G_LIST_STORE (self->model), drag_column, &orig_pos) &&
        g_list_store_find (G_LIST_STORE (self->model), drop_column, &dest_pos))
    {
        g_list_store_remove (G_LIST_STORE (self->model), orig_pos);
        g_list_store_insert (G_LIST_STORE (self->model), dest_pos, drag_column);
        list_changed (self);

        return GDK_ACTION_MOVE;
    }

    return 0;
}

static gboolean
on_row_drop (GtkDropTarget *self,
             const GValue  *value,
             gdouble        x,
             gdouble        y,
             gpointer       user_data)
{
    return TRUE;
}

static void
on_create_row_menu_cb (GtkMenuButton *menu_button,
                       GtkListBoxRow *row)
{
    GAction *action_up;
    GAction *action_down;
    guint row_index = gtk_list_box_row_get_index (row);
    NautilusViewConfigureDialog *self = NAUTILUS_VIEW_CONFIGURE_DIALOG (
        gtk_widget_get_ancestor (GTK_WIDGET (row), NAUTILUS_TYPE_VIEW_CONFIGURE_DIALOG));

    action_up = g_action_map_lookup_action (G_ACTION_MAP (self->action_group), "move-up");
    action_down = g_action_map_lookup_action (G_ACTION_MAP (self->action_group), "move-down");

    self->row_with_open_menu = row;
    g_simple_action_set_enabled (G_SIMPLE_ACTION (action_up), TRUE);
    g_simple_action_set_enabled (G_SIMPLE_ACTION (action_down), TRUE);

    if (row_index == 0 || (self->show_name_row && row_index <= 1))
    {
        /* If shown, "name" is always the first row */
        g_simple_action_set_enabled (G_SIMPLE_ACTION (action_up), FALSE);
    }
    guint last_movable_index =
        g_list_model_get_n_items (self->model) - (self->show_starred_row ? 2 : 1);

    if (row_index == last_movable_index)
    {
        g_simple_action_set_enabled (G_SIMPLE_ACTION (action_down), FALSE);
    }
}

static gboolean
determine_row_sensitivity(GBinding*     binding,
                          const GValue* from_value,
                          GValue*       to_value,
                          gpointer      user_data)
{
    AdwSwitchRow *row = (AdwSwitchRow *) g_binding_dup_target (binding);
    gboolean is_sensitive = (row != NULL && adw_switch_row_get_active (row)) ||
                            !g_value_get_boolean (from_value);

    g_value_set_boolean (to_value, is_sensitive);

    return TRUE;
}

static GtkWidget *
add_list_box_row (GObject  *item,
                  gpointer  user_data)
{
    NautilusColumn *column = NAUTILUS_COLUMN (item);
    NautilusViewConfigureDialog *self = user_data;
    const char *label = nautilus_column_peek_label (column);
    const char *name = nautilus_column_peek_name (column);
    GtkWidget *row = NULL;
    GtkWidget *menu_button;
    GtkWidget *drag_image;
    GtkEventController *controller;

    if (g_strcmp0 (name, "name") == 0)
    {
        //if (self->show_name_row)
        {
            row = adw_action_row_new ();
            adw_action_row_add_prefix (ADW_ACTION_ROW (row), gtk_image_new ());
            adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), label);
        }

        return row;
    }

    row = adw_switch_row_new ();
    adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), label);
    
    g_object_bind_property (column, "visible", row, "active",
                            G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);
    g_object_bind_property_full (self, "max-reached", row, "activatable",
                                 G_BINDING_SYNC_CREATE | G_BINDING_INVERT_BOOLEAN,
                                 determine_row_sensitivity,
                                 NULL, self, NULL);
    g_signal_connect (row, "notify::active",
                      G_CALLBACK (notify_row_switch_cb),
                      self);

    if (g_strcmp0 (name, "starred") == 0)
    {
        /* Add dummy prefix and suffix for alignment */
        GtkWidget *dummy_suffix = adw_bin_new ();

        adw_action_row_add_prefix (ADW_ACTION_ROW (row), gtk_image_new ());
        adw_action_row_add_suffix (ADW_ACTION_ROW (row), dummy_suffix);
        gtk_size_group_add_widget (self->suffix_size_group, dummy_suffix);

        return row;
    }

    /* Add move up/down operation menu */
    menu_button = gtk_menu_button_new ();
    gtk_menu_button_set_icon_name (GTK_MENU_BUTTON (menu_button), "view-more-symbolic");
    gtk_widget_set_tooltip_text (GTK_WIDGET (menu_button), _("View More"));
    gtk_menu_button_set_menu_model (GTK_MENU_BUTTON (menu_button), self->row_button_menu);
    gtk_menu_button_set_create_popup_func (GTK_MENU_BUTTON (menu_button),
                                           (GtkMenuButtonCreatePopupFunc) on_create_row_menu_cb, row, NULL);
    gtk_widget_set_valign (menu_button, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class (menu_button, "flat");
    adw_action_row_add_suffix (ADW_ACTION_ROW (row), menu_button);
    gtk_size_group_add_widget (self->suffix_size_group, menu_button);

    drag_image = gtk_image_new_from_icon_name ("list-drag-handle-symbolic");
    adw_action_row_add_prefix (ADW_ACTION_ROW (row), drag_image);

    controller = GTK_EVENT_CONTROLLER (gtk_drag_source_new ());
    gtk_drag_source_set_actions (GTK_DRAG_SOURCE (controller), GDK_ACTION_MOVE);
    g_signal_connect (controller, "prepare", G_CALLBACK (on_row_drag_prepare), column);
    g_signal_connect (controller, "drag-begin", G_CALLBACK (drag_begin_cb), NULL);
    g_signal_connect (controller, "drag-cancel", G_CALLBACK (on_row_drag_cancel), self);
    gtk_widget_add_controller (row, controller);

    controller = GTK_EVENT_CONTROLLER (gtk_drop_target_new (NAUTILUS_TYPE_COLUMN, GDK_ACTION_MOVE));
    gtk_drop_target_set_preload (GTK_DROP_TARGET (controller), TRUE);
    g_signal_connect (controller, "enter", G_CALLBACK (on_row_drop_enter), column);
    g_signal_connect (controller, "drop", G_CALLBACK (on_row_drop), column);
    gtk_widget_add_controller (row, controller);

    return row;
}

static guint
strv_index (GStrv       column_order,
            const char *name)
{
    for (gint i = 0; column_order[i] != NULL; i++)
    {
        if (g_strcmp0 (column_order[i], name) == 0)
        {
            return i;
        }
    }

    return G_MAXUINT;
}

static gint
column_sort_func (gconstpointer a,
                  gconstpointer b,
                  gpointer      user_data)
{
    NautilusColumn *col_a = (NautilusColumn *) a;
    NautilusColumn *col_b = (NautilusColumn *) b;
    GStrv column_order = user_data;
    guint a_pos = strv_index (column_order, nautilus_column_peek_name (col_a));
    guint b_pos = strv_index (column_order, nautilus_column_peek_name (col_b));

    return a_pos == b_pos ? 0 : a_pos < b_pos ? -1 : 1;
}

static void
nautilus_view_configure_dialog_close_attempt (NautilusViewConfigureDialog *self)
{
    g_auto (GStrv) column_order = get_column_names (self, FALSE);
    g_auto (GStrv) visible_columns = get_column_names (self, TRUE);
    gboolean has_custom;

    if (self->view_id == NAUTILUS_VIEW_GRID_ID)
    {
        nautilus_file_set_metadata (self->file,
                                    NAUTILUS_METADATA_KEY_ICON_VIEW_CAPTIONS,
                                    NAUTILUS_METADATA_STRING, NULL);
        return;
    }

    has_custom = adw_switch_row_get_active (ADW_SWITCH_ROW (self->use_custom_row));
    if (has_custom)
    {
        nautilus_column_save_metadata (self->file, column_order, visible_columns);
    }
    else
    {
        g_settings_set_strv (nautilus_list_view_preferences,
                             NAUTILUS_PREFERENCES_LIST_VIEW_DEFAULT_COLUMN_ORDER,
                             (const char **) column_order);
        g_settings_set_strv (nautilus_list_view_preferences,
                             NAUTILUS_PREFERENCES_LIST_VIEW_DEFAULT_VISIBLE_COLUMNS,
                             (const char **) visible_columns);

        nautilus_column_save_metadata (self->file, NULL, NULL);
    }

    adw_dialog_force_close (ADW_DIALOG (self));
}

static void
set_column_order (NautilusViewConfigureDialog  *self,
                  char                        **column_order)
{
    g_list_store_sort (G_LIST_STORE (self->model), column_sort_func, column_order);
}

static void
set_visible_columns (NautilusViewConfigureDialog  *self,
                     char                        **visible_columns)
{
    for (guint i = 0; i < g_list_model_get_n_items (self->model); i++)
    {
        g_autoptr (NautilusColumn) column = g_list_model_get_item (self->model, i);
        const char *name = nautilus_column_peek_name (column);
        gboolean visible = g_strv_contains ((const char **) visible_columns, name);

        g_object_set (column, "visible", visible, NULL);
    }
}

static void
use_default_clicked_callback (GtkWidget *button,
                              gpointer   user_data)
{
    NautilusViewConfigureDialog *self = user_data;

    g_auto (GStrv) default_columns = NULL;
    g_auto (GStrv) default_order = NULL;

    if (self->view_id == NAUTILUS_VIEW_LIST_ID)
    {
    nautilus_column_save_metadata (self->file, NULL, NULL);

    /* set view values ourselves, as new metadata could not have been
     * updated yet.
     */
    default_columns = nautilus_column_get_default_visible_columns (self->file);
    default_order = nautilus_column_get_default_column_order (self->file);
    set_visible_columns (self, default_columns);
    set_column_order (self, default_order);
    }
    else if (self->view_id == NAUTILUS_VIEW_GRID_ID)
    {
        nautilus_file_set_metadata (self->file,
                                    NAUTILUS_METADATA_KEY_ICON_VIEW_CAPTIONS,
                                    NAUTILUS_METADATA_STRING, NULL);
    }

    gtk_widget_set_visible (self->use_custom_box, TRUE);
    adw_switch_row_set_active (ADW_SWITCH_ROW (self->use_custom_row), FALSE);
    adw_banner_set_revealed (ADW_BANNER (self->banner), FALSE);

    list_changed (self);
}

static gboolean
can_star_contents (NautilusFile *file)
{
    return nautilus_tag_manager_can_star_contents (nautilus_tag_manager_get (),
                                                   nautilus_file_get_location (file));
}

static void
populate_list (NautilusViewConfigureDialog *self)
{
    GList *columns = nautilus_get_columns_for_file (self->file);
    g_auto (GStrv) visible_columns = nautilus_column_get_visible_columns (self->file);
    g_auto (GStrv) column_order = nautilus_column_get_column_order (self->file);
    NautilusColumn *star_column = FALSE;

    g_list_store_remove_all (G_LIST_STORE (self->model));

    for (GList *l = columns; l != NULL; l = l->next)
    {
        NautilusColumn *column = l->data;
        const char *name = nautilus_column_peek_name (column);

        if (!self->show_name_row && strcmp (name, "name") == 0)
        {
            continue;
        }

        if (strcmp (name, "starred") == 0)
        {
            star_column = l->data;
            continue;
        }

        g_list_store_append (G_LIST_STORE (self->model), l->data);
    }

    /* Assure star column is always shown last */
    if (self->show_starred_row && star_column != NULL && can_star_contents (self->file))
    {
        /* Translators: Shown in the column chooser dialog, but not in
         *              the actual column header */
        g_object_set (star_column, "label", _("Starred"), NULL);
        g_list_store_append (G_LIST_STORE (self->model), star_column);
    }
    else
    {
        self->show_starred_row = FALSE;
    }

    set_visible_columns (self, visible_columns);
    set_column_order (self, column_order);

    nautilus_column_list_free (columns);
}

static void
nautilus_view_configure_dialog_constructed (GObject *object)
{
    NautilusViewConfigureDialog *self = NAUTILUS_VIEW_CONFIGURE_DIALOG (object);
    const char *name = nautilus_file_get_display_name (self->file);
    gboolean has_custom_columns;
    gboolean special_folder = is_special_folder (self);

    G_OBJECT_CLASS (nautilus_view_configure_dialog_parent_class)->constructed (object);


    adw_window_title_set_subtitle (ADW_WINDOW_TITLE (self->window_title), name);

    populate_list (self);

    has_custom_columns = nautilus_column_has_custom_settings (self->file);

    adw_switch_row_set_active (ADW_SWITCH_ROW (self->use_custom_row), has_custom_columns);

    gtk_widget_set_visible (self->use_custom_box, !special_folder && !has_custom_columns);
    adw_banner_set_revealed (ADW_BANNER (self->banner), has_custom_columns);

    if (special_folder)
    {
        adw_banner_set_button_label (ADW_BANNER (self->banner), NULL);
    }
}

static void
nautilus_view_configure_dialog_dispose (GObject *object)
{
    NautilusViewConfigureDialog *self = NAUTILUS_VIEW_CONFIGURE_DIALOG (object);

    gtk_widget_dispose_template (GTK_WIDGET (self), NAUTILUS_TYPE_VIEW_CONFIGURE_DIALOG);

    G_OBJECT_CLASS (nautilus_view_configure_dialog_parent_class)->dispose (object);
}

static void
nautilus_view_configure_dialog_finalize (GObject *object)
{
    NautilusViewConfigureDialog *self = NAUTILUS_VIEW_CONFIGURE_DIALOG (object);

    g_clear_object (&self->model);

    G_OBJECT_CLASS (nautilus_view_configure_dialog_parent_class)->finalize (object);
}

static void
nautilus_view_configure_dialog_class_init (NautilusViewConfigureDialogClass *klass)
{
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);
    GObjectClass *oclass = G_OBJECT_CLASS (klass);

    oclass->get_property = nautilus_view_configure_dialog_get_property;
    oclass->set_property = nautilus_view_configure_dialog_set_property;
    oclass->constructed = nautilus_view_configure_dialog_constructed;
    oclass->dispose = nautilus_view_configure_dialog_dispose;
    oclass->finalize = nautilus_view_configure_dialog_finalize;

    gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/nautilus/ui/nautilus-view-configure-dialog.ui");
    gtk_widget_class_bind_template_child (widget_class, NautilusViewConfigureDialog, list_box);
    gtk_widget_class_bind_template_child (widget_class, NautilusViewConfigureDialog, window_title);
    gtk_widget_class_bind_template_child (widget_class, NautilusViewConfigureDialog, banner);
    gtk_widget_class_bind_template_child (widget_class, NautilusViewConfigureDialog, use_custom_box);
    gtk_widget_class_bind_template_child (widget_class, NautilusViewConfigureDialog, use_custom_row);
    gtk_widget_class_bind_template_child (widget_class, NautilusViewConfigureDialog, row_button_menu);
    gtk_widget_class_bind_template_child (widget_class, NautilusViewConfigureDialog, suffix_size_group);
    gtk_widget_class_bind_template_callback (widget_class, use_default_clicked_callback);

    signals[CHANGED] = g_signal_new
                           ("changed",
                           G_TYPE_FROM_CLASS (klass),
                           G_SIGNAL_RUN_LAST,
                           0, NULL, NULL,
                           g_cclosure_marshal_generic,
                           G_TYPE_NONE,
                           2, G_TYPE_STRV, G_TYPE_STRV);

    properties[PROP_DESCRIPTION] =
        g_param_spec_string ("description", NULL, NULL,
                             NULL,
                             G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

    properties[PROP_FILE] =
        g_param_spec_object ("file", NULL, NULL,
                             NAUTILUS_TYPE_FILE,
                             G_PARAM_CONSTRUCT_ONLY |
                             G_PARAM_WRITABLE | G_PARAM_STATIC_STRINGS);

    properties[PROP_MAX_REACHED] =
        g_param_spec_boolean ("max-reached", NULL, NULL,
                              FALSE,
                              G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

    properties[PROP_TITLE] =
        g_param_spec_string ("title", NULL, NULL,
                             NULL,
                             G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

    properties[PROP_VIEW_ID] =
        g_param_spec_uint ("view-id", NULL, NULL,
                           NAUTILUS_VIEW_LIST_ID, NAUTILUS_VIEW_GRID_ID,
                           NAUTILUS_VIEW_LIST_ID,
                           G_PARAM_CONSTRUCT_ONLY | G_PARAM_WRITABLE | G_PARAM_STATIC_STRINGS);

    g_object_class_install_properties (oclass, G_N_ELEMENTS (properties), properties);
}

static void
nautilus_view_configure_dialog_init (NautilusViewConfigureDialog *self)
{
    gtk_widget_init_template (GTK_WIDGET (self));

    self->model = G_LIST_MODEL (g_list_store_new (G_TYPE_OBJECT));

    gtk_list_box_bind_model (GTK_LIST_BOX (self->list_box),
                             G_LIST_MODEL (self->model),
                             (GtkListBoxCreateWidgetFunc) add_list_box_row,
                             self,
                             NULL);

    /* Action group */
    self->action_group = G_ACTION_GROUP (g_simple_action_group_new ());
    g_action_map_add_action_entries (G_ACTION_MAP (self->action_group),
                                     actions,
                                     G_N_ELEMENTS (actions),
                                     self);
    gtk_widget_insert_action_group (GTK_WIDGET (self),
                                    "column-self",
                                    G_ACTION_GROUP (self->action_group));

    g_signal_connect_object (self, "close-attempt",
                             G_CALLBACK (nautilus_view_configure_dialog_close_attempt),
                             self, G_CONNECT_SWAPPED);
}

AdwDialog *
nautilus_view_configure_dialog_new (NautilusFile *file,
                                    guint         view_id)
{
    return g_object_new (NAUTILUS_TYPE_VIEW_CONFIGURE_DIALOG,
                         "file", file,
                         "view-id", view_id,
                         NULL);
}
