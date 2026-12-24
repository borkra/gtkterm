/************************************************************************/
/* gtkterm_macros_dialog.c                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Editor for the keyboard macros                                  */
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

#include <glib/gi18n.h>

#include "macros.h"
#include "gtkterm_macros_dialog.h"

/**
 * @brief Widgets of one macro editor, attached to its window.
 */
typedef struct {
	GtkWindow *window;	/**< The window it belongs to */
	GtkListBox *list;	/**< Rows of the macros */
	GtkEventController *capture;	/**< Active while waiting for a shortcut	*/

} GtkTermMacrosDialog;

/**
 * @brief Find the state of the dialog a widget is in.
 *
 * @param widget A widget in the dialog.
 *
 * @return The state.
 */
static GtkTermMacrosDialog *dialog_of (gpointer widget) {
	return g_object_get_data (G_OBJECT (gtk_widget_get_root (GTK_WIDGET (widget))), "gtkterm-dialog");
}

/**
 * @brief Add a macro to the list.
 *
 * @param d The dialog.
 *
 * @param shortcut Name of the key.
 *
 * @param action Text to send.
 */
static void append_row (GtkTermMacrosDialog *d, const char *shortcut, const char *action) {
	g_autoptr (GtkBuilder) builder = gtk_builder_new_from_resource ("/com/github/jeija/gtkterm/macro_row.ui");
	GtkWidget *row = GTK_WIDGET (gtk_builder_get_object (builder, "macro_row"));

	gtk_label_set_text (GTK_LABEL (gtk_builder_get_object (builder, "macro_shortcut_label")), shortcut);
	gtk_editable_set_text (GTK_EDITABLE (gtk_builder_get_object (builder, "macro_action_entry")), action);
	gtk_list_box_append (d->list, row);
}

/**
 * @brief Add an empty macro and select it.
 *
 * @param button The button.
 *
 * @param user_data Not used.
 */
static void on_add_clicked (GtkButton *button, gpointer user_data G_GNUC_UNUSED) {
	GtkTermMacrosDialog *d = dialog_of (button);
	int n = 0;

	append_row (d, _("None"), "");
	while (gtk_list_box_get_row_at_index (d->list, n) != NULL)
		n++;
	gtk_list_box_select_row (d->list, gtk_list_box_get_row_at_index (d->list, n - 1));
}

/**
 * @brief Remove the selected macro.
 *
 * @param button The button.
 *
 * @param user_data Not used.
 */
static void on_delete_clicked (GtkButton *button, gpointer user_data G_GNUC_UNUSED) {
	GtkTermMacrosDialog *d = dialog_of (button);
	GtkListBoxRow *row = gtk_list_box_get_selected_row (d->list);

	if (row != NULL)
		gtk_list_box_remove (d->list, GTK_WIDGET (row));
}

/**
 * @brief Use the pressed key as shortcut of the selected macro.
 *
 * @param controller Not used.
 *
 * @param keyval The key.
 *
 * @param keycode Not used.
 *
 * @param state Modifiers held down.
 *
 * @param d The dialog.
 *
 * @return FALSE for a modifier, which is passed on.
 */
static gboolean key_capture_pressed (GtkEventControllerKey *controller G_GNUC_UNUSED, guint keyval, guint keycode G_GNUC_UNUSED,
									 GdkModifierType state, GtkTermMacrosDialog *d) {
	/** Wait for a key which is not a modifier */
	if ((keyval >= GDK_KEY_Shift_L && keyval <= GDK_KEY_Hyper_R) || keyval == GDK_KEY_Mode_switch ||
		keyval == GDK_KEY_ISO_Level3_Shift)
		return FALSE;

	GtkListBoxRow *row = gtk_list_box_get_selected_row (d->list);

	if (row != NULL) {
		GtkWidget *label = gtk_widget_get_first_child (gtk_list_box_row_get_child (row));
		g_autofree char *name = gtk_accelerator_name (gdk_keyval_to_lower (keyval),
													  state & gtk_accelerator_get_default_mod_mask ());

		gtk_label_set_text (GTK_LABEL (label), name);
	}

	gtk_widget_remove_controller (GTK_WIDGET (d->window), d->capture);
	d->capture = NULL;

	return TRUE;
}

/**
 * @brief Wait for the next key press.
 *
 * @param button The button.
 *
 * @param user_data Not used.
 */
static void on_capture_clicked (GtkButton *button, gpointer user_data G_GNUC_UNUSED) {
	GtkTermMacrosDialog *d = dialog_of (button);

	if (d->capture != NULL)
		return;

	d->capture = gtk_event_controller_key_new ();
	gtk_event_controller_set_propagation_phase (d->capture, GTK_PHASE_CAPTURE);
	g_signal_connect (d->capture, "key-pressed", G_CALLBACK (key_capture_pressed), d);
	gtk_widget_add_controller (GTK_WIDGET (d->window), d->capture);
}

/**
 * @brief Explain the format of the action field.
 *
 * @param button The button.
 *
 * @param user_data Not used.
 */
static void on_help_clicked (GtkButton *button, gpointer user_data G_GNUC_UNUSED) {
	GtkAlertDialog *dialog = gtk_alert_dialog_new ("%s",
		_("The \"action\" field of a macro is the data to be sent on the port. "
		  "Text can be entered, but also special chars, like \\n, \\t, \\r, etc. "
		  "You can also enter hexadecimal data preceded by a '\\x'. "
		  "Examples:\n"
		  "\t\"Hello\\n\" sends \"Hello\" followed by a Line Feed\n"
		  "\t\"Hello\\x0A\" does the same thing but the LF is entered in hexadecimal"));

	gtk_alert_dialog_show (dialog, dialog_of (button)->window);
	g_object_unref (dialog);
}

/**
 * @brief Make the macros of the list the active ones.
 *
 * @param button The button.
 *
 * @param user_data Not used.
 */
static void on_ok_clicked (GtkButton *button, gpointer user_data G_GNUC_UNUSED) {
	GtkTermMacrosDialog *d = dialog_of (button);
	g_autoptr (GArray) list = g_array_new (FALSE, FALSE, sizeof (macro_t));
	GtkListBoxRow *row;

	for (int i = 0; (row = gtk_list_box_get_row_at_index (d->list, i)) != NULL; i++) {
		GtkWidget *box = gtk_list_box_row_get_child (row);
		macro_t macro = {
			.shortcut = (char *)gtk_label_get_text (GTK_LABEL (gtk_widget_get_first_child (box))),
			.action = (char *)gtk_editable_get_text (GTK_EDITABLE (gtk_widget_get_last_child (box))),
		};

		if (*macro.shortcut != '\0' && !g_str_equal (macro.shortcut, _("None")))
			g_array_append_val (list, macro);
	}

	gtkterm_macros_set ((const macro_t *)list->data, list->len);
	gtk_window_close (d->window);
}

/**
 * @brief Close the window of the button.
 *
 * @param button The button.
 *
 * @param user_data Not used.
 */
static void on_cancel_clicked (GtkButton *button, gpointer user_data G_GNUC_UNUSED) {
	gtk_window_close (dialog_of (button)->window);
}

/**
 * @brief Allow the dialog to close.
 *
 * @param window Not used.
 *
 * @param user_data Not used.
 *
 * @return FALSE, so the window closes.
 */
static gboolean on_macros_close_request (GtkWindow *window G_GNUC_UNUSED, gpointer user_data G_GNUC_UNUSED) {
	return FALSE;
}

/**
 * @brief Show the macro editor.
 *
 * @param parent The window the editor belongs to.
 */
void gtkterm_macros_dialog_show (GtkWindow *parent) {
	static GtkWindow *open_dialog;	/**< Only one editor at a time */

	if (open_dialog != NULL) {
		gtk_window_present (open_dialog);
		return;
	}

	g_autoptr (GtkBuilderScope) scope = gtk_builder_cscope_new ();
	g_autoptr (GtkBuilder) builder = gtk_builder_new ();
	GtkTermMacrosDialog *d = g_new0 (GtkTermMacrosDialog, 1);

	gtk_builder_cscope_add_callback_symbols (GTK_BUILDER_CSCOPE (scope),
		"on_macros_close_request", G_CALLBACK (on_macros_close_request),
		"on_add_clicked", G_CALLBACK (on_add_clicked),
		"on_delete_clicked", G_CALLBACK (on_delete_clicked),
		"on_capture_clicked", G_CALLBACK (on_capture_clicked),
		"on_help_clicked", G_CALLBACK (on_help_clicked),
		"on_ok_clicked", G_CALLBACK (on_ok_clicked),
		"on_cancel_clicked", G_CALLBACK (on_cancel_clicked),
		NULL);
	gtk_builder_set_scope (builder, scope);
	gtk_builder_add_from_resource (builder, "/com/github/jeija/gtkterm/macros_dialog.ui", NULL);

	d->window = GTK_WINDOW (gtk_builder_get_object (builder, "macros_window"));
	d->list = GTK_LIST_BOX (gtk_builder_get_object (builder, "macros_listbox"));
	g_object_set_data_full (G_OBJECT (d->window), "gtkterm-dialog", d, g_free);

	for (int i = 0; i < macro_count (); i++)
		append_row (d, macros[i].shortcut, macros[i].action);

	open_dialog = d->window;
	g_object_add_weak_pointer (G_OBJECT (d->window), (gpointer *) &open_dialog);
	gtk_window_set_transient_for (d->window, parent);
	gtk_window_present (d->window);
}
