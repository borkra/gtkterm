/************************************************************************/
/* gtkterm_terminal.c                                                   */
/* ------------------                                                   */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Handles all VTE in/output to/from serial port                   */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0     : Port to Gtk4                                        */
/*      - 0.99.3 : Modified to use a VTE terminal                       */
/*      - 0.99.2 : Internationalization                                 */
/*      - 0.98 : file creation by Julien                                */
/*                                                                      */
/* This GtkTerm is free software: you can redistribute it and/or modify	*/ 
/* it under the terms of the GNU  General Public License as published  	*/
/* by the Free Software Foundation, either version 3 of the License,   	*/
/* or (at your option) any later version.							   	              */
/*																	   	                                */
/* GtkTerm is distributed in the hope that it will be useful, but	   	  */
/* WITHOUT ANY WARRANTY; without even the implied warranty of 		   	  */
/* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. 			   	      */
/* See the GNU General Public License for more details.					        */
/*																		                                  */
/* You should have received a copy of the GNU General Public License 	  */
/* along with GtkTerm If not, see <https://www.gnu.org/licenses/>. 		  */
/*                                                                     	*/
/************************************************************************/

#include <gtk/gtk.h>
#include <vte/vte.h>
#include <glib/gi18n.h>
#include <glib/gprintf.h>
#include <sys/ioctl.h>

#include "config.h"
#include "gtkterm_defaults.h"
#include "gtkterm.h"
#include "gtkterm_window.h"
#include "gtkterm_terminal.h"
#include "gtkterm_actions.h"
#include "gtkterm_search_bar.h"
#include "gtkterm_hex_entry.h"
#include "macros.h"

#define SERIAL_SIGNALS    6

/**
 * @brief MainWindow specific variables here.
 * 
 */
struct _GtkTermWindow {
  GtkApplicationWindow parent_instance;

  GtkWidget *message;                   /**< Message for the infobar                */
  GtkWidget *infobar;                   /**< Infobar                                */
  GtkBox *statusbox;                    /**< Box for statusbar messages             */
  GtkBox *status_config;                /**< Displays the actual used configuration */
  GtkPopover *context_menu;             /**< Right click menu of the terminal       */
  GtkScrolledWindow *scrolled_window;   /**< Make the terminal window scrolled      */
  GtkTermTerminal *terminal_window;     /**< The terminal window                    */
  GtkWidget *search_bar;                /**< Searchbar                              */
  GtkBox *search_box;                   /**< Place of the search bar                */
  GtkBox *hex_box;                      /**< Place of the hexadecimal entry         */
  GtkWidget *hex_entry;                 /**< Hexadecimal send line                  */
  unsigned int status_source;           /**< Removes the temporary status message   */
  GActionGroup *action_group;           /**< Window action group                    */
  GtkWidget *status_config_message[3];	/**< Status bar: section, port and state */
  GtkWidget *status_serial_signal[SERIAL_SIGNALS];	/**< Status bar: the signal lines */
  GtkWidget *status_message;	/**< Status bar: temporary message */

  int width;                            /**< Window width                           */
  int height;                           /**< Window height                          */
  bool maximized;                       /**< Window minimized?                      */
  bool fullscreen;                      /**< Window maximized?                      */
} ;

G_DEFINE_TYPE (GtkTermWindow, gtkterm_window, GTK_TYPE_APPLICATION_WINDOW)

/** Internal functions            */
static void gtkterm_window_update_statusbar (GtkTermWindow *, gpointer, gpointer, gpointer, gpointer);
static void update_statusbar (GtkTermWindow *, gpointer, gpointer, gpointer);
void set_window_title (GtkTermWindow *, gpointer);

/** Menu callbacks                */

/** Serial signals                */
static unsigned int signal_flags[] = {TIOCM_DTR, TIOCM_RTS, TIOCM_CTS, TIOCM_CD, TIOCM_DSR, TIOCM_RI};

/**
 * @brief A click on DTR or RTS in the status bar toggles it
 *
 * @param gesture The click gesture.
 *
 * @param n_press Not used.
 *
 * @param x Not used.
 *
 * @param y Not used.
 *
 * @param user_data Not used.
 */
static void on_signal_clicked (GtkGestureClick *gesture, int n_press G_GNUC_UNUSED, double x G_GNUC_UNUSED, double y G_GNUC_UNUSED, gpointer user_data G_GNUC_UNUSED) {
  GtkWidget *label = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture));
  GtkTermWindow *window = GTKTERM_WINDOW (gtk_widget_get_root (label));

  if (window->terminal_window != NULL)
    gtkterm_serial_port_set_signals (gtkterm_terminal_get_serial_port (window->terminal_window),
                                     label == window->status_serial_signal[1] ? 1 : 0);
}

/**
 * @brief Send the bytes of a macro when its key is pressed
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
 * @return TRUE if a macro was sent.
 */
static gboolean on_macro_key_pressed (GtkEventControllerKey *controller, guint keyval, guint keycode G_GNUC_UNUSED,
                                      GdkModifierType state, gpointer user_data G_GNUC_UNUSED) {
  GtkTermWindow *window = GTKTERM_WINDOW (gtk_widget_get_root (
    gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (controller))));
  const macro_t *macro = gtkterm_macros_find (keyval, state);

  if (macro == NULL || window->terminal_window == NULL ||
      gtkterm_terminal_get_config (window->terminal_window)->disable_shortcuts)
    return FALSE;

  char message[256];
  g_snprintf (message, sizeof message, _("Macro \"%s\" sent!"), macro->shortcut);

  gtkterm_terminal_send (window->terminal_window, macro->data, macro->length);
  gtkterm_window_show_status (window, message);

  return TRUE;
}

/**
 * @brief Right mouse button opens the edit menu
 *
 * @param gesture The click gesture.
 *
 * @param n_press Not used.
 *
 * @param x Pointer position.
 *
 * @param y Pointer position.
 *
 * @param user_data Not used.
 */
static void on_terminal_right_click (GtkGestureClick *gesture, int n_press G_GNUC_UNUSED, double x, double y, gpointer user_data G_GNUC_UNUSED) {
  GtkWidget *box = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture));
  GtkTermWindow *window = GTKTERM_WINDOW (gtk_widget_get_root (box));
  GdkRectangle where = { x, y, 1, 1 };

  gtk_popover_set_pointing_to (window->context_menu, &where);
  gtk_popover_popup (window->context_menu);
}

/**
 * @brief The Menu key and Shift+F10 open the edit menu too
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
 * @return TRUE if the menu was opened.
 */
static gboolean on_terminal_menu_key (GtkEventControllerKey *controller, guint keyval, guint keycode G_GNUC_UNUSED,
                                      GdkModifierType state, gpointer user_data G_GNUC_UNUSED) {
  GtkWidget *box = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (controller));
  GtkTermWindow *window = GTKTERM_WINDOW (gtk_widget_get_root (box));

  if (keyval != GDK_KEY_Menu && !(keyval == GDK_KEY_F10 && (state & GDK_SHIFT_MASK)))
    return FALSE;

  gtk_popover_set_pointing_to (window->context_menu, NULL);
  gtk_popover_popup (window->context_menu);

  return TRUE;
}

/**
 * @brief Enable "copy" only while text is selected.
 *
 * @param terminal The terminal.
 *
 * @param window The main window.
 */
static void on_selection_changed (VteTerminal *terminal, GtkTermWindow *window) {
  GAction *copy = g_action_map_lookup_action (G_ACTION_MAP (window), "copy");

  g_simple_action_set_enabled (G_SIMPLE_ACTION (copy), vte_terminal_get_has_selection (terminal));
}

/**
 * @brief Apply the parts of a configuration which belong to the window
 *
 * @param window The main window.
 */
static void apply_window_config (GtkTermWindow *window) {
  term_config_t *conf = gtkterm_terminal_get_config (window->terminal_window);

  if (conf->window_width > 0 && conf->window_height > 0) {
    int width = conf->window_width, height = conf->window_height;
    g_autoptr (GdkMonitor) monitor = g_list_model_get_item (gdk_display_get_monitors (gtk_widget_get_display (GTK_WIDGET (window))), 0);

    /** A size saved on a larger screen must still fit */
    if (monitor != NULL) {
      GdkRectangle area;

      gdk_monitor_get_geometry (monitor, &area);
      width = CLAMP (width, 100, area.width);
      height = CLAMP (height, 100, area.height);
    }
    gtk_window_set_default_size (GTK_WINDOW (window), width, height);
  }

  gtkterm_actions_set_accels (gtk_window_get_application (GTK_WINDOW (window)), !conf->disable_shortcuts);
  gtkterm_actions_update (window);
}

/**
 * \todo remove and set it with properties.
 *
 * @param app The application.
 *
 * @param window The window.
 */
void create_window (GApplication *app, GtkTermWindow *window) {
  /**
   * Create a new terminal window and send section and keyfile as parameter
   * GTKTERM_TERMINAL then can load the right section.
   */
  window->terminal_window = gtkterm_terminal_new (GTKTERM_APP(app)->section, GTKTERM_APP(app), window);

  /** Make the VTE window scrollable */
  gtk_scrolled_window_set_child(window->scrolled_window, GTK_WIDGET(window->terminal_window));

  window->search_bar = gtkterm_search_bar_new (GTK_WINDOW (window), VTE_TERMINAL (window->terminal_window));
  gtk_box_append (window->search_box, window->search_bar);

  g_signal_connect (window->terminal_window, "selection-changed", G_CALLBACK (on_selection_changed), window);

  apply_window_config (window);
  gtk_widget_grab_focus (GTK_WIDGET (window->terminal_window));
}

/**
 * @brief Get the terminal of the window.
 *
 * @param window The main window.
 *
 * @return The terminal.
 */
GtkTermTerminal *gtkterm_window_get_terminal (GtkTermWindow *window) {
  return window->terminal_window;
}

/**
 * @brief Show or hide the search bar.
 *
 * @param window The main window.
 */
void gtkterm_window_toggle_search (GtkTermWindow *window) {
  gtkterm_search_bar_toggle (window->search_bar);
}

/**
 * @brief Show or hide the line to send hex data.
 *
 * @param window The main window.
 *
 * @param show TRUE to show it.
 */
void gtkterm_window_show_hex_entry (GtkTermWindow *window, gboolean show) {
  gtk_widget_set_visible (window->hex_entry, show);
}

/**
 * @brief Remove the message from the status bar.
 *
 * @param user_data The main window.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean clear_status (gpointer user_data) {
  GtkTermWindow *window = user_data;

  gtk_label_set_text (GTK_LABEL (window->status_message), "");
  window->status_source = 0;

  return G_SOURCE_REMOVE;
}

/**
 * @brief Show a message in the status bar for a moment.
 *
 * @param window The main window.
 *
 * @param message The text.
 */
void gtkterm_window_show_status (GtkTermWindow *window, const char *message) {
  gtk_label_set_text (GTK_LABEL (window->status_message), message);
  g_clear_handle_id (&window->status_source, g_source_remove);
  window->status_source = g_timeout_add (2000, clear_status, window);
}

/**
 * @brief Switch to another configuration.
 *
 * @param window The main window.
 *
 * @param section Name of the configuration.
 */
void gtkterm_window_load_section (GtkTermWindow *window, const char *section) {
  gtkterm_terminal_load_section (window->terminal_window, section);
  apply_window_config (window);
}

/**
 * @brief Save the settings and the window size as a configuration.
 *
 * @param window The main window.
 *
 * @param section Name of the configuration.
 */
void gtkterm_window_save_section (GtkTermWindow *window, const char *section) {
  term_config_t *conf = gtkterm_terminal_get_config (window->terminal_window);

  conf->window_width = gtk_widget_get_width (GTK_WIDGET (window));
  conf->window_height = gtk_widget_get_height (GTK_WIDGET (window));

  if (gtkterm_terminal_save_section (window->terminal_window, section))
    gtkterm_window_show_status (window, _("Configuration saved"));
  else
    gtkterm_show_infobar (window, _("Failed to save configuration file"), GTK_MESSAGE_ERROR);
}

/**
 * @brief  Shows a message into the Infobar.
 * 
 * @param window The window with the infobar property.
 * 
 * @param message The message we want to show
 * 
 * @param message_type The type of message GTK_MESSAGE_*
 * 
 */
void gtkterm_show_infobar (GtkTermWindow *window, const char *message, int message_type) {

  /** The info bar is what the gtk4 branch uses for its messages */
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  gtk_info_bar_set_message_type (GTK_INFO_BAR(window->infobar), message_type);
  G_GNUC_END_IGNORE_DEPRECATIONS
  gtk_label_set_text (GTK_LABEL (window->message), message);
  gtk_widget_set_visible (window->infobar, TRUE);
}

/**
 * @brief  Show the About dialog
 *
 * @param window The GtkTermWindow.
 *
 */
void gtkterm_window_show_about (GtkTermWindow *window) {

  char *os_name;
  char *os_version;
  GString *s;

  s = g_string_new ("");

  os_name = g_get_os_info (G_OS_INFO_KEY_NAME);
  os_version = g_get_os_info (G_OS_INFO_KEY_VERSION_ID);

  if (os_name && os_version)
    g_string_append_printf (s, "OS\t%s %s\n\n", os_name, os_version);
  
  g_string_append_printf (s, "%s\n", _("System libraries"));
  g_string_append_printf (s, "\tGLib\t%d.%d.%d\n",
                          glib_major_version,
                          glib_minor_version,
                          glib_micro_version);
  
  g_string_append_printf (s, "\tPango\t%s\n", pango_version_string ());
  g_string_append_printf (s, "\tGTK \t%d.%d.%d\n", gtk_get_major_version (),
                          gtk_get_minor_version (), gtk_get_micro_version ());

  g_autoptr (GtkBuilder) builder = gtk_builder_new_from_resource ("/com/github/jeija/gtkterm/about_dialog.ui");
  GtkAboutDialog *dialog = GTK_ABOUT_DIALOG (gtk_builder_get_object (builder, "about_dialog"));

  gtk_about_dialog_set_system_information (dialog, s->str);
  gtk_window_set_transient_for (GTK_WINDOW (dialog), GTK_WINDOW (window));
  gtk_window_present (GTK_WINDOW (dialog));

  g_string_free (s, TRUE);
  g_free (os_name);
  g_free (os_version);
}

/**
 * @brief Set the serial signals (DTR etc) in the status bar
 * 
 * @param window The GtkTermWindow with the statusbar.
 * 
 * @param port_signals The port signals to set.
 * 
 * @param user_data Not used.
 * 
 */
static void gtkterm_window_set_signals (GtkTermWindow *window, unsigned int port_signals, gpointer user_data G_GNUC_UNUSED) {

    for (int i = 0; i < SERIAL_SIGNALS; i++) {

        bool active = (port_signals & signal_flags[i]) != 0;
        if (i < 2)
            gtk_widget_set_opacity (window->status_serial_signal[i], active ? 1.0 : 0.3);
        else
            gtk_widget_set_sensitive (window->status_serial_signal[i], active);
    }
}

/**
 * @brief Updates the statusbar with the active terminal configuration.
 * 
 * @param window The GtkTermWindow with the statusbar.
 * 
 * @param section The active section of the terminal
 * 
 * @param serial_config_string The connectionstring of the serial port
 * 
 * @param serial_status The status of the serial port.
 * 
 */
static void update_statusbar (GtkTermWindow *window, gpointer section, gpointer serial_config_string, gpointer serial_status) {
  char msg[256];

  g_snprintf (msg, sizeof msg, "[%s]", (char *)section);

  gtk_label_set_text (GTK_LABEL(window->status_config_message[0]), msg);
  gtk_label_set_label (GTK_LABEL(window->status_config_message[1]), serial_config_string);
  gtk_label_set_label (GTK_LABEL(window->status_config_message[2]), serial_status); 
}

/**
 * @brief Sets title of the window.
 * 
 * The title of the window is concatenated with the serial options
 * of the active terminal window.
 * 
 * @param window The GtkTermWindow for which we set the title
 * 
 * @param serial_config_string The connectionstring of the serial port.
 * 
 */
void set_window_title (GtkTermWindow *window, gpointer serial_config_string) {

  char msg[128];

  g_snprintf (msg, sizeof msg, "GtkTerm - %s", (char *)serial_config_string);

  gtk_window_set_title (GTK_WINDOW(window), msg);
}

/**
 * @brief Callbackfunction for updating window title and statusbus
 * 
 * @param window The GtkTermWindow which we update
 * 
 * @param section The active section of the terminal
 * 
 * @param serial_config_string The connectionstring of the serial port
 * 
 * @param serial_status The status of the serial port.
 * 
 * @param user_data Not used.
 * 
 */
static void gtkterm_window_update_statusbar (GtkTermWindow *window, gpointer section, gpointer serial_config_string, 
                                            gpointer serial_status, gpointer user_data G_GNUC_UNUSED) {

  set_window_title (window, serial_config_string);
  update_statusbar (window, section, serial_config_string, serial_status);
}

/**
 * To be implemented
 *
 * @param widget The button.
 *
 * @param window The main window.
 */
static void clicked_cb (GtkWidget *widget G_GNUC_UNUSED, GtkTermWindow *window) {

  gtk_widget_set_visible (window->infobar, FALSE);
}

/**
 * @brief Stores the setting of the window in the Gnome Settings.
 * 
 * @param window The window we store the settings for.
 * 
 */
static void gtkterm_window_store_state (GtkTermWindow *window) {

  GSettings *settings;

  settings = g_settings_new ("com.github.jeija.gtkterm");
  g_settings_set (settings, "window-size", "(ii)", window->width, window->height);
  g_settings_set_boolean (settings, "maximized", window->maximized);
  g_settings_set_boolean (settings, "fullscreen", window->fullscreen);
  g_object_unref (settings);
}

/**
 * @brief Loads the setting of the window from the Gnome Settings.
 * 
 * @param window The window we load the settings for.
 * 
 */
static void gtkterm_window_load_state (GtkTermWindow *window) {
  GSettings *settings;

  settings = g_settings_new ("com.github.jeija.gtkterm");
  g_settings_get (settings, "window-size", "(ii)", &window->width, &window->height);
  window->maximized = g_settings_get_boolean (settings, "maximized");
  window->fullscreen = g_settings_get_boolean (settings, "fullscreen");
  g_object_unref (settings);
}

/**
 * @brief Initialize the window with the actions, tools etc.
 * 
 * @param window The window we are initializing.
 * 
 */
static void gtkterm_window_init (GtkTermWindow *window) {
  
  window->width = -1;
  window->height = -1;
  window->maximized = FALSE;
  window->fullscreen = FALSE;

  gtk_widget_init_template (GTK_WIDGET (window));

  gtkterm_actions_add (window);

  window->hex_entry = gtkterm_hex_entry_new (window);
  gtk_box_append (window->hex_box, window->hex_entry);
  g_object_unref (window->hex_entry);

  /* 
   *  This means we have to do 'it by hand not from the UI' and store the GtkLabels for later use.
   */
}

/**
 * @brief Constructs the window.
 * 
 * @param object The window object we are constructing.
 * 
 */
static void gtkterm_window_constructed (GObject *object) {
  GtkTermWindow *window = (GtkTermWindow *)object;

  gtkterm_window_load_state (window);

  /** Without a stored size keep the default one of the .ui file */
  if (window->width > 0 && window->height > 0)
    gtk_window_set_default_size (GTK_WINDOW (window), window->width, window->height);

  /** 
   * Create a new terminal window and send section and keyfile as parameter
   * GTKTERM_TERMINAL then can load the right section.
   */
  //window->terminal_window = gtkterm_terminal_new (GTKTERM_APP(app)->section, GTKTERM_APP(app), window);

  /** Make the VTE window scrollable */
  //gtk_scrolled_window_set_child(window->scrolled_window, GTK_WIDGET(window->terminal_window));  

  /** Connect to the terminal_changed so we can update the statusbar and window title */
  g_signal_connect (window, "terminal-changed", G_CALLBACK(gtkterm_window_update_statusbar), NULL);	
  g_signal_connect (window, "serial-signals-changed", G_CALLBACK(gtkterm_window_set_signals), NULL);	   

  if (window->maximized)
    gtk_window_maximize (GTK_WINDOW (window));

  if (window->fullscreen)
    gtk_window_fullscreen (GTK_WINDOW (window));

  G_OBJECT_CLASS (gtkterm_window_parent_class)->constructed (object);
}

/**
 * @brief Assigns size an position to the widget.
 * 
 * @param widget The widget.
 * 
 * @param width The width of the widget.
 *  
 * @param height The height of the widget.
 * 
 * @param baseline  The baseline for this widget.
 * 
 */
static void gtkterm_window_size_allocate (GtkWidget *widget,
                                       int width,
                                       int height,
                                       int baseline) {
                                        
  GtkTermWindow *window = (GtkTermWindow *)widget; 

  GTK_WIDGET_CLASS (gtkterm_window_parent_class)->size_allocate (widget,
                                                                  width,
                                                                  height,
                                                                  baseline);

  if (!window->maximized && !window->fullscreen)
    gtk_window_get_default_size (GTK_WINDOW (window), &window->width, &window->height);
}

/**
 * @brief Called when the surface state is changed (min/max).
 * 
 * @param widget The widget.
 * 
 */
static void surface_state_changed (GtkWidget *widget) {
  GtkTermWindow *window = (GtkTermWindow *)widget;
  GdkToplevelState new_state;

  new_state = gdk_toplevel_get_state (GDK_TOPLEVEL (gtk_native_get_surface (GTK_NATIVE (widget))));
  window->maximized = (new_state & GDK_TOPLEVEL_STATE_MAXIMIZED) != 0;
  window->fullscreen = (new_state & GDK_TOPLEVEL_STATE_FULLSCREEN) != 0;
}

/**
 * @brief Windows realize.
 * 
 * Operations to finish realizing the widget.
 * 
 * @param widget The widget.
 * 
 */
static void gtkterm_window_realize (GtkWidget *widget) {
  GTK_WIDGET_CLASS (gtkterm_window_parent_class)->realize (widget);

  g_signal_connect_swapped (gtk_native_get_surface (GTK_NATIVE (widget)), "notify::state",
                            G_CALLBACK (surface_state_changed), widget);
}

/**
 * @brief Windows unrealize.
 * 
 * Operations when removing the widget.
 * 
 * @param widget The widget.
 * 
 */
static void gtkterm_window_unrealize (GtkWidget *widget) {
  g_signal_handlers_disconnect_by_func (gtk_native_get_surface (GTK_NATIVE (widget)),
                                        surface_state_changed, widget);

  GTK_WIDGET_CLASS (gtkterm_window_parent_class)->unrealize (widget);
}

/**
 * @brief Called when distroying the window
 * 
 * This is used to clean up an freeing the variables in the window structure.
 * 
 * @param object The object.
 * 
 */
static void gtkterm_window_dispose (GObject *object) {
  GtkTermWindow *window = (GtkTermWindow *)object;

  gtkterm_window_store_state (window);
  g_clear_handle_id (&window->status_source, g_source_remove);
  g_clear_object (&window->search_bar);

  G_OBJECT_CLASS (gtkterm_window_parent_class)->dispose (object);
}

/**
 * @brief Initializing the window class
 * 
 * Setting the signals, the UI and callback functions
 * 
 * @param class The window class
 * 
 */
static void gtkterm_window_class_init (GtkTermWindowClass *class) {
  GObjectClass *object_class = G_OBJECT_CLASS (class);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (class);

  object_class->constructed = gtkterm_window_constructed;
  object_class->dispose = gtkterm_window_dispose;

  widget_class->size_allocate = gtkterm_window_size_allocate;
  widget_class->realize = gtkterm_window_realize;
  widget_class->unrealize = gtkterm_window_unrealize;

  gtkterm_signals[SIGNAL_GTKTERM_TERMINAL_CHANGED] = g_signal_new ("terminal-changed",
                                            GTKTERM_TYPE_GTKTERM_WINDOW,
                                            G_SIGNAL_RUN_FIRST,
                                            0,
                                            NULL,
                                            NULL,
                                            NULL,
                                            G_TYPE_NONE,
                                            3,
                                            G_TYPE_POINTER,
                                            G_TYPE_POINTER,
                                            G_TYPE_POINTER,
                                            NULL);

  gtkterm_signals[SIGNAL_GTKTERM_SERIAL_SIGNALS_CHANGED] = g_signal_new ("serial-signals-changed",
                                            GTKTERM_TYPE_GTKTERM_WINDOW,
                                            G_SIGNAL_RUN_FIRST,
                                            0,
                                            NULL,
                                            NULL,
                                            NULL,
                                            G_TYPE_NONE,
                                            1,
                                            G_TYPE_INT,
                                            NULL);                                            

  gtk_widget_class_set_template_from_resource (widget_class, "/com/github/jeija/gtkterm/gtkterm_main.ui");
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, message);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, context_menu);

  /** The labels of the status bar, kept in arrays */
  for (int i = 0; i < 3; i++) {
    char name[32];
    g_snprintf (name, sizeof name, "status_config_%d", i);

    gtk_widget_class_bind_template_child_full (widget_class, name, FALSE,
        G_STRUCT_OFFSET (GtkTermWindow, status_config_message) + i * sizeof (GtkWidget *));
  }
  for (int i = 0; i < SERIAL_SIGNALS; i++) {
    char name[32];
    g_snprintf (name, sizeof name, "status_signal_%d", i);

    gtk_widget_class_bind_template_child_full (widget_class, name, FALSE,
        G_STRUCT_OFFSET (GtkTermWindow, status_serial_signal) + i * sizeof (GtkWidget *));
  }
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, status_message);

  gtk_widget_class_bind_template_callback (widget_class, on_signal_clicked);
  gtk_widget_class_bind_template_callback (widget_class, on_terminal_right_click);
  gtk_widget_class_bind_template_callback (widget_class, on_terminal_menu_key);
  gtk_widget_class_bind_template_callback (widget_class, on_macro_key_pressed);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, infobar);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, scrolled_window);    
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, statusbox); 
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, status_config);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, search_box);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, hex_box);

  gtk_widget_class_bind_template_callback (widget_class, clicked_cb);
}
