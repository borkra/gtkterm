/* SPDX-License-Identifier: GPL-3.0-or-later */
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
#include "gtkterm_terminal_dialog.h"
#include "gtkterm_search_bar.h"
#include "gtkterm_hex_entry.h"
#include "gtkterm_file_transfer.h"
#include "macros.h"

#define SERIAL_SIGNALS    6

/**
 * @brief MainWindow specific variables here.
 * 
 */
struct _GtkTermWindow {
  GtkApplicationWindow parent_instance;

  GtkBox *statusbox;                    /**< Box for statusbar messages             */
  GtkBox *status_config;                /**< Displays the actual used configuration */
  GtkPopover *context_menu;             /**< Right click menu of the terminal       */
  GtkScrolledWindow *scrolled_window;   /**< Make the terminal window scrolled      */
  GtkTermTerminal *terminal_window;     /**< The terminal window                    */
  GtkWidget *search_bar;                /**< Searchbar                              */
  GtkBox *search_box;                   /**< Place of the search bar                */
  GtkBox *hex_box;                      /**< Place of the hexadecimal entry         */
  GtkWidget *transfer_box;              /**< Progress of a file being sent          */
  GtkProgressBar *transfer_progress;    /**< How much of the file is sent           */
  GtkWidget *hex_entry;                 /**< Hexadecimal send line                  */
  GtkWidget *message;                   /**< Text of the message bar                */
  GtkWidget *infobar;                   /**< Reveals the message bar                */
  GtkWidget *message_box;               /**< The message bar, tinted for errors     */
  unsigned int status_source;           /**< Removes the temporary status message   */
  GtkWidget *status_config_message[3];	/**< Status bar: section, port and state */
  GtkWidget *status_serial_signal[SERIAL_SIGNALS];	/**< Status bar: the signal lines */
  GtkWidget *status_message;	/**< Status bar: temporary message */

} ;

G_DEFINE_TYPE (GtkTermWindow, gtkterm_window, GTK_TYPE_APPLICATION_WINDOW)

/** Internal functions            */
static void set_window_title (GtkTermWindow *, const char *);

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
 * @brief Give the window the size stored in the configuration.
 *
 * Only used at startup. Without a stored size the one of the .ui file stays.
 *
 * @param window The main window.
 */
static void apply_window_size (GtkTermWindow *window) {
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
}

/**
 * @brief Apply the parts of a configuration which belong to the window
 *
 * @param window The main window.
 */
static void apply_window_config (GtkTermWindow *window) {
  term_config_t *conf = gtkterm_terminal_get_config (window->terminal_window);

  gtkterm_actions_set_accels (gtk_window_get_application (GTK_WINDOW (window)), !conf->disable_shortcuts);
  gtkterm_actions_update (window);
  gtkterm_apply_theme (conf->theme);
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

  apply_window_size (window);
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
 * @brief Show or hide the progress of a file being sent.
 *
 * While it is shown the things which would disturb the transfer are disabled.
 *
 * @param window The main window.
 *
 * @param sending TRUE while a file is being sent.
 */
void gtkterm_window_show_transfer (GtkTermWindow *window, gboolean sending) {
  gtk_progress_bar_set_fraction (window->transfer_progress, 0);
  gtk_widget_set_visible (window->transfer_box, sending);
  gtk_widget_set_sensitive (window->hex_entry, !sending);
  gtkterm_actions_set_sending (window, sending);
  /* The keyboard focus was on the hidden row or a disabled widget */
  if (!sending)
    gtk_widget_grab_focus (GTK_WIDGET (window->terminal_window));
}

/**
 * @brief Show how much of the file is sent.
 *
 * @param window The main window.
 *
 * @param fraction Part of the file which is sent, 0 to 1.
 */
void gtkterm_window_set_transfer_progress (GtkTermWindow *window, double fraction) {
  gtk_progress_bar_set_fraction (window->transfer_progress, fraction);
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
    gtkterm_show_error (window, _("Failed to save configuration file"));
}

/**
 * @brief Show a text in the message bar, replacing the one shown.
 *
 * @param window The window.
 *
 * @param message The text.
 *
 * @param error Tint the bar as an error.
 */
static void show_message (GtkTermWindow *window, const char *message, gboolean error) {
  if (error)
    gtk_widget_add_css_class (window->message_box, "error");
  else
    gtk_widget_remove_css_class (window->message_box, "error");

  gtk_label_set_text (GTK_LABEL (window->message), message);
  gtk_revealer_set_reveal_child (GTK_REVEALER (window->infobar), TRUE);
}

/**
 * @brief Report an error in the message bar of the window.
 *
 * @param window The window.
 *
 * @param message The error.
 */
void gtkterm_show_error (GtkTermWindow *window, const char *message) {
  show_message (window, message, TRUE);
}

/**
 * @brief Tell something in the message bar of the window.
 *
 * @param window The window.
 *
 * @param message The text.
 */
void gtkterm_show_info (GtkTermWindow *window, const char *message) {
  show_message (window, message, FALSE);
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

  g_autoptr (GtkBuilder) builder = gtk_builder_new_from_resource ("/com/github/wvdakker/gtkterm/about_dialog.ui");
  GtkWindow *dialog = GTK_WINDOW (gtk_builder_get_object (builder, "about_dialog"));
  GtkLabel *info = GTK_LABEL (gtk_builder_get_object (builder, "system_information"));

  gtk_label_set_label (info, s->str);
  gtk_window_set_transient_for (dialog, GTK_WINDOW (window));
  gtk_window_present (dialog);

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
void gtkterm_window_set_signals (GtkTermWindow *window, unsigned int port_signals) {

    for (int i = 0; i < SERIAL_SIGNALS; i++) {

        bool active = (port_signals & signal_flags[i]) != 0;
        if (i < 2)
            gtk_widget_set_opacity (window->status_serial_signal[i], active ? 1.0 : 0.3);
        else
            gtk_widget_set_sensitive (window->status_serial_signal[i], active);
    }
}

/**
 * @brief Show the port settings in the window title.
 *
 * @param window The window.
 *
 * @param serial_config_string The port and its settings.
 */
static void set_window_title (GtkTermWindow *window, const char *serial_config_string) {
    g_autofree char *title = g_strdup_printf ("GtkTerm - %s", serial_config_string);

    gtk_window_set_title (GTK_WINDOW (window), title);
}

/**
 * @brief Show section, port settings and port state in the status bar and title.
 *
 * @param window The window.
 *
 * @param section The configuration section in use.
 *
 * @param serial_config_string The port and its settings.
 *
 * @param serial_status The state of the port.
 */
void gtkterm_window_update_statusbar (GtkTermWindow *window, const char *section,
                                      const char *serial_config_string, const char *serial_status) {
    g_autofree char *name = g_strdup_printf ("[%s]", section);

    set_window_title (window, serial_config_string);
    gtk_label_set_text (GTK_LABEL (window->status_config_message[0]), name);
    gtk_label_set_label (GTK_LABEL (window->status_config_message[1]), serial_config_string);
    gtk_label_set_label (GTK_LABEL (window->status_config_message[2]), serial_status);
}

/**
 * @brief Close the message bar, typing goes to the terminal again.
 *
 * @param widget The button.
 *
 * @param window The main window.
 */
static void on_message_closed (GtkWidget *widget G_GNUC_UNUSED, GtkTermWindow *window) {
  gtk_revealer_set_reveal_child (GTK_REVEALER (window->infobar), FALSE);
  gtk_widget_grab_focus (GTK_WIDGET (window->terminal_window));
}

/**
 * @brief Initialize the window with the actions, tools etc.
 * 
 * @param window The window we are initializing.
 * 
 */
static void gtkterm_window_init (GtkTermWindow *window) {
  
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
 * @brief Called when distroying the window
 * 
 * This is used to clean up an freeing the variables in the window structure.
 * 
 * @param object The object.
 * 
 */
static void gtkterm_window_dispose (GObject *object) {
  GtkTermWindow *window = (GtkTermWindow *)object;

  gtkterm_file_transfer_cancel (window);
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

  object_class->dispose = gtkterm_window_dispose;



  gtk_widget_class_set_template_from_resource (widget_class, "/com/github/wvdakker/gtkterm/gtkterm_main.ui");
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, context_menu);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, message);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, infobar);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, message_box);
  gtk_widget_class_bind_template_callback (widget_class, on_message_closed);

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
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, scrolled_window);    
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, statusbox); 
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, status_config);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, search_box);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, hex_box);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, transfer_box);
  gtk_widget_class_bind_template_child (widget_class, GtkTermWindow, transfer_progress);

}
