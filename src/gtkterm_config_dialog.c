/************************************************************************/
/* gtkterm_config_dialog.c                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Load, save and delete configurations                            */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
/*                                                                      */
/* This GtkTerm is free software: you can redistribute it and/or modify */
/* it under the terms of the GNU  General Public License as published   */
/* by the Free Software Foundation, either version 3 of the License,    */
/* or (at your option) any later version.                               */
/*                                                                      */
/* GtkTerm is distributed in the hope that it will be useful, but       */
/* WITHOUT ANY WARRANTY; without even the implied warranty of           */
/* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.                 */
/* See the GNU General Public License for more details.                 */
/*                                                                      */
/* You should have received a copy of the GNU General Public License    */
/* along with GtkTerm If not, see <https://www.gnu.org/licenses/>.      */
/************************************************************************/

#include <string.h>
#include <glib/gi18n.h>

#include "gtkterm.h"
#include "gtkterm_defaults.h"
#include "gtkterm_terminal.h"
#include "gtkterm_config_dialog.h"

/**
 * @brief The window a dialog was opened for
 *
 * @param widget A widget in the dialog.
 *
 * @return The main window.
 */
static GtkTermWindow *owner_of (gpointer widget) {
	return g_object_get_data (G_OBJECT (gtk_widget_get_root (GTK_WIDGET (widget))), "gtkterm-window");
}

/**
 * @brief Get the configuration selected in a list.
 *
 * @param list The list of configurations.
 *
 * @return The name, or NULL if nothing is selected.
 */
static const char *selected_name (GtkListBox *list) {
	GtkListBoxRow *row = gtk_list_box_get_selected_row (list);

	return row != NULL ? gtk_label_get_text (GTK_LABEL (gtk_list_box_row_get_child (row))) : NULL;
}

/**
 * @brief Load the selected configuration.
 *
 * @param list The list of configurations.
 */
static void on_load_ok_clicked (GtkListBox *list) {
	const char *name = selected_name (list);
	GtkTermWindow *window = owner_of (list);

	if (name != NULL)
		gtkterm_window_load_section (window, name);
}

/**
 * @brief Delete the selected configuration.
 *
 * @param list The list of configurations.
 */
static void on_delete_ok_clicked (GtkListBox *list) {
	const char *name = selected_name (list);
	GtkTermWindow *window = owner_of (list);
	GtkTerm *app = GTKTERM_APP (gtk_window_get_application (GTK_WINDOW (window)));

	if (name != NULL && !gtkterm_configuration_delete_section (app->config, name, NULL))
		gtkterm_show_infobar (window, _("Cannot delete section!"), GTK_MESSAGE_ERROR);
}

/**
 * @brief Show the list of configurations with an action for the OK button
 *
 * @param window The main window.
 *
 * @param title Title of the dialog.
 *
 * @param on_ok Callback of the OK button.
 */
static void select_config (GtkTermWindow *window, const char *title, GCallback on_ok) {
	g_autoptr (GtkBuilderScope) scope = gtk_builder_cscope_new ();
	g_autoptr (GtkBuilder) builder = gtk_builder_new ();
	GtkTerm *app = GTKTERM_APP (gtk_window_get_application (GTK_WINDOW (window)));
	g_auto (GStrv) sections = gtkterm_configuration_get_sections (app->config);

	gtk_builder_cscope_add_callback_symbols (GTK_BUILDER_CSCOPE (scope),
		"on_ok_clicked", on_ok,
		"gtk_window_destroy", G_CALLBACK (gtk_window_destroy),
		"gtk_widget_activate_default", G_CALLBACK (gtk_widget_activate_default),
		NULL);
	gtk_builder_set_scope (builder, scope);
	gtk_builder_add_from_resource (builder, "/com/github/jeija/gtkterm/select_config_dialog.ui", NULL);

	GtkWindow *dialog = GTK_WINDOW (gtk_builder_get_object (builder, "select_config_window"));
	GtkListBox *list = GTK_LIST_BOX (gtk_builder_get_object (builder, "select_config_list"));

	for (char **section = sections; *section != NULL; section++) {
		g_autoptr (GtkBuilder) row_builder = gtk_builder_new_from_resource ("/com/github/jeija/gtkterm/config_row.ui");
		GtkLabel *row = GTK_LABEL (gtk_builder_get_object (row_builder, "config_row"));

		gtk_label_set_text (row, *section);
		gtk_list_box_append (list, GTK_WIDGET (row));
	}

	g_object_set_data (G_OBJECT (dialog), "gtkterm-window", window);
	gtk_window_set_title (dialog, title);
	gtk_window_set_transient_for (dialog, GTK_WINDOW (window));
	gtk_window_present (dialog);
}

/**
 * @brief Save the configuration when overwriting it is confirmed.
 *
 * @param source The alert dialog.
 *
 * @param result The answer.
 *
 * @param data Name of the configuration, freed here.
 */
static void on_overwrite_response (GObject *source, GAsyncResult *result, gpointer data) {
	GtkTermWindow *window = g_object_get_data (source, "gtkterm-window");

	if (gtk_alert_dialog_choose_finish (GTK_ALERT_DIALOG (source), result, NULL) == 0)
		gtkterm_window_save_section (window, data);

	g_free (data);
}

/**
 * @brief Save under the entered name, ask first if it exists.
 *
 * @param entry The entry.
 */
static void on_save_ok_clicked (GtkEditable *entry) {
	const char *name = gtk_editable_get_text (entry);
	GtkTermWindow *window = owner_of (entry);
	GtkTerm *app = GTKTERM_APP (gtk_window_get_application (GTK_WINDOW (window)));

	if (*name == '\0' || strlen (name) >= MAX_SECTION_LENGTH)
		return;

	if (!gtkterm_configuration_has_section (app->config, name) || g_str_equal (name, DEFAULT_SECTION)) {
		gtkterm_window_save_section (window, name);
		return;
	}

	const char * const buttons[] = { _("_Yes"), _("_Cancel"), NULL };
	GtkAlertDialog *alert = gtk_alert_dialog_new (_("Section [%s] already exists.\n\nDo you want to overwrite it ?"), name);

	gtk_alert_dialog_set_modal (alert, TRUE);
	gtk_alert_dialog_set_buttons (alert, buttons);
	gtk_alert_dialog_set_default_button (alert, 0);
	gtk_alert_dialog_set_cancel_button (alert, 1);
	g_object_set_data (G_OBJECT (alert), "gtkterm-window", window);
	gtk_alert_dialog_choose (alert, GTK_WINDOW (window), NULL, on_overwrite_response, g_strdup (name));
	g_object_unref (alert);
}

/**
 * @brief Accept only letters and digits.
 *
 * @param editable The entry.
 *
 * @param text Text being inserted.
 *
 * @param length Length of the text.
 *
 * @param position Not used.
 *
 * @param user_data Not used.
 */
static void check_text_input_alnum (GtkEditable *editable, const char *text, int length, int *position G_GNUC_UNUSED, gpointer user_data G_GNUC_UNUSED) {
	for (int i = 0; i < length; i++) {
		if (!g_ascii_isalnum (text[i])) {
			g_signal_stop_emission_by_name (editable, "insert-text");
			return;
		}
	}
}

/**
 * @brief Choose a configuration and load it.
 *
 * @param window The main window.
 */
void gtkterm_config_dialog_load (GtkTermWindow *window) {
	select_config (window, _("Load configuration"), G_CALLBACK (on_load_ok_clicked));
}

/**
 * @brief Choose a configuration and delete it.
 *
 * @param window The main window.
 */
void gtkterm_config_dialog_delete (GtkTermWindow *window) {
	select_config (window, _("Delete configuration"), G_CALLBACK (on_delete_ok_clicked));
}

/**
 * @brief Ask for a name and save the active settings.
 *
 * @param window The main window.
 */
void gtkterm_config_dialog_save (GtkTermWindow *window) {
	g_autoptr (GtkBuilderScope) scope = gtk_builder_cscope_new ();
	g_autoptr (GtkBuilder) builder = gtk_builder_new ();

	gtk_builder_cscope_add_callback_symbols (GTK_BUILDER_CSCOPE (scope),
		"check_text_input_alnum", G_CALLBACK (check_text_input_alnum),
		"on_save_ok_clicked", G_CALLBACK (on_save_ok_clicked),
		"gtk_window_destroy", G_CALLBACK (gtk_window_destroy),
		NULL);
	gtk_builder_set_scope (builder, scope);
	gtk_builder_add_from_resource (builder, "/com/github/jeija/gtkterm/save_config_dialog.ui", NULL);

	GtkWindow *dialog = GTK_WINDOW (gtk_builder_get_object (builder, "save_config_window"));

	g_object_set_data (G_OBJECT (dialog), "gtkterm-window", window);
	gtk_window_set_transient_for (dialog, GTK_WINDOW (window));
	gtk_window_present (dialog);
}
