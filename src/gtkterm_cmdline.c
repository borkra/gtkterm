/************************************************************************/
/* gtkterm_cmdline.c                                                    */
/* -----------------                                                    */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Parse cmdline options                                           */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0    : Gtk4 port (also thanks to Jens George)               */
/*      - 0.99.2 : Internationalization                                 */
/*      - 0.98.3 : modified for configuration file                      */
/*      - 0.98.2 : added --echo                                         */
/*      - 0.98 : file creation by Julien                                */
/*                                                                     	*/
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

#include <glib.h>
#include <glib/gi18n.h>
#include <gtk/gtk.h>
#include <glib/gprintf.h>
#include <config.h>

#include "gtkterm_defaults.h"
#include "gtkterm.h"
#include "gtkterm_window.h"
#include "gtkterm_terminal.h"
#include "gtkterm_serial_port.h"
#include "gtkterm_buffer.h"
#include "gtkterm_configuration.h"
#include "gtkterm_cmdline.h"
#include "gtkterm_serial_port.h"

/**
 * @brief Remove a configuration, then quit.
 *
 * @param name Not used.
 *
 * @param value The section to remove.
 *
 * @param data The application.
 *
 * @param error Return location for an error.
 *
 * @return TRUE, or FALSE with the error set.
 */
static gboolean on_remove_config (const char *name G_GNUC_UNUSED, const char *value, gpointer data, GError **error) {
    GtkTerm *app = GTKTERM_APP (data);

    if (!gtkterm_configuration_delete_section (app->config, value, error))
        return FALSE;

    g_printf (_("Section [%s] removed\n"), value);
    g_application_quit (G_APPLICATION (app));

    return TRUE;
}

/**
 * @brief Save the configuration in use, then quit.
 *
 * @param name Not used.
 *
 * @param value Not used.
 *
 * @param data The application.
 *
 * @param error Return location for an error.
 *
 * @return TRUE, or FALSE with the error set.
 */
static gboolean on_save_section (const char *name G_GNUC_UNUSED, const char *value G_GNUC_UNUSED, gpointer data, GError **error) {
    GtkTerm *app = GTKTERM_APP (data);
    port_config_t port = { 0 };
    term_config_t term = { 0 };

    gtkterm_configuration_load (app->config, app->section, &port, &term);
    gtkterm_configuration_load_macros (app->config, app->section);

    gboolean saved = gtkterm_configuration_save (app->config, app->section, &port, &term, error);

    g_free (port.port);
    g_free (term.default_file);
    pango_font_description_free (term.font);

    if (!saved)
        return FALSE;

    g_printf (_("Configuration saved\n"));
    g_application_quit (G_APPLICATION (app));

    return TRUE;
}

/**
 * @brief Print a configuration, then quit.
 *
 * @param name Not used.
 *
 * @param value The section to print.
 *
 * @param data The application.
 *
 * @param error Return location for an error.
 *
 * @return TRUE, or FALSE with the error set.
 */
static gboolean on_print_section (const char *name G_GNUC_UNUSED, const char *value, gpointer data, GError **error G_GNUC_UNUSED) {
    GtkTerm *app = GTKTERM_APP (data);

    gtkterm_configuration_print (app->config, value);
    g_application_quit (G_APPLICATION (app));

    return TRUE;
}

/**
 * @brief List the configurations, then quit.
 *
 * @param name Not used.
 *
 * @param value Not used.
 *
 * @param data The application.
 *
 * @param error Return location for an error.
 *
 * @return TRUE, or FALSE with the error set.
 */
static gboolean on_list_config (const char *name G_GNUC_UNUSED, const char *value G_GNUC_UNUSED, gpointer data, GError **error G_GNUC_UNUSED) {
    GtkTerm *app = GTKTERM_APP (data);
    g_auto (GStrv) sections = gtkterm_configuration_get_sections (app->config);

    g_printf (_("Configurations found in keyfile:\n\n"));
    for (char **section = sections; *section != NULL; section++)
        g_printf ("[%s]\n", *section);
    g_application_quit (G_APPLICATION (app));

    return TRUE;
}

/**
 * @brief Change a setting of the configuration in use.
 *
 * @param name The option as given.
 *
 * @param value Its value, NULL for a switch.
 *
 * @param data The application.
 *
 * @param error Not used.
 *
 * @return TRUE.
 */
static gboolean on_set_config_options (const char *name, const char *value, gpointer data, GError **error G_GNUC_UNUSED) {
    GtkTerm *app = GTKTERM_APP (data);

    gtkterm_configuration_set (app->config, app->section, name, value);

    return TRUE;
}

/**
 * @brief  Sets the use of a configuration section.
 * 
 * This is used as input for config options or starting GTKTerm with the
 * section active.
 * 
 * @param name Not used.
 * 
 * @param value The section we want to use.
 * 
 * @param data The application app. 
 * 
 * @param error Error (not used). 
 * 
 * @return  true on succes (continues startup). False if the configurationname is too long.
 * 
 */
static bool on_use_config (const char *name G_GNUC_UNUSED, const char *value, gpointer data,  GError **error G_GNUC_UNUSED) {

    if (strlen (value) < MAX_SECTION_LENGTH)  {

        GtkTerm *app = GTKTERM_APP(data);

        g_free (app->section);
        app->section = g_strdup ( value);

        if (!gtkterm_configuration_has_section (app->config, value))
            g_printerr (_("No section \"%s\" in configuration file\n"), value);

    } else {

        g_printf (_("[CONFIGURATION]-name to long (max %d)\n\n"), MAX_SECTION_LENGTH);
        return false;
    }

    return true;
}

/**
 * @brief GOptionEntry mappings.
 * 
 * We use callback in GOptionEntry. So we can directly put them
 * in the Terminal configuration instead of handing over a pointer from the config.
 * 
 * \todo Update gtkterm.1.
 * 
 */
static GOptionEntry gtkterm_config_options[] = {    
    {"show_config", 'V', 0, G_OPTION_ARG_CALLBACK, on_print_section, N_("Show configuration"), N_("[configuration]")}, 
    {"save_config", 'S', G_OPTION_FLAG_NO_ARG, G_OPTION_ARG_CALLBACK, on_save_section, N_("Save configuration"), NULL},     
    {"remove_config", 'R', 0, G_OPTION_ARG_CALLBACK, on_remove_config, N_("Remove configuration"), N_("[configuration]")},
    {"config", 'c', 0, G_OPTION_ARG_CALLBACK, on_use_config, N_("Use configuration"), N_("[configuration]")},
    {"use_config", 'U', 0, G_OPTION_ARG_CALLBACK, on_use_config, N_("Same as --config"), N_("[configuration]")},
    {"list_config", 'I', G_OPTION_FLAG_NO_ARG, G_OPTION_ARG_CALLBACK, on_list_config, N_("List all configurations"), NULL},   
    {NULL}
};

/**
 * @brief Longname CLI options
 *
 */
static GOptionEntry gtkterm_term_options[] = {    
    {"term_wait_delay", 'd', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("End of line delay in ms (default none)"), "<ms>"},
    {"echo", 'e', G_OPTION_FLAG_NO_ARG, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Switch on local echo"), NULL},
    {"term_echo", 0, 0, G_OPTION_ARG_CALLBACK, on_set_config_options,  N_("Local echo"),  "<on|off>"},
    {"term_raw_filename", 'f', 0, G_OPTION_ARG_CALLBACK, on_set_config_options,  N_ ("Default file to send (default none)"), N_("<filename>")},
    {"term_wait_char", 'r', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Wait for a special char at end of line (default none)"), N_("<char>")},
    {"file", 0, 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Same as -f"), N_("<filename>")},
    {"delay", 0, 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Same as -d"), "<ms>"},
    {"char", 0, 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Same as -r"), N_("<char>")},
    {"term_rows", 'o', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_ ("Terminal rows (default 25)"), N_("<rows>")},
    {"term_columns", 'C', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_ ("Terminal cols (default 80)"), N_("<cols>")},
    {"term_auto_cr", 'g', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_ ("Auto LF (default off)"), "<on|off>"},
    {"term_auto_lf", 'G', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_ ("Auto CR (default off)"), "<on|off>"},        
    {NULL}
};

static GOptionEntry gtkterm_port_options[] = {    
    {"parity", 'a', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Parity(default = none)"), "<odd|even|none>"},    
    {"bits", 'b', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Number of bits (default 8)"), "<7|8> "},
    {"port", 'p', 0, G_OPTION_ARG_CALLBACK, on_set_config_options,  N_("Serial port device (default /dev/ttyS0)"), N_("[device]")},
    {"baudrate", 's', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Serial port baudrate(default 9600bps)"), N_("[baudrate]")}, 
    {"stopbits", 't', 0, G_OPTION_ARG_CALLBACK, on_set_config_options,  N_("Number of stopbits (default 1)"), "<1|2>"},
    {"flow_control", 'w', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Flow control (default none)"), "<Xon|RTS|RS485|none>"},
    {"rs485_rts_time_before_tx", 'x', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("For RS485, time in ms before transmit with RTS on"), "[ms]"},
    {"rs485_rts_time_after_tx", 'y', 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("For RS485, time in ms after transmit with RTS on"), "[ms]"},
    {"disable-port-lock", 'L', G_OPTION_FLAG_NO_ARG, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Do not lock the serial port"), NULL},
    {"speed", 0, 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Same as -s"), N_("[baudrate]")},
    {"flow", 0, 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Same as -w"), "<Xon|RTS|RS485|none>"},
    {"rts_time_before", 0, 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Same as -x"), "[ms]"},
    {"rts_time_after", 0, 0, G_OPTION_ARG_CALLBACK, on_set_config_options, N_("Same as -y"), "[ms]"},
    {"disable_port_lock", 'l', 0, G_OPTION_ARG_CALLBACK, on_set_config_options,  N_("Disable lock serial port "), "<on|off>"},   
    {NULL}
};

/**
 * @brief Prepare the arguments for the option parser.
 *
 * The options are handled in the order given, and the others change the
 * configuration which is in use, so it is moved to the front. A value attached
 * to a short option, as in -s9600, is split off as the parser does not know it.
 *
 * @param argc Number of cli arguments, updated.
 *
 * @param argv The cli arguments.
 *
 * @return The new arguments, to be freed with g_strfreev().
 */
char **gtkterm_cmdline_prepare (int *argc, char **argv)
{
    static const char with_value[] = "satbfpwdrcxyoCgGURV";
    g_autoptr (GPtrArray) config = g_ptr_array_new ();
    g_autoptr (GPtrArray) rest = g_ptr_array_new ();

    g_ptr_array_add (config, g_strdup (argv[0]));

    for (int i = 1; i < *argc; i++) {
        const char *arg = argv[i];
        GPtrArray *target = rest;
        const char *value = NULL;

        if (strcmp (arg, "--") == 0) {
            while (i < *argc)
                g_ptr_array_add (rest, g_strdup (argv[i++]));
            break;
        }

        if (arg[0] == '-' && arg[1] != '-' && arg[1] != '\0' && strchr (with_value, arg[1]) != NULL) {
            if (arg[1] == 'c' || arg[1] == 'U')
                target = config;

            g_ptr_array_add (target, g_strndup (arg, 2));

            if (arg[2] != '\0')
                value = arg + 2;
            else if (i + 1 < *argc)
                value = argv[++i];
        } else if (strcmp (arg, "--config") == 0 || strcmp (arg, "--use_config") == 0) {
            target = config;
            g_ptr_array_add (target, g_strdup (arg));

            if (i + 1 < *argc)
                value = argv[++i];
        } else {
            if (g_str_has_prefix (arg, "--config=") || g_str_has_prefix (arg, "--use_config="))
                target = config;

            value = arg;
        }

        if (value != NULL)
            g_ptr_array_add (target, g_strdup (value));
    }

    g_ptr_array_extend_and_steal (config, g_steal_pointer (&rest));
    *argc = config->len;
    g_ptr_array_add (config, NULL);

    return (char **)g_ptr_array_free (g_steal_pointer (&config), FALSE);
}

/**
 * @brief Add the commandline options.
 * 
 * Commandline options are grouped. So each group is created.
 * Each group has app as parameter passed through the callback.
 * 
 * @param app The application
 * 
 */
void gtkterm_add_cmdline_options (GtkTerm *app)
{
    char sz_context_summary[BUFFER_LENGTH];

    g_snprintf (sz_context_summary, BUFFER_LENGTH, _("GTKTerm version %s (c) Julien Schmitt\n"
	        "This program is released under the terms of the GPL V3 or later."), PACKAGE_VERSION);
    g_application_set_option_context_summary (G_APPLICATION(app), sz_context_summary);

    /** Pass app as data to the new created group */
    app->g_term_group = g_option_group_new ("terminal", _("Terminal options"), _("Options for configuring terminal"), GTKTERM_APP(app), NULL);
    app->g_port_group = g_option_group_new ("port", _("Port options"), _("Options for configuring the port"), GTKTERM_APP(app), NULL);
    app->g_config_group = g_option_group_new ("configuration", _("Configuration options"), _("Options for maintaining the configuration (default = default)"), GTKTERM_APP(app), NULL);    

    g_option_group_set_translation_domain (app->g_term_group, PACKAGE);
    g_option_group_set_translation_domain (app->g_port_group, PACKAGE);
    g_option_group_set_translation_domain (app->g_config_group, PACKAGE);

    g_option_group_add_entries (app->g_term_group, gtkterm_term_options);
    g_option_group_add_entries (app->g_port_group, gtkterm_port_options);
    g_option_group_add_entries (app->g_config_group, gtkterm_config_options); 

    g_application_add_option_group (G_APPLICATION(app), app->g_term_group);
    g_application_add_option_group (G_APPLICATION(app), app->g_port_group);
    g_application_add_option_group (G_APPLICATION(app), app->g_config_group);    
} 
