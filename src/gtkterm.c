/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm.c                                                            */
/* ---------                                                            */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Main program file                                               */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported to GTK4                                          */
/*      - 0.99.2 : Internationalization                                 */
/*      - 0.99.0 : added call to add_shortcuts()                        */
/*      - 0.98 : all GUI functions moved to widgets.c                   */
/************************************************************************/

#include <gtk/gtk.h>
#include <vte/vte.h>
#include <pango/pangocairo.h>
#include <locale.h>
#include <glib/gi18n.h>
#include <glib/gprintf.h>

#include "config.h"
#include "gtkterm_defaults.h"
#include "gtkterm.h"
#include "gtkterm_window.h"
#include "gtkterm_terminal.h"
#include "gtkterm_cmdline.h"
#include "gtkterm_actions.h"
#include "gtkterm_serial_port.h"

/** The gtkterm signals available */
G_DEFINE_TYPE (GtkTerm, gtkterm, GTK_TYPE_APPLICATION)

/**
 * @brief Quitthe application
 * 
 * Is a callback function from the menubar and cleans up all
 * memory, windows etc.
 * 
 * @param action Not used.
 * 
 * @param parameter Not used.
 * 
 * @param user_data The application we want to quit
 * 
 */
static void on_gtkterm_quit (GSimpleAction *action G_GNUC_UNUSED,
               GVariant      *parameter G_GNUC_UNUSED,
               gpointer       user_data) {
 
  GtkTerm *app = GTKTERM_APP(user_data);
  GtkWidget *win;
  GList *list, *next;

  list = gtk_application_get_windows (GTK_APPLICATION(app));
  while (list)
    {
      win = list->data;
      next = list->next;

      gtk_window_destroy (GTK_WINDOW (win));

      list = next;
    }
}

/**
 * @brief Start another GTKTerm, offered in the menu of the desktop shell.
 *
 * @param action Not used.
 *
 * @param parameter Not used.
 *
 * @param user_data Not used.
 */
static void on_gtkterm_new_window (GSimpleAction *action G_GNUC_UNUSED, GVariant *parameter G_GNUC_UNUSED, gpointer user_data G_GNUC_UNUSED) {
  const char *argv[] = { "gtkterm", NULL };
  g_autoptr (GError) error = NULL;

  if (!g_spawn_async (NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &error))
    g_warning ("Failed to open new window: %s", error->message);
}

static GActionEntry gtkterm_entries[] = {
  { "new-window", on_gtkterm_new_window },
  { "quit", on_gtkterm_quit, NULL, NULL, NULL },

};

/**
 * @brief Startup the application
 * 
 * Initiaze the builder and add menu resources to the application
 * 
 * @param app The application
 * 
 */
static void gtkterm_startup (GApplication *app) {

  GtkBuilder *builder;

  G_APPLICATION_CLASS (gtkterm_parent_class)->startup (app);

  builder = gtk_builder_new ();
  gtk_builder_add_from_resource (builder, "/com/github/wvdakker/gtkterm/menu.ui", NULL);

  gtk_application_set_menubar (GTK_APPLICATION (app),
                               G_MENU_MODEL (gtk_builder_get_object (builder, "gtkterm_menubar")));

  g_object_unref (builder);

  gtkterm_actions_set_accels (GTK_APPLICATION (app), TRUE);

  g_autoptr (GtkCssProvider) css = gtk_css_provider_new ();

  gtk_css_provider_load_from_resource (css, "/com/github/wvdakker/gtkterm/gtkterm.css");
  gtk_style_context_add_provider_for_display (gdk_display_get_default (), GTK_STYLE_PROVIDER (css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

/**
 * @brief Activates the application
 * 
 * Create the main window. The actual creation of the terminal will be done
 * in the GtkTermWindow file.
 * 
 * @param app The application
 * 
 *  \todo embed create_window in the gtkapplication window 
 * 
 */
static void gtkterm_activate (GApplication *app) {

  GtkTermWindow *window = (GtkTermWindow *)g_object_new (GTKTERM_TYPE_GTKTERM_WINDOW,
                                                          "application", 
                                                          GTKTERM_APP(app),
                                                          "show-menubar", 
                                                          TRUE,
                                                          NULL);

  create_window (app, window);

  gtk_window_present (GTK_WINDOW (window));  
}

/**
 * @brief The initialization of the application
 * 
 * Setting the cli options and initialize the application variables
 * 
 * @param app The application
 * 
 */
static void gtkterm_init (GtkTerm *app) {
  /** Set an action group for the app entries. */

  g_action_map_add_action_entries (G_ACTION_MAP (app),
                                   gtkterm_entries, 
                                   G_N_ELEMENTS (gtkterm_entries),
                                   app);  

  /** Initialize the config file and set the section to [default] */
  app->config = gtkterm_configuration_new ();
  app->section = g_strdup (DEFAULT_SECTION);

  gtkterm_add_cmdline_options (app); 
}

/**
 * @brief Free what the application object owns
 *
 * @param object The application
 *
 */
static void gtkterm_finalize (GObject *object) {
  GtkTerm *app = GTKTERM_APP (object);

  g_clear_object (&app->config);
  g_free (app->section);

  G_OBJECT_CLASS (gtkterm_parent_class)->finalize (object);
}

/**
 * @brief Initializing the application class
 * 
 * Setting the callback functions
 * 
 * @param class The application class
 * 
 */
static void gtkterm_class_init (GtkTermClass *class) {

  GApplicationClass *app_class = G_APPLICATION_CLASS (class); 

  G_OBJECT_CLASS (class)->finalize = gtkterm_finalize;

  app_class->startup = gtkterm_startup;
  app_class->activate = gtkterm_activate;
}

/**
 * @brief The main function
 *
 * @param argc Number of cli arguments
 *
 * @param argv The cli arguments
 *
 * @return The exit status of the application.
 */
int main (int argc, char *argv[]) {
	GtkApplication *app;

	/** The command line is parsed before GTK sets the locale */
	setlocale(LC_ALL, "");
	bindtextdomain(PACKAGE, LOCALEDIR);
	bind_textdomain_codeset(PACKAGE, "UTF-8");
	textdomain(PACKAGE);

	app = GTK_APPLICATION (g_object_new (GTKTERM_TYPE_APP,
                                       "application-id", 
                                       "com.github.wvdakker.gtkterm",
                                       "flags", 
                                       G_APPLICATION_NON_UNIQUE,
                                       NULL));                                    

	g_auto (GStrv) args = gtkterm_cmdline_prepare (&argc, argv);

	int status = g_application_run (G_APPLICATION (app), argc, args);
	g_object_unref (app);

	/** Release the font caches, otherwise leak checkers report them as lost */
	pango_cairo_font_map_set_default (NULL);

	return status;
}
