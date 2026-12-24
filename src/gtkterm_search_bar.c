/************************************************************************/
/* gtkterm_search_bar.c                                                 */
/* --------------------                                                 */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Search bar for the terminal contents                            */
/*      Written by Tomi Lähteenmäki - lihis@lihis.net                  */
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
#define PCRE2_CODE_UNIT_WIDTH 0
#include <pcre2.h>

#include "gtkterm_search_bar.h"

/**
 * @brief State of one search bar, attached to its widget.
 */
typedef struct {
	GtkWindow *parent;				/**< Window for the error messages		*/
	VteTerminal *terminal;			/**< The terminal to search				*/
	GtkSearchBar *bar;				/**< The search bar widget				*/
	GtkEditable *entry;				/**< The text to look for				*/
	GtkWidget *previous;			/**< Search backwards					*/
	GtkWidget *next;				/**< Search forwards					*/
	VteRegex *regex;				/**< Compiled text, NULL if changed		*/

} GtkTermSearch;

/**
 * @brief Find the state of the search bar a widget is in.
 *
 * @param widget The bar or a widget in it.
 *
 * @return The state.
 */
static GtkTermSearch *search_of (gpointer widget) {
	GtkWidget *bar = GTK_IS_SEARCH_BAR (widget) ? widget : gtk_widget_get_ancestor (widget, GTK_TYPE_SEARCH_BAR);

	return g_object_get_data (G_OBJECT (bar), "gtkterm-search");
}

/**
 * @brief Free the state of a search bar.
 *
 * @param data Data given when the callback was connected.
 */
static void search_free (gpointer data) {
	GtkTermSearch *search = data;

	g_clear_pointer (&search->regex, vte_regex_unref);
	g_free (search);
}

/**
 * @brief Run the search in one direction
 *
 * @param search The search state.
 *
 * @param backwards TRUE to search towards older data.
 */
static void search_find (GtkTermSearch *search, gboolean backwards) {
	if (search->regex == NULL) {
		/** The text is a regular expression */
		const char *pattern = gtk_editable_get_text (search->entry);
		g_autoptr (GError) error = NULL;

		if (*pattern == '\0')
			return;

		search->regex = vte_regex_new_for_search (pattern, -1, PCRE2_MULTILINE | PCRE2_CASELESS, &error);
		if (search->regex == NULL) {
			GtkAlertDialog *dialog = gtk_alert_dialog_new ("%s", error->message);

			gtk_alert_dialog_show (dialog, search->parent);
			g_object_unref (dialog);
			return;
		}

		vte_terminal_search_set_regex (search->terminal, search->regex, 0);
	}

	if (backwards)
		vte_terminal_search_find_previous (search->terminal);
	else
		vte_terminal_search_find_next (search->terminal);
}

/**
 * @brief Forget the pattern and update the buttons when the text changes.
 *
 * @param entry The entry.
 */
static void entry_changed_callback (GtkEditable *entry) {
	GtkTermSearch *search = search_of (entry);
	gboolean has_text = *gtk_editable_get_text (entry) != '\0';

	g_clear_pointer (&search->regex, vte_regex_unref);
	gtk_widget_set_sensitive (search->previous, has_text);
	gtk_widget_set_sensitive (search->next, has_text);
}

/**
 * @brief Search in the direction of the button.
 *
 * @param button The button.
 */
static void search_direction_cb (GtkButton *button) {
	GtkTermSearch *search = search_of (button);

	search_find (search, GTK_WIDGET (button) == search->previous);
}

/**
 * @brief Close the search bar.
 *
 * @param search The search state.
 */
static void search_hide (GtkTermSearch *search) {
	gtk_widget_set_visible (GTK_WIDGET (search->bar), FALSE);
	gtk_search_bar_set_search_mode (search->bar, FALSE);
	vte_terminal_search_set_regex (search->terminal, NULL, 0);
	g_clear_pointer (&search->regex, vte_regex_unref);
	gtk_widget_grab_focus (GTK_WIDGET (search->terminal));
}

/**
 * @brief Handle Escape and Enter in the search entry.
 *
 * @param controller The key controller.
 *
 * @param keyval The key.
 *
 * @param keycode Not used.
 *
 * @param state Modifiers held down.
 *
 * @param user_data Not used.
 *
 * @return TRUE if the key was handled.
 */
static gboolean entry_key_press_cb (GtkEventControllerKey *controller, guint keyval, guint keycode G_GNUC_UNUSED,
									GdkModifierType state, gpointer user_data G_GNUC_UNUSED) {
	GtkTermSearch *search = search_of (gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (controller)));

	if (keyval == GDK_KEY_Escape) {
		search_hide (search);
		return TRUE;
	}

	if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
		search_find (search, (state & GDK_SHIFT_MASK) != 0);
		return TRUE;
	}

	return FALSE;
}

/**
 * @brief Create the search bar of a terminal, hidden.
 *
 * @param parent The window the bar is shown in.
 *
 * @param terminal The terminal to search.
 *
 * @return The search bar widget.
 */
GtkWidget *gtkterm_search_bar_new (GtkWindow *parent, VteTerminal *terminal) {
	g_autoptr (GtkBuilderScope) scope = gtk_builder_cscope_new ();
	g_autoptr (GtkBuilder) builder = gtk_builder_new ();
	GtkTermSearch *search = g_new0 (GtkTermSearch, 1);

	gtk_builder_cscope_add_callback_symbols (GTK_BUILDER_CSCOPE (scope),
		"entry_changed_callback", G_CALLBACK (entry_changed_callback),
		"search_direction_cb", G_CALLBACK (search_direction_cb),
		"entry_key_press_cb", G_CALLBACK (entry_key_press_cb),
		NULL);
	gtk_builder_set_scope (builder, scope);
	gtk_builder_add_from_resource (builder, "/com/github/jeija/gtkterm/search_bar.ui", NULL);

	search->parent = parent;
	search->terminal = terminal;
	search->bar = GTK_SEARCH_BAR (gtk_builder_get_object (builder, "search_bar"));
	search->entry = GTK_EDITABLE (gtk_builder_get_object (builder, "search_entry"));
	search->previous = GTK_WIDGET (gtk_builder_get_object (builder, "search_prev_button"));
	search->next = GTK_WIDGET (gtk_builder_get_object (builder, "search_next_button"));

	vte_terminal_search_set_wrap_around (terminal, TRUE);
	gtk_search_bar_connect_entry (search->bar, search->entry);
	gtk_widget_set_visible (GTK_WIDGET (search->bar), FALSE);
	g_object_set_data_full (G_OBJECT (search->bar), "gtkterm-search", search, search_free);

	return GTK_WIDGET (g_object_ref (search->bar));
}

/**
 * @brief Show or hide the search bar.
 *
 * @param widget The search bar.
 */
void gtkterm_search_bar_toggle (GtkWidget *widget) {
	GtkTermSearch *search = search_of (widget);

	if (gtk_widget_get_visible (widget)) {
		search_hide (search);
		return;
	}

	gtk_widget_set_visible (widget, TRUE);
	gtk_search_bar_set_search_mode (search->bar, TRUE);
	gtk_widget_grab_focus (GTK_WIDGET (search->entry));
}
