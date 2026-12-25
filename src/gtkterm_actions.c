/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_actions.c                                                    */
/* -----------------                                                    */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Menu actions and keyboard shortcuts of the main window          */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
/************************************************************************/

#include <glib/gi18n.h>
#include <vte/vte.h>

#include "gtkterm_terminal.h"
#include "gtkterm_terminal_dialog.h"
#include "gtkterm_port_dialog.h"
#include "gtkterm_config_dialog.h"
#include "gtkterm_macros_dialog.h"
#include "gtkterm_file_transfer.h"
#include "gtkterm_actions.h"

/** The keyboard shortcuts of the menu */
static const struct {
	const char *action;
	const char *accel;
} accels[] = {
	{ "win.clear-screen",       "<Shift><Control>L" },
	{ "app.quit",               "<Shift><Control>Q" },
	{ "win.copy",               "<Shift><Control>C" },
	{ "win.paste",              "<Shift><Control>V" },
	{ "win.find",               "<Shift><Control>F" },
	{ "win.select-all",         "<Shift><Control>A" },
	{ "win.config-port",        "<Shift><Control>S" },
	{ "win.send-break",         "<Shift><Control>B" },
	{ "win.open-port",          "F5" },
	{ "win.close-port",         "F6" },
	{ "win.toggle-dtr",         "F7" },
	{ "win.toggle-rts",         "F8" },
	{ "win.shortcuts",          "<Control>question" },
};

/**
 * @brief Register or remove the keyboard shortcuts.
 *
 * Without shortcuts all keys reach the terminal.
 *
 * @param app The application.
 *
 * @param enabled TRUE to register the shortcuts.
 */
void gtkterm_actions_set_accels (GtkApplication *app, gboolean enabled) {
	for (guint i = 0; i < G_N_ELEMENTS (accels); i++) {
		const char *list[] = { enabled ? accels[i].accel : NULL, NULL };

		gtk_application_set_accels_for_action (app, accels[i].action, list);
	}
}

#define TERMINAL(window)	gtkterm_window_get_terminal (window)
#define CONFIG(window)		gtkterm_terminal_get_config (TERMINAL (window))
#define PORT(window)		gtkterm_terminal_get_serial_port (TERMINAL (window))

/** @brief Define an action callback, "window" is the GtkTermWindow */
#define ACTION(name) \
	static void name (GSimpleAction *action G_GNUC_UNUSED, GVariant *value G_GNUC_UNUSED, gpointer window G_GNUC_UNUSED)

ACTION (clear_screen)     { gtkterm_terminal_clear_screen (TERMINAL (window)); }
ACTION (clear_scrollback) { gtkterm_terminal_clear_scrollback (TERMINAL (window)); }
ACTION (send_binary)      { gtkterm_file_transfer_send (window, FALSE); }
ACTION (send_script)      { gtkterm_file_transfer_send (window, TRUE); }
ACTION (cancel_send)      { gtkterm_file_transfer_cancel (window); }
ACTION (save_raw)         { gtkterm_file_transfer_save (window, FALSE); }
ACTION (save_ascii)       { gtkterm_file_transfer_save (window, TRUE); }
ACTION (copy)             { vte_terminal_copy_clipboard_format (VTE_TERMINAL (TERMINAL (window)), VTE_FORMAT_TEXT); }
ACTION (paste)            { vte_terminal_paste_clipboard (VTE_TERMINAL (TERMINAL (window))); }
ACTION (select_all)       { vte_terminal_select_all (VTE_TERMINAL (TERMINAL (window))); }
ACTION (find)             { gtkterm_window_toggle_search (window); }
ACTION (log_to_file)      { gtkterm_file_transfer_log (window); }
ACTION (config_port)      { gtkterm_port_dialog_show (window, TERMINAL (window)); }
ACTION (config_terminal)  { gtkterm_terminal_dialog_show (window, TERMINAL (window)); }
ACTION (macro_editor)     { gtkterm_macros_dialog_show (window); }
ACTION (load_config)      { gtkterm_config_dialog_load (window); }
ACTION (save_config)      { gtkterm_config_dialog_save (window); }
ACTION (delete_config)    { gtkterm_config_dialog_delete (window); }
ACTION (open_port)        { gtkterm_serial_port_set_open (PORT (window), TRUE); }
ACTION (close_port)       { gtkterm_serial_port_set_open (PORT (window), FALSE); }
ACTION (toggle_dtr)       { gtkterm_serial_port_set_signals (PORT (window), 0); }
ACTION (toggle_rts)       { gtkterm_serial_port_set_signals (PORT (window), 1); }
ACTION (about)            { gtkterm_window_show_about (window); }

ACTION (send_break) {
	if (gtkterm_serial_port_send_break (PORT (window)))
		gtkterm_window_show_status (window, _("Break signal sent!"));
}

ACTION (log_pause) {
	GtkTermLog *log = gtkterm_terminal_get_log (TERMINAL (window));

	gtkterm_log_set_paused (log, !gtkterm_log_is_paused (log));
}

ACTION (log_stop) {
	gtkterm_log_stop (gtkterm_terminal_get_log (TERMINAL (window)));
	gtkterm_actions_update (window);
}

ACTION (log_clear) {
	g_autoptr (GError) error = NULL;

	if (!gtkterm_log_clear (gtkterm_terminal_get_log (TERMINAL (window)), &error))
		gtkterm_show_error (window, error->message);
	gtkterm_actions_update (window);
}

ACTION (shortcuts) {
	g_autoptr (GtkBuilder) builder = gtk_builder_new_from_resource ("/com/github/jeija/gtkterm/shortcuts_window.ui");
	GtkWindow *dialog = GTK_WINDOW (gtk_builder_get_object (builder, "shortcuts_window"));

	gtk_window_set_transient_for (dialog, window);
	gtk_window_present (dialog);
}

/** The state of the following actions changed, value is the new state */

ACTION (local_echo) {
	CONFIG (window)->echo = g_variant_get_boolean (value);
	g_simple_action_set_state (action, value);
}

ACTION (autoreconnect) {
	gtkterm_terminal_get_port_config (TERMINAL (window))->auto_reconnect = g_variant_get_boolean (value);
	g_simple_action_set_state (action, value);
}

ACTION (crlf_auto) {
	CONFIG (window)->auto_cr = CONFIG (window)->auto_lf = g_variant_get_boolean (value);
	g_simple_action_set_state (action, value);
}

ACTION (esc_clear_screen) {
	CONFIG (window)->esc_clear_screen = g_variant_get_boolean (value);
	g_simple_action_set_state (action, value);
}

/** @brief Choose between ^H and DEL for the Backspace key */
ACTION (backspace_ctrl_h) {
	CONFIG (window)->backspace_ctrl_h = g_variant_get_boolean (value);
	g_simple_action_set_state (action, value);
	gtkterm_terminal_update_backspace (gtkterm_window_get_terminal (window));
}

ACTION (timestamp) {
	CONFIG (window)->timestamp = g_variant_get_boolean (value);
	g_simple_action_set_state (action, value);
}

ACTION (disable_shortcuts) {
	CONFIG (window)->disable_shortcuts = g_variant_get_boolean (value);
	g_simple_action_set_state (action, value);
	gtkterm_actions_set_accels (gtk_window_get_application (window), !CONFIG (window)->disable_shortcuts);
	gtkterm_actions_update (window);
}

ACTION (view_mode) {
	CONFIG (window)->view_mode = g_str_equal (g_variant_get_string (value, NULL), "hex") ?
								 GTKTERM_TERMINAL_VIEW_HEX : GTKTERM_TERMINAL_VIEW_ASCII;
	gtkterm_terminal_redraw (TERMINAL (window));
	gtkterm_actions_update (window);
}

ACTION (hex_chars) {
	CONFIG (window)->hex_chars = g_ascii_strtoll (g_variant_get_string (value, NULL), NULL, 10);
	g_simple_action_set_state (action, value);
	gtkterm_terminal_redraw (TERMINAL (window));
}

ACTION (show_index) {
	CONFIG (window)->show_index = g_variant_get_boolean (value);
	g_simple_action_set_state (action, value);
	gtkterm_terminal_redraw (TERMINAL (window));
}

ACTION (send_hex) {
	gtkterm_window_show_hex_entry (window, g_variant_get_boolean (value));
	g_simple_action_set_state (action, value);
}

ACTION (dark) {
	GtkSettings *settings = gtk_settings_get_default ();

#if GTK_CHECK_VERSION (4, 20, 0)
	/** Switched off, the choice of the desktop applies again */
	if (g_variant_get_boolean (value))
		g_object_set (settings, "gtk-interface-color-scheme", GTK_INTERFACE_COLOR_SCHEME_DARK, NULL);
	else
		gtk_settings_reset_property (settings, "gtk-interface-color-scheme");
#else
	g_object_set (settings, "gtk-application-prefer-dark-theme", g_variant_get_boolean (value), NULL);
#endif
	g_simple_action_set_state (action, value);
}

static const GActionEntry entries[] = {
	{ "clear-screen", clear_screen },
	{ "clear-scrollback", clear_scrollback },
	{ "send-binary", send_binary },
	{ "send-script", send_script },
	{ "cancel-send", cancel_send },
	{ "save-raw", save_raw },
	{ "save-ascii", save_ascii },
	{ "copy", copy },
	{ "paste", paste },
	{ "select-all", select_all },
	{ "find", find },
	{ "log-to-file", log_to_file },
	{ "log-pause", log_pause },
	{ "log-stop", log_stop },
	{ "log-clear", log_clear },
	{ "config-port", config_port },
	{ "config-terminal", config_terminal },
	{ "macros", macro_editor },
	{ "load-config", load_config },
	{ "save-config", save_config },
	{ "delete-config", delete_config },
	{ "send-break", send_break },
	{ "open-port", open_port },
	{ "close-port", close_port },
	{ "toggle-dtr", toggle_dtr },
	{ "toggle-rts", toggle_rts },
	{ "shortcuts", shortcuts },
	{ "about", about },
	{ "local-echo", NULL, NULL, "false", local_echo },
	{ "autoreconnect", NULL, NULL, "false", autoreconnect },
	{ "crlf-auto", NULL, NULL, "false", crlf_auto },
	{ "esc-clear-screen", NULL, NULL, "false", esc_clear_screen },
	{ "backspace-ctrl-h", NULL, NULL, "false", backspace_ctrl_h },
	{ "timestamp", NULL, NULL, "false", timestamp },
	{ "disable-shortcuts", NULL, NULL, "false", disable_shortcuts },
	{ "view-mode", NULL, "s", "'ascii'", view_mode },
	{ "hex-chars", NULL, "s", "'16'", hex_chars },
	{ "show-index", NULL, NULL, "false", show_index },
	{ "send-hex", NULL, NULL, "false", send_hex },
	{ "dark", NULL, NULL, "false", dark },
};

/**
 * @brief Add the actions to the window, as "win.<name>".
 *
 * @param window The window.
 */
void gtkterm_actions_add (GtkTermWindow *window) {
	g_action_map_add_action_entries (G_ACTION_MAP (window), entries, G_N_ELEMENTS (entries), window);
	gtkterm_actions_set_sending (window, FALSE);
}

/**
 * @brief Disable what would disturb a file being sent, enable cancelling it.
 *
 * Closing the port stays possible, it ends the transfer.
 *
 * @param window The window.
 *
 * @param sending TRUE while a file is being sent.
 */
void gtkterm_actions_set_sending (GtkTermWindow *window, gboolean sending) {
	static const char *const blocked[] = { "send-binary", "send-script", "send-break", "config-port", "load-config" };

	for (gsize i = 0; i < G_N_ELEMENTS (blocked); i++)
		g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (window), blocked[i])), !sending);

	g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (window), "cancel-send")), sending);
}

/**
 * @brief Find an action of the window.
 *
 * @param window The window.
 *
 * @param name Name of the action.
 *
 * @return The action.
 */
static GSimpleAction *lookup (GtkTermWindow *window, const char *name) {
	return G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (window), name));
}

/**
 * @brief Set the state of a toggle action.
 *
 * @param window The window.
 *
 * @param name Name of the action.
 *
 * @param value The new state.
 */
static void set_boolean (GtkTermWindow *window, const char *name, gboolean value) {
	g_simple_action_set_state (lookup (window, name), g_variant_new_boolean (value));
}

/**
 * @brief Make the menu reflect the settings of the terminal.
 *
 * @param window The window.
 */
void gtkterm_actions_update (GtkTermWindow *window) {
	GtkTermTerminal *terminal = TERMINAL (window);

	if (terminal == NULL)
		return;

	term_config_t *conf = gtkterm_terminal_get_config (terminal);
	GtkTermLog *log = gtkterm_terminal_get_log (terminal);
	gboolean hex = conf->view_mode == GTKTERM_TERMINAL_VIEW_HEX;
	gboolean logging = gtkterm_log_is_open (log);
	char chars[16];
	g_snprintf (chars, sizeof chars, "%d", conf->hex_chars);

	set_boolean (window, "local-echo", conf->echo);
	set_boolean (window, "autoreconnect", gtkterm_terminal_get_port_config (terminal)->auto_reconnect);
	set_boolean (window, "crlf-auto", conf->auto_cr || conf->auto_lf);
	set_boolean (window, "esc-clear-screen", conf->esc_clear_screen);
	set_boolean (window, "backspace-ctrl-h", conf->backspace_ctrl_h);
	set_boolean (window, "timestamp", conf->timestamp);
	set_boolean (window, "disable-shortcuts", conf->disable_shortcuts);
	set_boolean (window, "show-index", conf->show_index);
	g_simple_action_set_state (lookup (window, "view-mode"), g_variant_new_string (hex ? "hex" : "ascii"));
	g_simple_action_set_state (lookup (window, "hex-chars"), g_variant_new_string (chars));

	g_simple_action_set_enabled (lookup (window, "macros"), !conf->disable_shortcuts);
	g_simple_action_set_enabled (lookup (window, "shortcuts"), !conf->disable_shortcuts);
	g_simple_action_set_enabled (lookup (window, "hex-chars"), hex);
	g_simple_action_set_enabled (lookup (window, "show-index"), hex);
	g_simple_action_set_enabled (lookup (window, "copy"), vte_terminal_get_has_selection (VTE_TERMINAL (terminal)));
	g_simple_action_set_enabled (lookup (window, "log-to-file"), !logging);
	g_simple_action_set_enabled (lookup (window, "log-pause"), logging);
	g_simple_action_set_enabled (lookup (window, "log-stop"), logging);
	g_simple_action_set_enabled (lookup (window, "log-clear"), logging);
}
