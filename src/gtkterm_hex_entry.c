/************************************************************************/
/* gtkterm_hex_entry.c                                                  */
/* -------------------                                                  */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Entry line to send hexadecimal data                             */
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

#include "gtkterm_terminal.h"
#include "gtkterm_hex_entry.h"

/**
 * @brief State of the entry, attached to its widget.
 */
typedef struct {
	GtkTermWindow *window;	/**< The window it belongs to */
	GPtrArray *history;				/**< Sent lines, oldest first				*/
	guint position;					/**< Shown line, history->len for a new one	*/

} GtkTermHexEntry;

/**
 * @brief Free the state of a hex entry.
 *
 * @param data Data given when the callback was connected.
 */
static void hex_entry_free (gpointer data) {
	GtkTermHexEntry *h = data;

	g_ptr_array_unref (h->history);
	g_free (h);
}

/**
 * @brief The state of the box the entry is in
 *
 * @param entry The entry.
 *
 * @return The state.
 */
static GtkTermHexEntry *hex_entry_of (GtkWidget *entry) {
	return g_object_get_data (G_OBJECT (gtk_widget_get_parent (entry)), "gtkterm-hex");
}

/**
 * @brief Send the line, bytes are separated by spaces or semicolons
 *
 * @param entry The entry.
 *
 * @param user_data Not used.
 */
static void on_hex_activate (GtkEntry *entry, gpointer user_data G_GNUC_UNUSED) {
	GtkTermHexEntry *h = hex_entry_of (GTK_WIDGET (entry));
	const char *text = gtk_editable_get_text (GTK_EDITABLE (entry));
	g_auto (GStrv) tokens = g_strsplit_set (text, " ;", -1);
	g_autoptr (GByteArray) bytes = g_byte_array_new ();
	char message[128];

	for (char **token = tokens; *token != NULL; token++) {
		guint64 value;
		guint8 byte;

		if (**token == '\0')
			continue;

		if (!g_ascii_string_to_unsigned (*token, 16, 0, 0xFF, &value, NULL)) {
			gtkterm_window_show_status (h->window, _("Improper formatted hex input, 0 bytes sent!"));
			return;
		}

		byte = value;
		g_byte_array_append (bytes, &byte, 1);
	}

	gsize sent = 0;

	if (bytes->len > 0) {
		g_autofree char *line = g_strdup (text);

		sent = gtkterm_terminal_send (gtkterm_window_get_terminal (h->window), (const char *)bytes->data, bytes->len);

		/** A recalled line moves to the end of the history */
		if (h->position < h->history->len && g_str_equal (h->history->pdata[h->position], line))
			g_ptr_array_remove_index (h->history, h->position);
		g_ptr_array_add (h->history, g_steal_pointer (&line));
		h->position = h->history->len;
		gtk_editable_set_text (GTK_EDITABLE (entry), "");
	}

	g_snprintf (message, sizeof message, _("%u byte(s) sent!"), (unsigned int)sent);
	gtkterm_window_show_status (h->window, message);
}

/**
 * @brief Walk through the history with the arrow keys
 *
 * @param controller The key controller.
 *
 * @param keyval The key.
 *
 * @param keycode Not used.
 *
 * @param state Not used.
 *
 * @param user_data Not used.
 *
 * @return TRUE if the key was handled.
 */
static gboolean on_hex_key_pressed (GtkEventControllerKey *controller, guint keyval, guint keycode G_GNUC_UNUSED,
									GdkModifierType state G_GNUC_UNUSED, gpointer user_data G_GNUC_UNUSED) {
	GtkWidget *entry = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (controller));
	GtkTermHexEntry *h = hex_entry_of (entry);

	if (keyval == GDK_KEY_Up && h->position > 0)
		h->position--;
	else if (keyval == GDK_KEY_Down && h->position < h->history->len)
		h->position++;
	else
		return keyval == GDK_KEY_Up || keyval == GDK_KEY_Down;

	gtk_editable_set_text (GTK_EDITABLE (entry),
						   h->position < h->history->len ? h->history->pdata[h->position] : "");

	return TRUE;
}

/**
 * @brief Create the hexadecimal send line, hidden.
 *
 * @param window The window with the terminal to send to.
 *
 * @return The widget.
 */
GtkWidget *gtkterm_hex_entry_new (GtkTermWindow *window) {
	g_autoptr (GtkBuilderScope) scope = gtk_builder_cscope_new ();
	g_autoptr (GtkBuilder) builder = gtk_builder_new ();
	GtkTermHexEntry *h = g_new0 (GtkTermHexEntry, 1);

	gtk_builder_cscope_add_callback_symbols (GTK_BUILDER_CSCOPE (scope),
		"on_hex_activate", G_CALLBACK (on_hex_activate),
		"on_hex_key_pressed", G_CALLBACK (on_hex_key_pressed),
		NULL);
	gtk_builder_set_scope (builder, scope);
	gtk_builder_add_from_resource (builder, "/com/github/jeija/gtkterm/hex_entry.ui", NULL);

	GtkWidget *box = GTK_WIDGET (gtk_builder_get_object (builder, "hex_entry_box"));

	h->window = window;
	h->history = g_ptr_array_new_with_free_func (g_free);
	g_object_set_data_full (G_OBJECT (box), "gtkterm-hex", h, hex_entry_free);

	return GTK_WIDGET (g_object_ref (box));
}
