/************************************************************************/
/* gtkterm_port_dialog.c                                                */
/* ---------------------                                                */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Serial port settings dialog                                     */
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

#include <stdlib.h>
#include <glib/gi18n.h>

#include "gtkterm_baud.h"
#include "gtkterm_port_list.h"
#include "gtkterm_port_dialog.h"

/**
 * @brief Widgets of one dialog, attached to its window.
 */
typedef struct {
	GtkTermTerminal *terminal;		/**< The terminal we configure				*/
	GtkEditable *port_entry,	/**< Free text for the device */
		*baud_entry,	/**< Free text for the rate */
		*wait_entry;	/**< Character to wait for */
	GtkDropDown *port,	/**< Device of the port */
		*baud,	/**< Baud rate list */
		*parity,	/**< Parity list */
		*bits,	/**< Data bits list */
		*stopbits,	/**< Stop bits list */
		*flow;	/**< Flow control list */
	GtkSpinButton *delay,	/**< Delay at the end of a line */
		*rts_before,	/**< RS485 time before sending */
		*rts_after;	/**< RS485 time after sending */
	GtkCheckButton *wait_check;	/**< Wait for a character instead of a delay */
	GtkExpander *expander;	/**< Advanced settings */
	gboolean no_ports;				/**< The port list only has a placeholder	*/

} GtkTermPortDialog;

/** The flow control list of the dialog has RTS/CTS before Xon/Xoff */
static const unsigned int flow_order[] = { 0, 2, 1, 3 };

/**
 * @brief Find the state of the dialog a widget is in.
 *
 * @param widget A widget in the dialog.
 *
 * @return The state.
 */
static GtkTermPortDialog *dialog_of (gpointer widget) {
	return g_object_get_data (G_OBJECT (gtk_widget_get_root (GTK_WIDGET (widget))), "gtkterm-dialog");
}

/**
 * @brief The last item of the port and baud lists is a free text entry
 *
 * @param d The dialog.
 *
 * @param list The port or baud rate list.
 */
static void apply_custom_state (GtkTermPortDialog *d, GtkDropDown *list) {
	GtkEditable *entry = list == d->port ? d->port_entry : d->baud_entry;
	guint n = g_list_model_get_n_items (gtk_drop_down_get_model (list));
	gboolean custom = gtk_drop_down_get_selected (list) == n - 1;
	gboolean placeholder = list == d->port && d->no_ports && !custom;

	if (custom) {
		gtk_expander_set_expanded (d->expander, TRUE);
	} else if (!placeholder) {
		GtkStringObject *item = gtk_drop_down_get_selected_item (list);

		if (item != NULL)
			gtk_editable_set_text (entry, gtk_string_object_get_string (item));
	}

	gtk_editable_set_editable (entry, custom);
	gtk_widget_set_sensitive (GTK_WIDGET (entry), custom);
}

/**
 * @brief Update the free text entry when the selection changes.
 *
 * @param list The port or baud rate list.
 *
 * @param pspec Not used.
 *
 * @param user_data Not used.
 */
static void on_dd_changed (GtkDropDown *list, GParamSpec *pspec G_GNUC_UNUSED, gpointer user_data G_GNUC_UNUSED) {
	/** Also emitted while the dialog is being built */
	GtkTermPortDialog *d = gtk_widget_get_root (GTK_WIDGET (list)) != NULL ? dialog_of (list) : NULL;

	if (d != NULL)
		apply_custom_state (d, list);
}

/**
 * @brief Accept only digits.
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
static void check_baud_input (GtkEditable *editable, const char *text, int length, int *position G_GNUC_UNUSED, gpointer user_data G_GNUC_UNUSED) {
	for (int i = 0; i < length; i++) {
		if (!g_ascii_isdigit (text[i])) {
			g_signal_stop_emission_by_name (editable, "insert-text");
			return;
		}
	}
}

/**
 * @brief Use either a wait character or a delay.
 *
 * @param button The wait character check box.
 *
 * @param user_data Not used.
 */
static void wait_char_toggled (GtkCheckButton *button, gpointer user_data G_GNUC_UNUSED) {
	GtkTermPortDialog *d = gtk_widget_get_root (GTK_WIDGET (button)) != NULL ? dialog_of (button) : NULL;

	if (d == NULL)
		return;

	gboolean active = gtk_check_button_get_active (button);
	gtk_widget_set_sensitive (GTK_WIDGET (d->wait_entry), active);
	gtk_widget_set_sensitive (GTK_WIDGET (d->delay), !active);
}

/**
 * @brief Apply the port settings and reopen the port.
 *
 * @param button The button.
 *
 * @param user_data Not used.
 */
static void on_port_ok_clicked (GtkButton *button, gpointer user_data G_GNUC_UNUSED) {
	GtkTermPortDialog *d = dialog_of (button);
	port_config_t *port = gtkterm_terminal_get_port_config (d->terminal);
	term_config_t *term = gtkterm_terminal_get_config (d->terminal);
	port_config_t previous = *port;
	gboolean port_changed = g_strcmp0 (port->port, gtk_editable_get_text (d->port_entry)) != 0;
	int previous_delay = term->delay;
	int previous_char = term->char_queue;
	long baud = strtol (gtk_editable_get_text (d->baud_entry), NULL, 10);

	g_free (port->port);
	port->port = g_strdup (gtk_editable_get_text (d->port_entry));
	if (baud > 0)
		port->baudrate = baud;
	port->bits = gtk_drop_down_get_selected (d->bits) + 5;
	port->stopbits = gtk_drop_down_get_selected (d->stopbits) + 1;
	port->parity = gtk_drop_down_get_selected (d->parity) == 1 ? GTKTERM_SERIAL_PORT_PARITY_ODD :
				   gtk_drop_down_get_selected (d->parity) == 2 ? GTKTERM_SERIAL_PORT_PARITY_EVEN :
				   GTKTERM_SERIAL_PORT_PARITY_NONE;
	port->flow_control = flow_order[MIN (gtk_drop_down_get_selected (d->flow), 3)];
	port->rs485_rts_time_before_transmit = gtk_spin_button_get_value_as_int (d->rts_before);
	port->rs485_rts_time_after_transmit = gtk_spin_button_get_value_as_int (d->rts_after);

	term->delay = gtk_spin_button_get_value_as_int (d->delay);
	term->char_queue = -1;
	if (gtk_check_button_get_active (d->wait_check) && *gtk_editable_get_text (d->wait_entry) != '\0') {
		term->char_queue = *gtk_editable_get_text (d->wait_entry);
		term->delay = 0;
	}

	/**
	 * Opening toggles DTR, which resets some boards: only reopen for a change,
	 * or to retry a port which is not open.
	 */
	GtkTermSerialPort *serial = gtkterm_terminal_get_serial_port (d->terminal);

	if (gtkterm_serial_port_get_status (serial) != GTKTERM_SERIAL_PORT_CONNECTED ||
		port_changed ||
		previous.baudrate != port->baudrate || previous.bits != port->bits ||
		previous.stopbits != port->stopbits || previous.parity != port->parity ||
		previous.flow_control != port->flow_control ||
		previous.rs485_rts_time_before_transmit != port->rs485_rts_time_before_transmit ||
		previous.rs485_rts_time_after_transmit != port->rs485_rts_time_after_transmit ||
		previous_delay != term->delay || previous_char != term->char_queue)
		gtkterm_serial_port_reopen (serial);
	gtk_window_destroy (GTK_WINDOW (gtk_widget_get_root (GTK_WIDGET (button))));
}

/**
 * @brief Fill the port list and select the configured port
 *
 * @param d The dialog.
 *
 * @param current The configured port.
 */
static void setup_ports (GtkTermPortDialog *d, const char *current) {
	g_autoptr (GPtrArray) ports = gtkterm_port_list_find ();
	GtkStringList *model = gtk_string_list_new (NULL);
	guint selected = 0;
	gboolean found = FALSE;

	d->no_ports = ports->len == 0;

	for (guint i = 0; i < ports->len; i++) {
		gtk_string_list_append (model, ports->pdata[i]);
		if (g_strcmp0 (ports->pdata[i], current) == 0) {
			selected = i;
			found = TRUE;
		}
		g_free (ports->pdata[i]);
	}

	if (d->no_ports)
		gtk_string_list_append (model, _("(no serial ports found)"));
	gtk_string_list_append (model, _("Other..."));

	/** A port which exists but is not listed was typed in by the user */
	if (!found && current != NULL && g_file_test (current, G_FILE_TEST_EXISTS))
		selected = g_list_model_get_n_items (G_LIST_MODEL (model)) - 1;

	gtk_drop_down_set_model (d->port, G_LIST_MODEL (model));
	g_object_unref (model);
	gtk_drop_down_set_selected (d->port, selected);
	gtk_editable_set_text (d->port_entry, current != NULL ? current : "");
	apply_custom_state (d, d->port);
}

/**
 * @brief Fill the baud rate list and select the configured rate
 *
 * @param d The dialog.
 *
 * @param current The configured rate.
 */
static void setup_baudrates (GtkTermPortDialog *d, unsigned int current) {
	GtkStringList *model = gtk_string_list_new (NULL);
	int index = gtkterm_baudrate_find_index (current);
	char text[24];

	for (gsize i = 0; i < gtkterm_baudrate_count; i++) {
		g_snprintf (text, sizeof text, "%u", gtkterm_baudrate_list[i].baud);
		gtk_string_list_append (model, text);
	}
	gtk_string_list_append (model, _("Custom..."));

	gtk_drop_down_set_model (d->baud, G_LIST_MODEL (model));
	g_object_unref (model);
	gtk_drop_down_set_selected (d->baud, index >= 0 ? (guint)index : gtkterm_baudrate_count);
	g_snprintf (text, sizeof text, "%u", current);
	gtk_editable_set_text (d->baud_entry, text);
	apply_custom_state (d, d->baud);
}

/**
 * @brief Show the port settings of a terminal.
 *
 * @param parent The window the dialog belongs to.
 *
 * @param terminal The terminal to configure.
 */
void gtkterm_port_dialog_show (GtkWindow *parent, GtkTermTerminal *terminal) {
	g_autoptr (GtkBuilderScope) scope = gtk_builder_cscope_new ();
	g_autoptr (GtkBuilder) builder = gtk_builder_new ();
	port_config_t *port = gtkterm_terminal_get_port_config (terminal);
	term_config_t *term = gtkterm_terminal_get_config (terminal);
	GtkTermPortDialog *d = g_new0 (GtkTermPortDialog, 1);
	GtkWindow *window;

	gtk_builder_cscope_add_callback_symbols (GTK_BUILDER_CSCOPE (scope),
		"on_port_ok_clicked", G_CALLBACK (on_port_ok_clicked),
		"gtk_window_destroy", G_CALLBACK (gtk_window_destroy),
		"check_baud_input", G_CALLBACK (check_baud_input),
		"Grise_Degrise", G_CALLBACK (wait_char_toggled),
		"on_port_dd_changed", G_CALLBACK (on_dd_changed),
		"on_baud_dd_changed", G_CALLBACK (on_dd_changed),
		NULL);
	gtk_builder_set_scope (builder, scope);
	gtk_builder_add_from_resource (builder, "/com/github/jeija/gtkterm/port_config_dialog.ui", NULL);

#define WIDGET(name) ((gpointer)gtk_builder_get_object (builder, name))
	window = WIDGET ("port_config_window");
	d->terminal = terminal;
	d->expander = WIDGET ("port_expander");
	d->port = WIDGET ("port_port_dd");
	d->baud = WIDGET ("port_baud_dd");
	d->port_entry = WIDGET ("port_custom_port_entry");
	d->baud_entry = WIDGET ("port_custom_baud_entry");
	d->parity = WIDGET ("port_parity_dd");
	d->bits = WIDGET ("port_bits_dd");
	d->stopbits = WIDGET ("port_stopbits_dd");
	d->flow = WIDGET ("port_flow_dd");
	d->delay = WIDGET ("port_delay_spin");
	d->wait_check = WIDGET ("port_wait_char_check");
	d->wait_entry = WIDGET ("port_wait_char_entry");
	d->rts_before = WIDGET ("port_rts_before_spin");
	d->rts_after = WIDGET ("port_rts_after_spin");
#undef WIDGET
	g_object_set_data_full (G_OBJECT (window), "gtkterm-dialog", d, g_free);

	gtk_drop_down_set_selected (d->parity, port->parity == GTKTERM_SERIAL_PORT_PARITY_ODD ? 1 :
										   port->parity == GTKTERM_SERIAL_PORT_PARITY_EVEN ? 2 : 0);
	gtk_drop_down_set_selected (d->bits, CLAMP (port->bits, 5, 8) - 5);
	gtk_drop_down_set_selected (d->stopbits, port->stopbits == 2 ? 1 : 0);
	for (guint i = 0; i < G_N_ELEMENTS (flow_order); i++)
		if (flow_order[i] == port->flow_control)
			gtk_drop_down_set_selected (d->flow, i);
	gtk_spin_button_set_value (d->delay, term->delay);
	gtk_spin_button_set_value (d->rts_before, port->rs485_rts_time_before_transmit);
	gtk_spin_button_set_value (d->rts_after, port->rs485_rts_time_after_transmit);

	if (term->char_queue != -1 && term->char_queue != 0) {
		char text[2] = { term->char_queue, '\0' };

		gtk_editable_set_text (d->wait_entry, text);
		gtk_check_button_set_active (d->wait_check, TRUE);
	}
	wait_char_toggled (d->wait_check, NULL);

	setup_ports (d, port->port);
	setup_baudrates (d, port->baudrate);

	gtk_window_set_transient_for (window, parent);
	gtk_window_present (window);
}
