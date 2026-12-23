/************************************************************************/
/* gtkterm_config_compat.c                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Translate the key names used by gtk4-port and GTKTerm 1.x       */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
/*                                                                      */
/* This GtkTerm is free software: you can redistribute it and/or modify	*/ 
/* it under the terms of the GNU  General Public License as published  	*/
/* by the Free Software Foundation, either version 3 of the License,   	*/
/* or (at your option) any later version.							   	*/
/*																	   	*/
/* GtkTerm is distributed in the hope that it will be useful, but	   	*/
/* WITHOUT ANY WARRANTY; without even the implied warranty of 		   	*/
/* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. 			   	*/
/* See the GNU General Public License for more details.					*/
/*																		*/
/* You should have received a copy of the GNU General Public License 	*/
/* along with GtkTerm If not, see <https://www.gnu.org/licenses/>. 		*/
/*                                                                     	*/
/************************************************************************/

#include <stdbool.h>
#include <string.h>

#include "gtkterm_defaults.h"
#include "gtkterm_config_compat.h"

/** Keys which only changed their name, the values are identical */
static const struct {
	const char *old_key;
	const char *new_key;
} renamed_keys[] = {
	{ "speed",                 "baudrate" },
	{ "flow",                  "flow_control" },
	{ "wait_delay",            "term_wait_delay" },
	{ "wait_char",             "term_wait_char" },
	{ "echo",                  "term_echo" },
	{ "crlfauto",              "term_auto_lf" },
	{ "crlfauto",              "term_auto_cr" },
	{ "timestamp",             "term_show_timestamp" },
	{ "autoreconnect_enabled", "auto_reconnect" },
};

/** Keys an old section doesn't have, with the gtk4 default */
static const struct {
	const char *key;
	const char *value;
} added_keys[] = {
	{ "term_show_cursor", "true" },
	{ "term_view_mode",   "ASCII" },
	{ "term_hex_chars",   "16" },
	{ "term_index",       "false" },
};

/**
 * @brief Old files may hold colours as integers from 0 to 255
 *
 * @param key_file The loaded configuration.
 *
 * @param section The section to change.
 */
static void upgrade_colors (GKeyFile *key_file, const char *section) {
	static const char *const layers[] = { "foreground", "background" };
	static const char *const parts[] = { "red", "green", "blue", "alpha" };

	for (unsigned int i = 0; i < G_N_ELEMENTS (layers); i++) {
		for (unsigned int j = 0; j < G_N_ELEMENTS (parts); j++) {
			g_autofree char *key = g_strdup_printf ("term_%s_%s", layers[i], parts[j]);
			g_autofree char *value = g_key_file_get_string (key_file, section, key, NULL);

			/** A comma comes from a save under a locale with a decimal comma */
			if (value != NULL && strchr (value, ',') != NULL) {
				g_strdelimit (value, ",", '.');
				g_key_file_set_value (key_file, section, key, value);
			}

			if (value != NULL && strchr (value, '.') == NULL) {
				gint64 number = g_ascii_strtoll (value, NULL, 10);

				if (number > 1)
					g_key_file_set_double (key_file, section, key, MIN (number, 255) / 255.0);
			}
		}
	}
}

/**
 * @brief The font was stored in shell quotes, under another name
 *
 * @param key_file The loaded configuration.
 *
 * @param section The section to change.
 */
static void upgrade_font (GKeyFile *key_file, const char *section) {
	g_autofree char *value = g_key_file_get_string (key_file, section, "font", NULL);
	g_autofree char *font = value != NULL ? g_shell_unquote (value, NULL) : NULL;

	g_key_file_set_string (key_file, section, "term_font", font != NULL ? font : DEFAULT_FONT);
}

/**
 * @brief Split "shortcut::action" entries into the flat list of pairs
 *
 * @param key_file The loaded configuration.
 *
 * @param section The section to change.
 */
static void upgrade_macros (GKeyFile *key_file, const char *section) {
	g_auto (GStrv) entries = g_key_file_get_string_list (key_file, section, "macros", NULL, NULL);
	g_autoptr (GStrvBuilder) builder = g_strv_builder_new ();

	if (entries == NULL)
		return;

	for (char **entry = entries; *entry != NULL; entry++) {
		char *separator = strstr (*entry, "::");

		if (separator != NULL) {
			*separator = '\0';
			g_strv_builder_add (builder, *entry);
			g_strv_builder_add (builder, separator + 2);
		}
	}

	g_auto (GStrv) pairs = g_strv_builder_end (builder);
	g_key_file_set_string_list (key_file, section, "macros",
								(const char *const *) pairs, g_strv_length (pairs));
}

/**
 * @brief Add the gtk4 keys to a section written in the old format.
 *
 * The old keys are kept, so the file still works with GTKTerm 1.x. A section
 * is old if it has "speed" and no "baudrate", others are left alone.
 *
 * @param key_file The loaded configuration.
 *
 * @param section The section to upgrade.
 *
 * @return TRUE if the section was in the old format.
 */
gboolean gtkterm_config_compat_upgrade (GKeyFile *key_file, const char *section) {

	if (!g_key_file_has_key (key_file, section, "speed", NULL) ||
		g_key_file_has_key (key_file, section, "baudrate", NULL))
		return FALSE;

	for (unsigned int i = 0; i < G_N_ELEMENTS (renamed_keys); i++) {
		g_autofree char *value = g_key_file_get_value (key_file, section, renamed_keys[i].old_key, NULL);

		if (value != NULL)
			g_key_file_set_value (key_file, section, renamed_keys[i].new_key, value);
	}

	for (unsigned int i = 0; i < G_N_ELEMENTS (added_keys); i++) {
		if (!g_key_file_has_key (key_file, section, added_keys[i].key, NULL))
			g_key_file_set_value (key_file, section, added_keys[i].key, added_keys[i].value);
	}

	upgrade_font (key_file, section);
	upgrade_colors (key_file, section);
	upgrade_macros (key_file, section);

	return TRUE;
}
