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
	GtkTermWindow *window;
	GPtrArray *history;				/**< Sent lines, oldest first				*/
	guint position;					/**< Shown line, history->len for a new one	*/

} HexEntry;

static void hex_entry_free (gpointer data) {
	HexEntry *h = data;

	g_ptr_array_unref (h->history);
	g_free (h);
}

/** @brief Send the line, bytes are separated by spaces or semicolons */
static void on_activate (GtkEntry *entry, HexEntry *h) {
	const char *text = gtk_editable_get_text (GTK_EDITABLE (entry));
	g_auto (GStrv) tokens = g_strsplit_set (text, " ;", -1);
	g_autoptr (GByteArray) bytes = g_byte_array_new ();
	g_autofree char *message = NULL;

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

	if (bytes->len > 0) {
		gtkterm_terminal_send (gtkterm_window_get_terminal (h->window), (const char *)bytes->data, bytes->len);
		g_ptr_array_add (h->history, g_strdup (text));
		h->position = h->history->len;
		gtk_editable_set_text (GTK_EDITABLE (entry), "");
	}

	message = g_strdup_printf (_("%u byte(s) sent!"), bytes->len);
	gtkterm_window_show_status (h->window, message);
}

/** @brief Walk through the history with the arrow keys */
static gboolean on_key_pressed (GtkEventControllerKey *controller, guint keyval, guint keycode,
								GdkModifierType state, HexEntry *h) {
	GtkWidget *entry = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (controller));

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
	GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 5);
	GtkWidget *entry = gtk_entry_new ();
	GtkEventController *keys = gtk_event_controller_key_new ();
	HexEntry *h = g_new0 (HexEntry, 1);

	h->window = window;
	h->history = g_ptr_array_new_with_free_func (g_free);
	g_object_set_data_full (G_OBJECT (box), "gtkterm-hex", h, hex_entry_free);

	gtk_box_append (GTK_BOX (box), gtk_label_new (_("Hexadecimal data to send (separator: ';' or space): ")));
	gtk_widget_set_hexpand (entry, TRUE);
	gtk_box_append (GTK_BOX (box), entry);

	g_signal_connect (entry, "activate", G_CALLBACK (on_activate), h);
	g_signal_connect (keys, "key-pressed", G_CALLBACK (on_key_pressed), h);
	gtk_widget_add_controller (entry, keys);

	gtk_widget_set_visible (box, FALSE);

	return box;
}
