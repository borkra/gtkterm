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
  GtkWidget *menubutton;                /**< Toolbar                                */
  GMenuModel *toolmenu;                 /**< Menu                                   */
  GtkScrolledWindow *scrolled_window;   /**< Make the terminal window scrolled      */
  GtkTermTerminal *terminal_window;     /**< The terminal window                    */
  GtkWidget *search_bar;                /**< Searchbar                              */
  GtkBox *search_box;                   /**< Place of the search bar                */
  GtkBox *hex_box;                      /**< Place of the hexadecimal entry         */
  GtkWidget *hex_entry;                 /**< Hexadecimal send line                  */
  unsigned int status_source;           /**< Removes the temporary status message   */
  GActionGroup *action_group;           /**< Window action group                    */
  GtkWidget *status_config_message[3];
  GtkWidget *status_serial_signal[SERIAL_SIGNALS];  
  GtkWidget *status_message;

  int width;                            /**< Window width                           */
  int height;                           /**< Window height                          */
  bool maximized;                       /**< Window minimized?                      */
  bool fullscreen;                      /**< Window maximized?                      */
} ;

G_DEFINE_TYPE (GtkTermWindow, gtkterm_window, GTK_TYPE_APPLICATION_WINDOW)

/** Internal functions            */
static void gtkterm_window_update_statusbar (GtkTermWindow *, gpointer, gpointer, gpointer, gpointer);
static void config_status_bar (GtkTermWindow *);
static void update_statusbar (GtkTermWindow *, gpointer, gpointer, gpointer);
void set_window_title (GtkTermWindow *, gpointer);

/** Menu callbacks                */

/** Serial signals                */
static unsigned int signal_flags[] = {TIOCM_DTR, TIOCM_RTS, TIOCM_CTS, TIOCM_CD, TIOCM_DSR, TIOCM_RI};
static char const *serial_signal[] = {"DTR", "RTS", "CTS", "CD", "DSR", "RI"};

/** @brief A click on a signal in the status bar toggles it */
static void on_signal_clicked (GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data) {
  GtkTermWindow *window = user_data;
  GtkWidget *label = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture));

  if (window->terminal_window != NULL)
    gtkterm_serial_port_set_signals (gtkterm_terminal_get_serial_port (window->terminal_window),
                                     label == window->status_serial_signal[1] ? 1 : 0);
}

/** @brief Send the bytes of a macro when its key is pressed */
static gboolean on_macro_key_pressed (GtkEventControllerKey *controller, guint keyval, guint keycode,
                                      GdkModifierType state, gpointer user_data) {
  GtkTermWindow *window = user_data;
  const macro_t *macro = gtkterm_macros_find (keyval, state);

  if (macro == NULL || window->terminal_window == NULL ||
      gtkterm_terminal_get_config (window->terminal_window)->disable_shortcuts)
    return FALSE;

  gsize length;
  g_autofree char *data = gtkterm_macros_expand (macro, &length);
  g_autofree char *message = g_strdup_printf (_("Macro \"%s\" sent!"), macro->shortcut);

  gtkterm_terminal_send (window->terminal_window, data, length);
  gtkterm_window_show_status (window, message);

  return TRUE;
}

/** @brief Right mouse button opens the edit menu */
static void on_terminal_right_click (GtkGestureClick *gesture, int n_press, double x, double y, GtkPopover *popover) {
  GdkRectangle where = { x, y, 1, 1 };

  gtk_popover_set_pointing_to (popover, &where);
  gtk_popover_popup (popover);
}

static void on_terminal_destroyed (GtkWidget *terminal, GtkWidget *popover) {
  gtk_widget_unparent (popover);
}

/** @brief The Menu key and Shift+F10 open the edit menu too */
static gboolean on_terminal_menu_key (GtkEventControllerKey *controller, guint keyval, guint keycode,
                                      GdkModifierType state, GtkPopover *popover) {
  if (keyval != GDK_KEY_Menu && !(keyval == GDK_KEY_F10 && (state & GDK_SHIFT_MASK)))
    return FALSE;

  gtk_popover_set_pointing_to (popover, NULL);
  gtk_popover_popup (popover);

  return TRUE;
}

/** @brief Add the context menu to the terminal */
static void add_context_menu (GtkTermWindow *window) {
  GtkWidget *terminal = GTK_WIDGET (window->terminal_window);
  g_autoptr (GtkBuilder) builder = gtk_builder_new_from_resource ("/com/github/jeija/gtkterm/context_menu.ui");
  GtkWidget *popover = GTK_WIDGET (gtk_builder_get_object (builder, "context_menu"));
  GtkGesture *click = gtk_gesture_click_new ();
  GtkEventController *keys = gtk_event_controller_key_new ();

  gtk_widget_set_parent (popover, terminal);

  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click), GDK_BUTTON_SECONDARY);
  g_signal_connect (click, "pressed", G_CALLBACK (on_terminal_right_click), popover);
  gtk_widget_add_controller (terminal, GTK_EVENT_CONTROLLER (click));

  /** Before the terminal, which would send the key to the port */
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect (keys, "key-pressed", G_CALLBACK (on_terminal_menu_key), popover);
  gtk_widget_add_controller (terminal, keys);

  g_signal_connect (terminal, "destroy", G_CALLBACK (on_terminal_destroyed), popover);
}

static void on_selection_changed (VteTerminal *terminal, GtkTermWindow *window) {
  GAction *copy = g_action_map_lookup_action (G_ACTION_MAP (window), "copy");

  g_simple_action_set_enabled (G_SIMPLE_ACTION (copy), vte_terminal_get_has_selection (terminal));
}

/** @brief Apply the parts of a configuration which belong to the window */
static void apply_window_config (GtkTermWindow *window) {
  term_config_t *conf = gtkterm_terminal_get_config (window->terminal_window);

  if (conf->window_width > 0 && conf->window_height > 0)
    gtk_window_set_default_size (GTK_WINDOW (window), conf->window_width, conf->window_height);

  gtkterm_actions_set_accels (gtk_window_get_application (GTK_WINDOW (window)), !conf->disable_shortcuts);
  gtkterm_actions_update (window);
}

/** \todo remove and set it with properties. */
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

  add_context_menu (window);
  g_signal_connect (window->terminal_window, "selection-changed", G_CALLBACK (on_selection_changed), window);

  apply_window_config (window);
  gtk_widget_grab_focus (GTK_WIDGET (window->terminal_window));
}

GtkTermTerminal *gtkterm_window_get_terminal (GtkTermWindow *window) {
  return window->terminal_window;
}

void gtkterm_window_toggle_search (GtkTermWindow *window) {
  gtkterm_search_bar_toggle (window->search_bar);
}

void gtkterm_window_show_hex_entry (GtkTermWindow *window, gboolean show) {
  gtk_widget_set_visible (window->hex_entry, show);
}

static gboolean clear_status (gpointer user_data) {
  GtkTermWindow *window = user_data;

  gtk_label_set_text (GTK_LABEL (window->status_message), "");
  window->status_source = 0;

  return G_SOURCE_REMOVE;
}

/**
 * @brief Show a message in the status bar for a moment.
 */
void gtkterm_window_show_status (GtkTermWindow *window, const char *message) {
  gtk_label_set_text (GTK_LABEL (window->status_message), message);
  g_clear_handle_id (&window->status_source, g_source_remove);
  window->status_source = g_timeout_add (2000, clear_status, window);
}

/**
 * @brief Switch to another configuration.
 */
void gtkterm_window_load_section (GtkTermWindow *window, const char *section) {
  gtkterm_terminal_load_section (window->terminal_window, section);
  apply_window_config (window);
}

/**
 * @brief Save the settings and the window size as a configuration.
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

  gtk_info_bar_set_message_type (GTK_INFO_BAR(window->infobar), message_type);
  gtk_label_set_text (GTK_LABEL (window->message), message);
  gtk_widget_show (window->infobar);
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

  const char *authors[] = {
    "Julien Schimtt", 
    "Zach Davis", 
    "Florian Euchner", 
    "Stephan Enderlein",
    "Kevin Picot",
    "Jens Georg",
    NULL};

  const char *comments =  _("GTKTerm is a simple GTK+ terminal used to communicate with the serial port.");

  s = g_string_new ("");

  os_name = g_get_os_info (G_OS_INFO_KEY_NAME);
  os_version = g_get_os_info (G_OS_INFO_KEY_VERSION_ID);

  if (os_name && os_version)
    g_string_append_printf (s, "OS\t%s %s\n\n", os_name, os_version);
  
  g_string_append (s, "System libraries\n");
  g_string_append_printf (s, "\tGLib\t%d.%d.%d\n",
                          glib_major_version,
                          glib_minor_version,
                          glib_micro_version);
  
  g_string_append_printf (s, "\tPango\t%s\n", pango_version_string ());
  g_string_append_printf (s, "\tGTK \t%d.%d.%d\n", gtk_get_major_version (),
                          gtk_get_minor_version (), gtk_get_micro_version ());

  GdkTexture *logo = gdk_texture_new_from_resource ("/com/github/jeija/gtkterm/gtkterm_48x48.png");

  gtk_show_about_dialog (GTK_WINDOW (window),
                         "program-name", "GTKTerm",
                         "version", PACKAGE_VERSION,
	                       "copyright", "Copyright © Julien Schimtt",
	                       "license-type", GTK_LICENSE_LGPL_3_0, 
	                       "website", "https://github.com/Jeija/gtkterm",
	                       "website-label", "https://github.com/Jeija/gtkterm",
                         "comments", "Program to demonstrate GTK functions.",
                         "authors", authors,
                         "logo-icon-name", "com.github.jeija.gtkterm",
                         "title", "GTKTerm",
                        "comments", comments,
	                       "logo", logo,
                         "system-information", s->str,
                         NULL);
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
static void gtkterm_window_set_signals (GtkTermWindow *window, unsigned int port_signals, gpointer user_data) {

    for (int i = 0; i < SERIAL_SIGNALS; i++) {

        bool active = (port_signals & signal_flags[i]) != 0;
        if (i < 2)
            gtk_widget_set_opacity (window->status_serial_signal[i], active ? 1.0 : 0.3);
        else
            gtk_widget_set_sensitive (window->status_serial_signal[i], active);
    }
}

/**
 * @brief Set the statusbar with all relevant fields.
 * 
 * @param window The GtkTermWindow with the statusbar.
 * 
 */
void config_status_bar (GtkTermWindow *window) {
    GtkWidget *label;

    /** Fields for the configuration and port */
    for (int i = 0; i < 3; i++) {
        label = gtk_label_new ("");
        gtk_box_append (GTK_BOX (window->status_config), label);
        gtk_widget_set_halign (GTK_WIDGET (label), GTK_ALIGN_START);
        gtk_label_set_width_chars (GTK_LABEL(label), 25);
        window->status_config_message[i] = label;
    }

    /** 
     * Fill in the serial signals
     * The signals are added at the statusbox so they can glide along when resizing the window
     */
    for (int i = 0; i < 6; i++) {
        label = gtk_label_new (serial_signal[i]);
        gtk_box_append (GTK_BOX (window->statusbox), label);
        gtk_widget_set_sensitive (GTK_WIDGET (label), FALSE);
        gtk_widget_set_halign (GTK_WIDGET (label), GTK_ALIGN_END);
        window->status_serial_signal[i] = label;

        if (i < 2) {
            GtkGesture *click = gtk_gesture_click_new ();

            gtk_widget_set_sensitive (label, TRUE);
            gtk_widget_set_opacity (label, 0.3);
            gtk_widget_set_cursor_from_name (label, "pointer");
            g_signal_connect (click, "pressed", G_CALLBACK (on_signal_clicked), window);
            gtk_widget_add_controller (label, GTK_EVENT_CONTROLLER (click));
        }
    }

    window->status_message = gtk_label_new ("");
    gtk_box_append (GTK_BOX (window->status_config), window->status_message);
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
  char *msg;

  msg = g_strdup_printf ("[%s]", (char *)section);

  gtk_label_set_text (GTK_LABEL(window->status_config_message[0]), msg);
  gtk_label_set_label (GTK_LABEL(window->status_config_message[1]), serial_config_string);
  gtk_label_set_label (GTK_LABEL(window->status_config_message[2]), serial_status); 

  g_free (msg);  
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

  char *msg;

  msg = g_strdup_printf ("GtkTerm - %s", (char *)serial_config_string);

  gtk_window_set_title (GTK_WINDOW(window), msg);

  g_free (msg);  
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
                                            gpointer serial_status, gpointer user_data) {

  set_window_title (window, serial_config_string);
  update_statusbar (window, section, serial_config_string, serial_status);
}

/** To be implemented */
static void clicked_cb (GtkWidget *widget, GtkTermWindow *window) {

  gtk_widget_hide (window->infobar);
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
  
  GtkWidget *popover;

  window->width = -1;
  window->height = -1;
  window->maximized = FALSE;
  window->fullscreen = FALSE;

  gtk_widget_init_template (GTK_WIDGET (window));

  popover = gtk_popover_menu_new_from_model (window->toolmenu);
  gtk_menu_button_set_popover (GTK_MENU_BUTTON (window->menubutton), popover);

  gtkterm_actions_add (window);

  window->hex_entry = gtkterm_hex_entry_new (window);
  gtk_box_append (window->hex_box, window->hex_entry);
  g_object_unref (window->hex_entry);

  GtkEventController *macro_keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (macro_keys, GTK_PHASE_CAPTURE);
  g_signal_connect (macro_keys, "key-pressed", G_CALLBACK (on_macro_key_pressed), window);
  gtk_widget_add_controller (GTK_WIDGET (window), macro_keys);

  /* 
   *  This means we have to do 'it by hand not from the UI' and store the GtkLabels for later use.
   */
  config_status_bar (window);                               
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
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, menubutton);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, toolmenu);  
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, infobar);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, scrolled_window);    
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, statusbox); 
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, status_config);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, search_box);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, hex_box);

  gtk_widget_class_bind_template_callback (widget_class, clicked_cb);
}
