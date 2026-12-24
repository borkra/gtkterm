/************************************************************************/
/* macros.c                                                             */
/* --------                                                             */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Keyboard macros which send text to the port                     */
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
#include <gtk/gtk.h>

#include "macros.h"

macro_t *macros = NULL;

static int nr_of_macros = 0;

/**
 * @brief The number of active macros.
 *
 * @return The number of macros.
 */
int macro_count (void) {
	return nr_of_macros;
}

/**
 * @brief The bytes a macro sends.
 *
 * Handles the C escapes of g_strcompress() and \\xNN.
 *
 * @param action The text of the macro.
 *
 * @param length Returns the number of bytes, which may include zeros.
 *
 * @return The data, free with g_free().
 */
static char *expand_action (const char *action, gsize *length) {
	GString *out = g_string_new (NULL);
	const char *p = action;

	while (*p != '\0') {
		if (p[0] == '\\' && p[1] == 'x' && g_ascii_isxdigit (p[2])) {
			int value = g_ascii_xdigit_value (p[2]);

			p += 3;
			if (g_ascii_isxdigit (*p))
				value = value * 16 + g_ascii_xdigit_value (*p++);
			g_string_append_c (out, value);
		} else if (p[0] == '\\' && p[1] != '\0') {
			char escape[3] = { p[0], p[1], '\0' };
			g_autofree char *c = g_strcompress (escape);

			g_string_append (out, c);
			p += 2;
		} else {
			g_string_append_c (out, *p++);
		}
	}

	*length = out->len;

	return g_string_free (out, FALSE);
}

/**
 * @brief Replace the active macros.
 *
 * @param list The new macros, which are copied.
 *
 * @param count Number of macros in the list.
 */
void gtkterm_macros_set (const macro_t *list, int count) {
	macro_t *copy = g_new0 (macro_t, count);

	/** Copy first, the list may point into the active macros */
	for (int i = 0; i < count; i++) {
		copy[i].shortcut = g_strdup (list[i].shortcut);
		copy[i].action = g_strdup (list[i].action);
		/** Expand once here, not on every key press */
		copy[i].data = expand_action (copy[i].action, &copy[i].length);
	}

	for (int i = 0; i < nr_of_macros; i++) {
		g_free (macros[i].shortcut);
		g_free (macros[i].action);
		g_free (macros[i].data);
	}
	g_free (macros);

	macros = copy;
	nr_of_macros = count;
}

/**
 * @brief Read the macros of a configuration.
 *
 * Entries are "shortcut::action". A flat list of pairs, as GTKTerm 2.0 kept
 * it, is read too.
 *
 * @param key_file The configuration file.
 *
 * @param section The configuration.
 */
void gtkterm_macros_load (GKeyFile *key_file, const char *section) {
	g_auto (GStrv) entries = g_key_file_get_string_list (key_file, section, "macros", NULL, NULL);
	g_autoptr (GArray) list = g_array_new (FALSE, FALSE, sizeof (macro_t));

	/** GTKTerm 1.x did not escape, so "\x0A" is not valid for GKeyFile */
	if (entries == NULL) {
		g_autofree char *value = g_key_file_get_value (key_file, section, "macros", NULL);

		entries = value != NULL ? g_strsplit (value, ";", -1) : NULL;
	}

	for (char **entry = entries; entry != NULL && *entry != NULL; entry++) {
		char *separator = strstr (*entry, "::");
		macro_t macro = { .shortcut = *entry };

		if (separator != NULL) {
			*separator = '\0';
			macro.action = separator + 2;
		} else if (entry[0][0] != '\0' && entry[1] != NULL) {
			macro.action = *++entry;
		} else {
			continue;
		}
		g_array_append_val (list, macro);
	}

	gtkterm_macros_set ((const macro_t *)list->data, list->len);
}

/**
 * @brief Write the active macros to a configuration.
 *
 * @param key_file The configuration file.
 *
 * @param section The configuration.
 */
void gtkterm_macros_store (GKeyFile *key_file, const char *section) {
	g_autoptr (GStrvBuilder) builder = g_strv_builder_new ();

	for (int i = 0; i < nr_of_macros; i++) {
		g_autofree char *entry = g_strdup_printf ("%s::%s", macros[i].shortcut, macros[i].action);

		g_strv_builder_add (builder, entry);
	}

	g_auto (GStrv) entries = g_strv_builder_end (builder);
	g_key_file_set_string_list (key_file, section, "macros",
								(const char *const *)entries, g_strv_length (entries));
}

/**
 * @brief The macro bound to a key press.
 *
 * @return The macro or NULL.
 *
 * @param keyval The key.
 *
 * @param state Modifiers held down.
 */
const macro_t *gtkterm_macros_find (guint keyval, GdkModifierType state) {
	state &= gtk_accelerator_get_default_mod_mask ();

	for (int i = 0; i < nr_of_macros; i++) {
		guint key = 0;
		GdkModifierType mods = 0;

		if (gtk_accelerator_parse (macros[i].shortcut, &key, &mods) && key == gdk_keyval_to_lower (keyval) && mods == state)
			return &macros[i];
	}

	return NULL;
}
