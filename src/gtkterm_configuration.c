/************************************************************************/
/* gtkterm_configuration.c                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Load and save the settings in the configuration file            */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Port to Gtk4, settings described by one table           */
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
#include <glib/gprintf.h>
#include <glib/gstdio.h>

#include "config.h"
#include "gtkterm_defaults.h"
#include "gtkterm_serial_port.h"
#include "gtkterm_terminal.h"
#include "gtkterm_configuration.h"
#include "macros.h"

/** @brief How a setting is stored in memory */
typedef enum { BOOLEAN, INTEGER, LONG, CHARACTER, NAMED, STRING, FONT, COLOR } SettingType;

/** @brief Description of one setting */
typedef struct {
	const char *key;			/**< Name in the file and long option			*/
	const char *old_key;		/**< Name used by GTKTerm 1.x, or NULL			*/
	char option;				/**< Short command line option, or 0			*/
	gboolean is_port;			/**< Part of port_config_t, else term_config_t	*/
	SettingType type;			/**< Type of the field							*/
	size_t offset;				/**< Position of the field in its structure		*/
	const char *fallback;		/**< Used if missing or invalid, may be NULL	*/
	const char *const *names;	/**< Texts of a NAMED field, in enum order		*/
	long min, max;				/**< Range of a number							*/
} Setting;

static const char *const parity_names[] = { "none", "even", "odd", NULL };
static const char *const flow_names[] = { "none", "xon", "rts", "rs485", NULL };
static const char *const view_names[] = { "ASCII", "HEX", NULL };

#define PORT(field, type) TRUE, type, G_STRUCT_OFFSET (port_config_t, field)
#define TERM(field, type) FALSE, type, G_STRUCT_OFFSET (term_config_t, field)
#define COLOUR(layer, part, value) { "term_" #layer "_" #part, NULL, 0, TERM (layer##_color.part, COLOR), value }

static const Setting settings[] = {
	{ "port",					NULL,			'p', PORT (port, STRING), DEFAULT_PORT },
	{ "baudrate",				"speed",		's', PORT (baudrate, LONG), G_STRINGIFY (DEFAULT_BAUDRATE), NULL, 1, G_MAXINT },
	{ "bits",					NULL,			'b', PORT (bits, INTEGER), G_STRINGIFY (DEFAULT_BITS), NULL, 5, 8 },
	{ "stopbits",				NULL,			't', PORT (stopbits, INTEGER), G_STRINGIFY (DEFAULT_STOPBITS), NULL, 1, 2 },
	{ "parity",					NULL,			'a', PORT (parity, NAMED), DEFAULT_PARITY, parity_names },
	{ "flow_control",			"flow",			'w', PORT (flow_control, NAMED), DEFAULT_FLOW, flow_names },
	{ "rs485_rts_time_before_tx", NULL,			'x', PORT (rs485_rts_time_before_transmit, INTEGER), G_STRINGIFY (DEFAULT_DELAY_RS485), NULL, 0, 500 },
	{ "rs485_rts_time_after_tx",  NULL,			'y', PORT (rs485_rts_time_after_transmit, INTEGER), G_STRINGIFY (DEFAULT_DELAY_RS485), NULL, 0, 500 },
	{ "disable_port_lock",		NULL,			'l', PORT (disable_port_lock, BOOLEAN), "false" },
	{ "auto_reconnect",			"autoreconnect_enabled", 0, PORT (auto_reconnect, BOOLEAN), "false" },
	{ "term_wait_delay",		"wait_delay",	'd', TERM (delay, INTEGER), G_STRINGIFY (DEFAULT_DELAY), NULL, 0, 500 },
	{ "term_wait_char",			"wait_char",	'r', TERM (char_queue, CHARACTER), G_STRINGIFY (DEFAULT_CHAR), NULL, -128, 255 },
	{ "term_raw_filename",		NULL,			'f', TERM (default_file, STRING), NULL },
	{ "term_echo",				"echo",			'e', TERM (echo, BOOLEAN), G_STRINGIFY (DEFAULT_ECHO) },
	{ "term_auto_lf",			"crlfauto",		'G', TERM (auto_lf, BOOLEAN), "false" },
	{ "term_auto_cr",			"crlfauto",		'g', TERM (auto_cr, BOOLEAN), "false" },
	{ "term_show_timestamp",	"timestamp",	0,	 TERM (timestamp, BOOLEAN), "false" },
	{ "esc_clear_screen",		NULL,			0,	 TERM (esc_clear_screen, BOOLEAN), "false" },
	{ "backspace_ctrl_h",		NULL,			0,	 TERM (backspace_ctrl_h, BOOLEAN), "false" },
	{ "disable_shortcuts",		NULL,			0,	 TERM (disable_shortcuts, BOOLEAN), "false" },
	{ "term_font",				"font",			0,	 TERM (font, FONT), DEFAULT_FONT },
	{ "term_block_cursor",		NULL,			0,	 TERM (block_cursor, BOOLEAN), "true" },
	{ "term_show_cursor",		NULL,			0,	 TERM (show_cursor, BOOLEAN), "true" },
	{ "term_rows",				NULL,			'o', TERM (rows, INTEGER), "80", NULL, 1, G_MAXINT },
	{ "term_columns",			NULL,			'C', TERM (columns, INTEGER), "25", NULL, 1, G_MAXINT },
	{ "term_scrollback",		NULL,			0,	 TERM (scrollback, INTEGER), G_STRINGIFY (DEFAULT_SCROLLBACK), NULL, 0, G_MAXINT },
	{ "term_visual_bell",		NULL,			0,	 TERM (visual_bell, BOOLEAN), G_STRINGIFY (DEFAULT_VISUAL_BELL) },
	{ "term_index",				NULL,			0,	 TERM (show_index, INTEGER), "false", NULL, 0, 1 },
	{ "term_view_mode",			NULL,			0,	 TERM (view_mode, NAMED), "ASCII", view_names },
	{ "term_hex_chars",			NULL,			0,	 TERM (hex_chars, INTEGER), "16", NULL, 1, 32 },
	COLOUR (foreground, red, "0.66"),
	COLOUR (foreground, green, "0.66"),
	COLOUR (foreground, blue, "0.66"),
	COLOUR (foreground, alpha, "1"),
	COLOUR (background, red, "0"),
	COLOUR (background, green, "0"),
	COLOUR (background, blue, "0"),
	COLOUR (background, alpha, "1"),
	{ "window_width",			NULL,			0,	 TERM (window_width, INTEGER), "0", NULL, 0, G_MAXINT },
	{ "window_height",			NULL,			0,	 TERM (window_height, INTEGER), "0", NULL, 0, G_MAXINT },
};

/** @brief Long options of GTKTerm 1.x which differ from the key */
static const struct {
	const char *name;
	char option;
} aliases[] = {
	{ "speed", 's' }, { "flow", 'w' }, { "delay", 'd' }, { "char", 'r' }, { "file", 'f' }, { "echo", 'e' },
	{ "disable-port-lock", 'l' }, { "rts_time_before", 'x' }, { "rts_time_after", 'y' },
};

/** @brief The configuration file and its contents */
struct _GtkTermConfiguration {
	GObject parent_instance;

	GKeyFile *key_file;		/**< Contents of the file, NULL before it is opened		*/
	char *path;				/**< The configuration file								*/
	gboolean unreadable;	/**< The file could not be read, do not overwrite it	*/
	char *message;			/**< What happened when the file was opened, or NULL	*/
};

G_DEFINE_TYPE (GtkTermConfiguration, gtkterm_configuration, G_TYPE_OBJECT)

/** @brief Read true or false, also as written by GTKTerm 1.x */
static gboolean parse_boolean (const char *text, int *value) {
	static const char *const words[] = { "false", "true", "0", "1", "no", "yes", "off", "on" };

	for (unsigned int i = 0; i < G_N_ELEMENTS (words); i++) {
		if (g_ascii_strcasecmp (text, words[i]) == 0) {
			*value = i % 2;
			return TRUE;
		}
	}

	return FALSE;
}

/** @brief Remove the quotes GTKTerm 1.x put around some values, free with g_free() */
static char *unquote (const char *text) {
	size_t length = strlen (text);

	if (length >= 2 && (*text == '"' || *text == '\'') && text[length - 1] == *text)
		return g_strndup (text + 1, length - 2);

	return g_strdup (text);
}

/**
 * @brief Convert the text of a setting into its field.
 *
 * @param setting The setting.
 *
 * @param text Its text.
 *
 * @param config The port_config_t or term_config_t to write into.
 *
 * @return FALSE if the text is not valid, the field is then unchanged.
 */
static gboolean parse_setting (const Setting *setting, const char *text, void *config) {
	void *field = G_STRUCT_MEMBER_P (config, setting->offset);
	char *end;
	gint64 number = g_ascii_strtoll (text, &end, 10);
	gboolean is_number = end != text && *end == '\0';
	int flag;

	switch (setting->type) {
		case STRING:
			g_free (*(char **)field);
			*(char **)field = unquote (text);
			return TRUE;

		case FONT: {
			g_autofree char *name = unquote (text);

			g_clear_pointer ((PangoFontDescription **)field, pango_font_description_free);
			*(PangoFontDescription **)field = pango_font_description_from_string (name);
			return TRUE;
		}

		case BOOLEAN:
			if (!parse_boolean (text, &flag))
				return FALSE;
			*(bool *)field = flag;
			return TRUE;

		case NAMED:
			for (int i = 0; setting->names[i] != NULL; i++) {
				if (g_ascii_strcasecmp (text, setting->names[i]) == 0) {
					*(int *)field = i;
					return TRUE;
				}
			}
			return FALSE;

		case COLOR: {
			char point[32];

			g_strlcpy (point, text, sizeof point);
			g_strdelimit (point, ",", '.');
			double value = g_ascii_strtod (point, &end);

			if (end == point)
				return FALSE;

			/** Old files may hold integers from 0 to 255 */
			if (strchr (point, '.') == NULL && value > 1)
				value /= 255;
			*(float *)field = CLAMP (value, 0, 1);
			return TRUE;
		}

		default:
			/** term_index is a number in memory but a boolean in the file */
			if (!is_number && parse_boolean (text, &flag)) {
				number = flag;
				is_number = TRUE;
			}
			if (!is_number || number < setting->min || number > setting->max)
				return FALSE;

			if (setting->type == LONG)
				*(long *)field = number;
			else if (setting->type == CHARACTER)
				*(char *)field = number;
			else
				*(int *)field = number;
			return TRUE;
	}
}

/** @brief The text to store for a setting, NULL if there is none. Free with g_free() */
static char *format_setting (const Setting *setting, const void *config) {
	const void *field = G_STRUCT_MEMBER_P (config, setting->offset);
	char buffer[G_ASCII_DTOSTR_BUF_SIZE];

	switch (setting->type) {
		case STRING:
			return g_strdup (*(char *const *)field);
		case FONT:
			return pango_font_description_to_string (*(PangoFontDescription *const *)field);
		case BOOLEAN:
			return g_strdup (*(const bool *)field ? "true" : "false");
		case NAMED:
			return g_strdup (setting->names[*(const int *)field]);
		case COLOR:
			/** A decimal point whatever the locale */
			return g_strdup (g_ascii_formatd (buffer, sizeof buffer, "%.4f", *(const float *)field));
		case LONG:
			return g_strdup_printf ("%ld", *(const long *)field);
		case CHARACTER:
			return g_strdup_printf ("%d", *(const char *)field);
		default:
			if (setting->min == 0 && setting->max == 1)
				return g_strdup (*(const int *)field ? "true" : "false");
			return g_strdup_printf ("%d", *(const int *)field);
	}
}

/**
 * @brief The stored text of a setting, under its old or new name.
 *
 * Saving removes the old names, so where one exists an older GTKTerm wrote it
 * after our last save and it is the current value.
 */
static char *stored_text (GtkTermConfiguration *self, const char *section, const Setting *setting) {
	char *text = NULL;

	if (setting->old_key != NULL)
		text = g_key_file_get_string (self->key_file, section, setting->old_key, NULL);

	if (text == NULL)
		text = g_key_file_get_string (self->key_file, section, setting->key, NULL);

	return text;
}

/**
 * @brief Move an old name to the new ones, one old name may stand for several.
 *
 * @param self The configuration.
 *
 * @param section Name of the configuration.
 *
 * @param old_key The old name.
 */
static void rename_old_key (GtkTermConfiguration *self, const char *section, const char *old_key) {
	g_autofree char *text = g_key_file_get_string (self->key_file, section, old_key, NULL);

	if (text == NULL)
		return;

	for (unsigned int i = 0; i < G_N_ELEMENTS (settings); i++) {
		if (g_strcmp0 (settings[i].old_key, old_key) == 0)
			g_key_file_set_string (self->key_file, section, settings[i].key, text);
	}

	g_key_file_remove_key (self->key_file, section, old_key, NULL);
}

/**
 * @brief GTKTerm 1.x wrote one "macros" line per macro, GKeyFile keeps only one.
 *
 * @param contents The file as read.
 *
 * @return The file with the macro lines of each section joined, free with g_free().
 */
static char *join_macro_lines (const char *contents) {
	g_auto (GStrv) lines = g_strsplit (contents, "\n", -1);
	g_autoptr (GString) out = g_string_new (NULL);
	g_autoptr (GString) macros = g_string_new (NULL);

	for (int i = 0; lines[i] != NULL; i++) {
		char *separator = strchr (lines[i], '=');
		g_autofree char *key = separator != NULL ? g_strstrip (g_strndup (lines[i], separator - lines[i])) : NULL;

		if (g_strcmp0 (key, "macros") == 0) {
			g_autofree char *value = g_strstrip (g_strdup (separator + 1));

			if (strstr (value, "::") != NULL && !g_str_has_suffix (value, ";")) {
				/** A 1.x line: quoted maybe, and nothing escaped */
				g_autofree char *entry = unquote (value);

				for (const char *c = entry; *c != '\0'; c++) {
					if (*c == '\\' || *c == ';')
						g_string_append_c (macros, '\\');
					g_string_append_c (macros, *c);
				}
				g_string_append_c (macros, ';');
			} else {
				g_string_append (macros, value);
			}
			continue;
		}

		/** Write the collected macros before the next section and at the end */
		if (macros->len > 0 && (lines[i][0] == '[' || lines[i + 1] == NULL)) {
			g_string_append_printf (out, "macros=%s\n", macros->str);
			g_string_truncate (macros, 0);
		}
		g_string_append_printf (out, "%s\n", lines[i]);
	}

	if (macros->len > 0)
		g_string_append_printf (out, "macros=%s\n", macros->str);

	return g_string_free (g_steal_pointer (&out), FALSE);
}

/** @brief Write the file, unless reading it failed */
static gboolean write_file (GtkTermConfiguration *self, GError **error) {
	if (self->unreadable) {
		g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED,
					 _("%s could not be read and is left as it is"), self->path);
		return FALSE;
	}

	g_mkdir_with_parents (g_get_user_config_dir (), 0700);

	return g_key_file_save_to_file (self->key_file, self->path, error);
}

/**
 * @brief Read the configuration file, creating it if there is none.
 *
 * Does nothing if the file is open already.
 *
 * @param self The configuration.
 *
 * @return A message for the user, free with g_free(), or NULL.
 */
char *gtkterm_configuration_open (GtkTermConfiguration *self) {
	g_autofree char *old_path = g_build_filename (g_get_home_dir (), CONFIGURATION_FILENAME, NULL);
	g_autofree char *contents = NULL;
	g_autoptr (GError) error = NULL;

	if (self->key_file != NULL)
		return g_strdup (self->message);

	self->key_file = g_key_file_new ();
	self->path = g_build_filename (g_get_user_config_dir (), CONFIGURATION_FILENAME, NULL);

	if (!g_file_test (self->path, G_FILE_TEST_EXISTS) && g_file_test (old_path, G_FILE_TEST_EXISTS)) {
		/** The directory may not exist yet, and the move needs it */
		g_mkdir_with_parents (g_get_user_config_dir (), 0700);
		g_rename (old_path, self->path);
	}

	if (!g_file_test (self->path, G_FILE_TEST_EXISTS)) {
		port_config_t port_values = { 0 };
		term_config_t term_values = { 0 };
		port_config_t *port = &port_values;
		term_config_t *term = &term_values;

		gtkterm_configuration_load (self, DEFAULT_SECTION, port, term);
		gboolean saved = gtkterm_configuration_save (self, DEFAULT_SECTION, port, term, &error);
		g_free (port->port);
		pango_font_description_free (term->font);

		self->message = g_strdup (saved ? _("Configuration file with [default] configuration has been created and saved")
										: error->message);
	} else {
		if (g_file_get_contents (self->path, &contents, NULL, &error)) {
			g_autofree char *joined = join_macro_lines (contents);

			g_key_file_load_from_data (self->key_file, joined, -1, G_KEY_FILE_KEEP_COMMENTS, &error);
		}

		if (error != NULL) {
			self->unreadable = TRUE;
			self->message = g_strdup_printf (_("Failed to load configuration file: %s\n%s"), self->path, error->message);
			g_warning ("%s", self->message);
		}
	}

	return g_strdup (self->message);
}

/**
 * @brief Fill both structures from a configuration.
 *
 * Settings which are missing or invalid get their default, so this works also
 * for an unknown section.
 *
 * @param self The configuration.
 *
 * @param section Name of the configuration.
 *
 * @param port Zeroed or previously loaded port settings.
 *
 * @param term Zeroed or previously loaded terminal settings.
 */
void gtkterm_configuration_load (GtkTermConfiguration *self, const char *section,
								 port_config_t *port, term_config_t *term) {
	g_free (gtkterm_configuration_open (self));

	for (unsigned int i = 0; i < G_N_ELEMENTS (settings); i++) {
		const Setting *setting = &settings[i];
		void *config = setting->is_port ? (void *)port : (void *)term;
		g_autofree char *text = stored_text (self, section, setting);

		if (text != NULL && parse_setting (setting, text, config))
			continue;

		if (setting->fallback != NULL)
			parse_setting (setting, setting->fallback, config);
		else
			g_clear_pointer ((char **)G_STRUCT_MEMBER_P (config, setting->offset), g_free);
	}
}

/**
 * @brief Save the settings and the active macros as a configuration.
 *
 * @param self The configuration.
 *
 * @param section Name of the configuration.
 *
 * @param port The port settings.
 *
 * @param term The terminal settings.
 *
 * @param error Return location, or NULL.
 *
 * @return FALSE if the file cannot be written.
 */
gboolean gtkterm_configuration_save (GtkTermConfiguration *self, const char *section,
									 const port_config_t *port, const term_config_t *term, GError **error) {
	g_free (gtkterm_configuration_open (self));

	for (unsigned int i = 0; i < G_N_ELEMENTS (settings); i++) {
		const Setting *setting = &settings[i];
		g_autofree char *text = format_setting (setting, setting->is_port ? (const void *)port : (const void *)term);

		if (text != NULL)
			g_key_file_set_string (self->key_file, section, setting->key, text);
	}

	for (unsigned int i = 0; i < G_N_ELEMENTS (settings); i++) {
		if (settings[i].old_key != NULL)
			g_key_file_remove_key (self->key_file, section, settings[i].old_key, NULL);
	}

	gtkterm_macros_store (self->key_file, section);

	return write_file (self, error);
}

/**
 * @brief Change one setting in memory, as given on the command line.
 *
 * @param self The configuration.
 *
 * @param section Name of the configuration.
 *
 * @param name The option: "-x", or "--" and the key or a GTKTerm 1.x name.
 *
 * @param value Its value, NULL for a switch.
 */
void gtkterm_configuration_set (GtkTermConfiguration *self, const char *section,
								const char *name, const char *value) {
	const char *key = name + strspn (name, "-");
	char option = key[1] == '\0' ? key[0] : 0;

	/** -L is the switch, -l takes on or off */
	if (option == 'L')
		option = 'l';

	for (unsigned int i = 0; i < G_N_ELEMENTS (aliases); i++) {
		if (strcmp (key, aliases[i].name) == 0)
			option = aliases[i].option;
	}

	g_free (gtkterm_configuration_open (self));

	for (unsigned int i = 0; i < G_N_ELEMENTS (settings); i++) {
		const Setting *setting = &settings[i];

		if (strcmp (key, setting->key) != 0 && (option == 0 || option != setting->option))
			continue;

		char character[8];

		if (value == NULL)
			value = "true";
		else if (setting->type == CHARACTER) {
			g_snprintf (character, sizeof character, "%d", *value != '\0' ? (unsigned char)*value : DEFAULT_CHAR);
			value = character;
		}

		if (setting->old_key != NULL)
			rename_old_key (self, section, setting->old_key);

		g_key_file_set_string (self->key_file, section, setting->key, value);
		return;
	}
}

/**
 * @brief Print a configuration on the console.
 *
 * @param self The configuration.
 *
 * @param section Name of the configuration.
 */
void gtkterm_configuration_print (GtkTermConfiguration *self, const char *section) {
	port_config_t port_values = { 0 };
	term_config_t term_values = { 0 };
	port_config_t *port = &port_values;
	term_config_t *term = &term_values;

	if (!gtkterm_configuration_has_section (self, section))
		g_printf (_("No [%s] section in configuration file, these are the defaults.\n"), section);

	gtkterm_configuration_load (self, section, port, term);
	g_printf (_("Configuration [%s]\n\n"), section);

	for (unsigned int i = 0; i < G_N_ELEMENTS (settings); i++) {
		const Setting *setting = &settings[i];
		g_autofree char *text = format_setting (setting, setting->is_port ? (void *)port : (void *)term);

		g_printf ("%-24s : %s\n", setting->key, text != NULL ? text : "-");
	}

	gtkterm_configuration_load_macros (self, section);
	g_printf (_("\nMacros:\n"));
	for (int i = 0; i < macro_count (); i++)
		g_printf ("[%2d] %-8s  %s\n", i, macros[i].shortcut, macros[i].action);

	g_free (port->port);
	g_free (term->default_file);
	pango_font_description_free (term->font);
}

/**
 * @brief Names of the stored configurations.
 *
 * @param self The configuration.
 *
 * @return The names, free with g_strfreev().
 */
char **gtkterm_configuration_get_sections (GtkTermConfiguration *self) {
	g_free (gtkterm_configuration_open (self));

	return g_key_file_get_groups (self->key_file, NULL);
}

/**
 * @brief Check if a configuration with this name is stored.
 *
 * @param self The configuration.
 *
 * @param section Name of the configuration.
 *
 * @return TRUE if it exists.
 */
gboolean gtkterm_configuration_has_section (GtkTermConfiguration *self, const char *section) {
	g_free (gtkterm_configuration_open (self));

	return g_key_file_has_group (self->key_file, section);
}

/**
 * @brief Remove a configuration and write the file.
 *
 * @param self The configuration.
 *
 * @param section Name of the configuration.
 *
 * @param error Return location, or NULL.
 *
 * @return FALSE if it does not exist or the file cannot be written.
 */
gboolean gtkterm_configuration_delete_section (GtkTermConfiguration *self, const char *section, GError **error) {
	g_free (gtkterm_configuration_open (self));

	if (!g_key_file_remove_group (self->key_file, section, error))
		return FALSE;

	/** [default] is reset rather than removed, missing settings have their defaults */
	if (strcmp (section, DEFAULT_SECTION) == 0)
		g_key_file_set_string (self->key_file, section, "port", DEFAULT_PORT);

	return write_file (self, error);
}

/**
 * @brief Make the macros of a configuration the active ones.
 *
 * @param self The configuration.
 *
 * @param section Name of the configuration.
 */
void gtkterm_configuration_load_macros (GtkTermConfiguration *self, const char *section) {
	g_free (gtkterm_configuration_open (self));
	gtkterm_macros_load (self->key_file, section);
}

/** @brief Free the contents of the file */
static void gtkterm_configuration_finalize (GObject *object) {
	GtkTermConfiguration *self = GTKTERM_CONFIGURATION (object);

	g_clear_pointer (&self->key_file, g_key_file_unref);
	g_free (self->path);
	g_free (self->message);

	G_OBJECT_CLASS (gtkterm_configuration_parent_class)->finalize (object);
}

/** @brief Initializing the configuration class */
static void gtkterm_configuration_class_init (GtkTermConfigurationClass *class) {
	G_OBJECT_CLASS (class)->finalize = gtkterm_configuration_finalize;
}

/** @brief The file is opened on first use */
static void gtkterm_configuration_init (GtkTermConfiguration *self G_GNUC_UNUSED) {
}

/**
 * @brief Create a configuration object.
 *
 * @return The object.
 */
GtkTermConfiguration *gtkterm_configuration_new (void) {
	return g_object_new (GTKTERM_TYPE_CONFIGURATION, NULL);
}
