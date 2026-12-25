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
/*       - 2.0   : Port to Gtk4                                         */
/*       - 1.01  : The put_hexadecimal partly function rewritten.       */
/*                 The vte_terminal_get_cursor_position function does   */
/*                 not return always the actual column.                 */
/*                 Now it uses an internal column-index (virt_col_pos). */
/*                 (Willem van den Akker)                               */
/*      - 0.99.7 : Changed keyboard shortcuts to <ctrl><shift>          */
/*	               (Ken Peek)                                           */
/*      - 0.99.6 : Added scrollbar and copy/paste (Zach Davis)          */
/*      - 0.99.5 : Make package buildable on pure *BSD by changing the  */
/*                 include to asm/termios.h by sys/ttycom.h             */
/*                 Print message without converting it into the locale  */
/*                 in show_message()                                    */
/*                 Set backspace key binding to backspace so that the   */
/*                 backspace works. It would even be nicer if the       */
/*                 behaviour of this key could be configured !          */
/*      - 0.99.4 : - Sebastien Bacher -                                 */
/*                 Added functions for CR LF auto mode                  */
/*                 Fixed put_text() to have \r\n for the VTE Widget     */
/*                 Rewritten put_hexadecimal() function                 */
/*                 - Julien -                                           */
/*                 Modified send_serial to return the actual number of  */
/*                 bytes written, and also only display exactly what    */
/*                 is written                                           */
/*      - 0.99.3 : Modified to use a VTE terminal                       */
/*      - 0.99.2 : Internationalization                                 */
/*      - 0.99.0 : \b byte now handled correctly by the ascii widget    */
/*                 SUPPR (0x7F) also prints correctly                   */
/*                 adapted for macros                                   */
/*                 modified "about" dialog                              */
/*      - 0.98.6 : fixed possible buffer overrun in hex send            */
/*                 new "Send break" option                              */
/*      - 0.98.5 : icons in the menu                                    */
/*                 bug fixed with local echo and hexadecimal            */
/*                 modified hexadecimal send separator, and bug fixed   */
/*      - 0.98.4 : new hexadecimal display / send                       */
/*      - 0.98.3 : put_text() modified to fit with 0x0D 0x0A            */
/*      - 0.98.2 : added local echo by Julien                           */
/*      - 0.98 : file creation by Julien                                */
/************************************************************************/

#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <sys/stat.h>
#include <glib.h>
#include <glib/gi18n.h>
#include <glib/gprintf.h>
#include <glib-object.h>
#include <gtk/gtk.h>
#include <gio/gio.h>
#include <pango/pango-font.h>

#include "gtkterm_defaults.h"
#include "gtkterm_window.h"
#include "gtkterm_serial_port.h"
#include "gtkterm_terminal.h"
#include "gtkterm_buffer.h"
#include "macros.h"
#include "gtkterm_configuration.h"
#include "gtkterm_hex.h"
#include "gtkterm_actions.h"

/** @brief State of the terminal */
typedef struct  {
    GtkTermBuffer *term_buffer;     /**< Terminal buffer for serial port and terminal                       */
    GtkTermSerialPort *serial_port; /**< The active serial port for this terminal                           */
    term_config_t *term_conf;       /**< The configuration loaded from the keyfile                          */
    port_config_t *port_conf;       /**< Port configuration used in this terminal                           */
    GtkTermLog    *log;             /**< Log file of the received data                                      */
    GtkTermHex     hex;             /**< State of the hexadecimal view                                      */
    unsigned int   redraw_source;   /**< Set while the input is blocked for a redraw                        */
    unsigned int   resize_source;   /**< Set while a redraw waits for the resizing to stop                  */
    long           columns;         /**< Width of the terminal when it was last allocated                   */
    gboolean       held;            /**< New data waits for the selection to be cleared                     */
    gsize          shown;           /**< Position in all received data up to which the screen is complete    */
    unsigned int   release_source;  /**< Set while the waiting data is about to be shown                    */
    gboolean       sending_file;    /**< A file is being sent, do not accept keys                           */
 
    char *section;           		/**< Section used in this terminal for configuration from config file   */
	GtkTerm *app;                   /**< Pointer to the app for getting [section] and keyfile               */
    GtkTermWindow *main_window;     /**< Pointer to the main window for updating the statusbar on changes   */

} GtkTermTerminalPrivate;

/** @brief The terminal object */
struct _GtkTermTerminal {

    VteTerminal vte_object;         /**< The actual terminal object                                         */
};

/** @brief Class of the terminal */
struct _GtkTermTerminalClass {

    VteTerminalClass vte_class; 
};

G_DEFINE_TYPE_WITH_PRIVATE  (GtkTermTerminal, gtkterm_terminal, VTE_TYPE_TERMINAL)

/** @brief Properties of the terminal */
enum { 
	PROP_0, 
	PROP_SECTION,
	PROP_GTKTERM_APP,
    PROP_MAIN_WINDOW,
	N_PROPS 
};

static GParamSpec *gtkterm_terminal_properties[N_PROPS] = {NULL};



/**
 * @brief Create a new terminal object.
 * 
 * This also binds the parameter to the properties of the terminal.
 * 
 * @param section The section for the configuration in this terminal
 * 
 * @param gtkterm_app The GTKTerm application
 * 
 * @param main_window The main_window this terminal is attached to.
 * 
 * @return The terminal object.
 * 
 */
GtkTermTerminal *gtkterm_terminal_new (char *section, GtkTerm *gtkterm_app, GtkTermWindow *main_window) {

    return g_object_new (GTKTERM_TYPE_TERMINAL, "section", section, "app", gtkterm_app, "main_window", main_window, NULL);
}

/**
 * @brief Returns the active configuration of a terminal.
 *
 * @param self The terminal.
 *
 * @return The configuration, owned by the terminal.
 */
term_config_t *gtkterm_terminal_get_config (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    return priv->term_conf;
}

/**
 * @brief Send data to the port.
 *
 * @param self The terminal.
 *
 * @param text The data to send.
 *
 * @param length Number of bytes.
 *
 * @return The number of bytes accepted by the transmit queue.
 */
gsize gtkterm_terminal_send (GtkTermTerminal *self, const char *text, gsize length) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    return gtkterm_tx_queue_send (gtkterm_serial_port_get_tx_queue (priv->serial_port), text, length);
}

/**
 * @brief Callback when new data from the VTE widget is received.
 *
 * @param widget The VTE widget.
 *
 * @param text The text which is entered
 *
 * @param length The length of the text
 *
 * @param ptr Not used.
 *
 */
static void gtkterm_terminal_vte_data_received (VteTerminal *widget G_GNUC_UNUSED, char *text, unsigned int length, gpointer ptr) {
    GtkTermTerminal *self = GTKTERM_TERMINAL(ptr);
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    /** Replies of the terminal to old escape sequences are not sent again */
    if (priv->redraw_source != 0 || priv->sending_file)
        return;

    if (priv->term_conf->esc_clear_screen && length >= 1 && text[0] == 0x1b)
        gtkterm_terminal_clear_screen (self);
    else {
        /** Typing ends the selection, so what is typed can be seen */
        vte_terminal_unselect_all (VTE_TERMINAL (self));
        gtkterm_terminal_send (self, text, length);
    }
}

/**
 * @brief The port did not accept data for too long
 *
 * @param queue Not used.
 *
 * @param self The terminal.
 */
static void gtkterm_terminal_tx_stalled (GtkTermTxQueue *queue G_GNUC_UNUSED, GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    gtkterm_window_show_status (priv->main_window, _("TX stalled \u2014 output buffer full, data discarded"));
}

/**
 * @brief When signalsof the serial port is changed we get a signal and have to update GtkTermWindow.
 * 
 * @param object The serial port.
 * 
 * @param pspec Not used.
 * 
 * @param user_data The active terminal.
 * 
 */
static void gtkterm_terminal_port_signals_changed (GObject *object, GParamSpec *pspec G_GNUC_UNUSED, gpointer user_data) {
    GtkTermTerminal *self = GTKTERM_TERMINAL(user_data);
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    gtkterm_window_set_signals (priv->main_window, gtkterm_serial_port_get_signals (GTKTERM_SERIAL_PORT (object)));
}

/**
 * @brief When the status of the serial port is changed we get a signal and have to update GtkTermWindow.
 * 
 * @param object The serial port.
 * 
 * @param pspec Not used.
 * 
 * @param user_data The active terminal.
 * 
 */
static void gtkterm_terminal_port_status_changed (GObject *object, GParamSpec *pspec G_GNUC_UNUSED, gpointer user_data) {
    char serial_string[256];
    GError *error;
    GtkTermTerminal *self = GTKTERM_TERMINAL(user_data);
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);
    GtkTermSerialPortState status = gtkterm_serial_port_get_status (GTKTERM_SERIAL_PORT (object));

    if (status == GTKTERM_SERIAL_PORT_ERROR) {
        char error_string[512];
        error = gtkterm_serial_port_get_error (GTKTERM_SERIAL_PORT (object));

        if (error != NULL) 
            g_snprintf (error_string, sizeof error_string, _("Serial port error : %s"), error->message);
        else
            g_strlcpy (error_string, _("Serial port error : Unknown error"), sizeof error_string);

        gtkterm_show_error (priv->main_window, error_string); 
    }

	/** Update the statusbar and main window title */
    gtkterm_serial_port_get_string (priv->serial_port, serial_string, sizeof serial_string);
    gtkterm_window_update_statusbar (priv->main_window, priv->section, serial_string,
                                     _(GtkTermSerialPortStateString[status]));
}

/**
 * @brief Add data to the log file, stopping the log if that fails.
 *
 * @param self The terminal.
 *
 * @param data The data.
 *
 * @param length Number of bytes.
 */
static void gtkterm_terminal_log (GtkTermTerminal *self, const char *data, gsize length) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);
    g_autoptr (GError) error = NULL;

    if (!gtkterm_log_write (priv->log, data, length, &error) && error != NULL) {
        gtkterm_log_stop (priv->log);
        gtkterm_show_error (priv->main_window, error->message);
        gtkterm_actions_update (priv->main_window);
    }
}

/**
 * @brief Feed text to the screen.
 *
 * The screen ignores DEL, so an echoed Backspace would not move the cursor.
 * With local echo on it is shown as ^H. Log and buffer keep the DEL.
 *
 * @param self The terminal.
 *
 * @param data The text.
 *
 * @param length Number of bytes.
 */
static void gtkterm_terminal_feed_text (GtkTermTerminal *self, const char *data, gsize length) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);
    const char *del;

    while (priv->term_conf->echo && (del = memchr (data, 0x7f, length)) != NULL) {
        vte_terminal_feed (VTE_TERMINAL (self), data, del - data);
        vte_terminal_feed (VTE_TERMINAL (self), "\b", 1);
        length -= del - data + 1;
        data = del + 1;
    }
    vte_terminal_feed (VTE_TERMINAL (self), data, length);
}

/**
 * @brief Show data in the selected view.
 *
 * @param self The terminal.
 *
 * @param data The data to show.
 *
 * @param length Number of bytes.
 *
 * @param log Also write it to the log file.
 */
static void gtkterm_terminal_show (GtkTermTerminal *self, const char *data, gsize length, gboolean log) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    if (priv->term_conf->view_mode != GTKTERM_TERMINAL_VIEW_HEX) {
        gtkterm_terminal_feed_text (self, data, length);
        if (log)
            gtkterm_terminal_log (self, data, length);
        return;
    }

    for (gsize done = 0; done < length; done += GTKTERM_HEX_BLOCK) {
        static char out[GTKTERM_HEX_OUT_SIZE];
        static char plain[GTKTERM_HEX_PLAIN_SIZE];
        gsize out_length;
        gsize plain_length;

        gtkterm_hex_format (&priv->hex, data + done, MIN (length - done, GTKTERM_HEX_BLOCK),
                            out, &out_length, plain, &plain_length);
        vte_terminal_feed (VTE_TERMINAL (self), out, out_length);
        if (log)
            gtkterm_terminal_log (self, plain, plain_length);
    }
}

/**
 * @brief Write data to the log in the form of the view, without showing it.
 *
 * @param self The terminal.
 *
 * @param data The data.
 *
 * @param length Number of bytes.
 */
static void gtkterm_terminal_log_data (GtkTermTerminal *self, const char *data, gsize length) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    if (priv->term_conf->view_mode != GTKTERM_TERMINAL_VIEW_HEX) {
        gtkterm_terminal_log (self, data, length);
        return;
    }

    for (gsize done = 0; done < length; done += GTKTERM_HEX_BLOCK) {
        static char out[GTKTERM_HEX_OUT_SIZE];
        static char plain[GTKTERM_HEX_PLAIN_SIZE];
        /** The values do not depend on the place on the line */
        GtkTermHex values = { 0 };
        gsize out_length;
        gsize plain_length;

        gtkterm_hex_format (&values, data + done, MIN (length - done, GTKTERM_HEX_BLOCK),
                            out, &out_length, plain, &plain_length);
        gtkterm_terminal_log (self, plain, plain_length);
    }
}

/**
 * @brief Show and log new data of the buffer.
 *
 * @param self The terminal.
 *
 * @param data The data.
 *
 * @param length Number of bytes.
 */
void gtkterm_terminal_show_data (GtkTermTerminal *self, const char *data, gsize length) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    /**
     * The terminal drops a selection when the text in it changes, so the screen
     * waits while there is one. The data is in the history already.
     */
    if (!priv->held && vte_terminal_get_has_selection (VTE_TERMINAL (self))) {
        size_t stored;

        gtkterm_buffer_get_data (priv->term_buffer, &stored);
        priv->held = TRUE;
        priv->shown = gtkterm_buffer_get_dropped (priv->term_buffer) + stored - length;
    }

    if (!priv->held)
        gtkterm_terminal_show (self, data, length, TRUE);
    else
        gtkterm_terminal_log_data (self, data, length);
}

/**
 * @brief Accept typed data again after a redraw.
 *
 * @param user_data The terminal.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean gtkterm_terminal_redraw_done (gpointer user_data) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (GTKTERM_TERMINAL (user_data));

    priv->redraw_source = 0;

    return G_SOURCE_REMOVE;
}

/**
 * @brief Draw the buffer again, after the view has changed.
 *
 * @param self The terminal.
 */
void gtkterm_terminal_redraw (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);
    size_t length;
    const char *data = gtkterm_buffer_get_data (priv->term_buffer, &length);

    /** VTE answers some sequences later, ignore input for a moment */
    g_clear_handle_id (&priv->redraw_source, g_source_remove);
    priv->redraw_source = g_timeout_add (50, gtkterm_terminal_redraw_done, self);
    priv->held = FALSE;

    vte_terminal_reset (VTE_TERMINAL (self), TRUE, TRUE);
    gtkterm_hex_reset (&priv->hex);
    priv->hex.bytes_per_line = priv->term_conf->hex_chars;
    priv->hex.show_index = priv->term_conf->show_index;

    if (priv->term_conf->view_mode == GTKTERM_TERMINAL_VIEW_HEX && priv->hex.bytes_per_line != 0) {
        /** Start on a line boundary, with the offset the lines had before */
        size_t dropped = gtkterm_buffer_get_dropped (priv->term_buffer);
        size_t skip = (priv->hex.bytes_per_line - dropped % priv->hex.bytes_per_line) % priv->hex.bytes_per_line;

        skip = MIN (skip, length);
        data += skip;
        length -= skip;
        priv->hex.total_bytes = dropped + skip;
    }

    gtkterm_terminal_show (self, data, length, FALSE);
}

/**
 * @brief Draw the hexadecimal view again once the resizing has stopped.

 *
 * @param user_data The terminal.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean gtkterm_terminal_resize_done (gpointer user_data) {
    GtkTermTerminal *self = GTKTERM_TERMINAL (user_data);
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    priv->resize_source = 0;
    if (priv->term_conf->view_mode == GTKTERM_TERMINAL_VIEW_HEX)
        gtkterm_terminal_redraw (self);

    return G_SOURCE_REMOVE;
}

/**
 * @brief Show the data which arrived while text was selected.
 *
 * @param user_data The terminal.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean gtkterm_terminal_release (gpointer user_data) {
    GtkTermTerminal *self = GTKTERM_TERMINAL (user_data);
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    priv->release_source = 0;
    if (!priv->held || vte_terminal_get_has_selection (VTE_TERMINAL (self)))
        return G_SOURCE_REMOVE;

    size_t length;
    const char *data = gtkterm_buffer_get_data (priv->term_buffer, &length);
    size_t dropped = gtkterm_buffer_get_dropped (priv->term_buffer);

    /** More arrived than the history holds: draw what there is */
    if (priv->shown < dropped) {
        gtkterm_terminal_redraw (self);
    } else {
        priv->held = FALSE;
        gtkterm_terminal_show (self, data + (priv->shown - dropped), length - (priv->shown - dropped), FALSE);
    }

    return G_SOURCE_REMOVE;
}

/**
 * @brief Continue the display once the selection is cleared.
 *
 * @param terminal The terminal.
 *
 * @param user_data Not used.
 */
static void gtkterm_terminal_selection_changed (VteTerminal *terminal, gpointer user_data G_GNUC_UNUSED) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (GTKTERM_TERMINAL (terminal));

    if (!priv->held || vte_terminal_get_has_selection (terminal) || priv->release_source != 0)
        return;

    /** A click clears the selection before the next one is made, so wait */
    priv->release_source = g_timeout_add (200, gtkterm_terminal_release, terminal);
}
/**
 * @brief Notice when the width changes what is visible of the hexadecimal view.
 *
 * Its lines are not wrapped, so what did not fit has to be drawn again.
 *
 * @param widget The terminal.
 *
 * @param width New width.
 *
 * @param height New height.
 *
 * @param baseline New baseline.
 */
static void gtkterm_terminal_size_allocate (GtkWidget *widget, int width, int height, int baseline) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (GTKTERM_TERMINAL (widget));

    GTK_WIDGET_CLASS (gtkterm_terminal_parent_class)->size_allocate (widget, width, height, baseline);

    long columns = vte_terminal_get_column_count (VTE_TERMINAL (widget));
    long before = priv->columns;

    priv->columns = columns;
    priv->hex.window_columns = columns;

    /** Nothing is cut off when the line fits both before and after */
    if (before == 0 || before == columns || MIN (before, columns) >= (long) gtkterm_hex_columns (&priv->hex))
        return;

    if (priv->term_conf->view_mode != GTKTERM_TERMINAL_VIEW_HEX)
        return;

    g_clear_handle_id (&priv->resize_source, g_source_remove);
    priv->resize_source = g_timeout_add (100, gtkterm_terminal_resize_done, widget);
}

/**
 * @brief Forget the received data and clear the screen.
 *
 * @param self The terminal.
 */
void gtkterm_terminal_clear_screen (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    gtkterm_buffer_clear (priv->term_buffer);
    priv->held = FALSE;
    gtkterm_hex_reset (&priv->hex);
    vte_terminal_reset (VTE_TERMINAL (self), TRUE, TRUE);
}

/**
 * @brief Drop the lines above the visible screen.
 *
 * @param self The terminal.
 */
void gtkterm_terminal_clear_scrollback (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    vte_terminal_set_scrollback_lines (VTE_TERMINAL (self), 0);
    vte_terminal_set_scrollback_lines (VTE_TERMINAL (self), priv->term_conf->scrollback);
}

/**
 * @brief The data received so far.
 *
 * @param self The terminal.
 *
 * @param length Set to the number of bytes.
 *
 * @return The data, owned by the terminal.
 */
const char *gtkterm_terminal_get_data (GtkTermTerminal *self, gsize *length) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);
    size_t size;
    const char *data = gtkterm_buffer_get_data (priv->term_buffer, &size);

    *length = size;

    return data;
}

/**
 * @brief Get the serial port of the terminal.
 *
 * @param self The terminal.
 *
 * @return The serial port.
 */
GtkTermSerialPort *gtkterm_terminal_get_serial_port (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    return priv->serial_port;
}

/**
 * @brief Get the port settings of the terminal.
 *
 * @param self The terminal.
 *
 * @return The settings, owned by the terminal.
 */
port_config_t *gtkterm_terminal_get_port_config (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    return priv->port_conf;
}

/**
 * @brief Get the log of the terminal.
 *
 * @param self The terminal.
 *
 * @return The log.
 */
GtkTermLog *gtkterm_terminal_get_log (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    return priv->log;
}

/**
 * @brief Block the keyboard while a file is sent.
 *
 * @param self The terminal.
 *
 * @param sending TRUE while a file is sent.
 */
void gtkterm_terminal_set_sending_file (GtkTermTerminal *self, gboolean sending) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    priv->sending_file = sending;
}

/**
 * @brief Set what the Backspace key sends from the configuration.
 *
 * DEL is what a Linux device expects, ^H is for devices which only know that.
 *
 * @param self The terminal.
 */
void gtkterm_terminal_update_backspace (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    vte_terminal_set_backspace_binding (VTE_TERMINAL (self), priv->term_conf->backspace_ctrl_h ?
                                        VTE_ERASE_ASCII_BACKSPACE : VTE_ERASE_ASCII_DELETE);
}

/**
 * @brief Set the look of the terminal as configured.
 *
 * @param self The terminal.
 */
static void gtkterm_terminal_apply_config (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);
    term_config_t *conf = priv->term_conf;

    gtkterm_terminal_update_backspace (self);
    vte_terminal_set_cursor_shape (VTE_TERMINAL(self), conf->block_cursor ? VTE_CURSOR_SHAPE_BLOCK : VTE_CURSOR_SHAPE_IBEAM);
    vte_terminal_set_font (VTE_TERMINAL (self), conf->font);
    vte_terminal_set_scrollback_lines (VTE_TERMINAL (self), conf->scrollback);
    vte_terminal_set_audible_bell (VTE_TERMINAL (self), conf->visual_bell);
    vte_terminal_set_color_background (VTE_TERMINAL (self), &conf->background_color);
    vte_terminal_set_color_foreground (VTE_TERMINAL (self), &conf->foreground_color);
    /**
     * gtk4-port and GTK3 files hold the width in term_rows and the height in
     * term_columns, so take the larger one as the width.
     */
    vte_terminal_set_size (VTE_TERMINAL (self), MAX (conf->columns, conf->rows), MIN (conf->columns, conf->rows));

    priv->hex.bytes_per_line = conf->hex_chars;
    priv->hex.show_index = conf->show_index;
}

/**
 * @brief Switch the terminal to another configuration.
 *
 * @param self The terminal.
 *
 * @param section Name of the configuration.
 */
void gtkterm_terminal_load_section (GtkTermTerminal *self, const char *section) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);
    char *name = g_strdup (section);

    gtkterm_configuration_load (priv->app->config, name, priv->port_conf, priv->term_conf);

    g_free (priv->section);
    priv->section = name;

    gtkterm_configuration_load_macros (priv->app->config, name);
    gtkterm_terminal_apply_config (self);
    gtkterm_terminal_redraw (self);
    gtkterm_serial_port_reopen (priv->serial_port);
}

/**
 * @brief Save the settings of the terminal as a configuration.
 *
 * @return FALSE if the file cannot be written.
 *
 * @param self The terminal.
 *
 * @param section Name of the configuration.
 */
gboolean gtkterm_terminal_save_section (GtkTermTerminal *self, const char *section) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    g_autoptr (GError) error = NULL;

    if (!gtkterm_configuration_save (priv->app->config, section, priv->port_conf, priv->term_conf, &error)) {
        g_warning ("%s", error->message);
        return FALSE;
    }

    char *name = g_strdup (section);
    g_free (priv->section);
    priv->section = name;
    g_object_notify (G_OBJECT (priv->serial_port), "port-status");

    return TRUE;
}

/**
 * @brief Constructs the terminal.
 * 
 * Setup signals, initialize terminal etc.
 * 
 * @param object The terminal object we are constructing.
 * 
 */
static void gtkterm_terminal_constructed (GObject *object) {
    GtkTermTerminal *self = GTKTERM_TERMINAL(object);
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    g_autofree char *message = gtkterm_configuration_open (priv->app->config);

    if (message != NULL) {
        if (gtkterm_configuration_has_failed (priv->app->config))
            gtkterm_show_error (priv->main_window, message);
        else
            gtkterm_show_info (priv->main_window, message);
    }

    priv->term_conf = g_new0 (term_config_t, 1);
    priv->port_conf = g_new0 (port_config_t, 1);
    gtkterm_configuration_load (priv->app->config, priv->section, priv->port_conf, priv->term_conf);

    /** 
     * Create the serial port. The buffer will be a propertie, so they can exchange data without
     * interference of the terminal.
     */
    priv->serial_port = gtkterm_serial_port_new (priv->port_conf);

    /** Create a buffer for the terminal */
    priv->term_buffer = gtkterm_buffer_new (self, priv->term_conf);
    gtkterm_serial_port_set_buffer (priv->serial_port, priv->term_buffer);

    g_signal_connect (self, "selection-changed", G_CALLBACK (gtkterm_terminal_selection_changed), NULL);
    g_signal_connect (G_OBJECT(priv->serial_port), "notify::port-status", G_CALLBACK(gtkterm_terminal_port_status_changed), self);
    g_signal_connect (G_OBJECT(priv->serial_port), "notify::port-signals", G_CALLBACK(gtkterm_terminal_port_signals_changed), self);

    /** Send initial notify to update the status bar */
	g_object_notify(G_OBJECT(priv->serial_port), "port-status");		

  	/**
     * Set terminal properties.
     */
	vte_terminal_set_scroll_on_output(VTE_TERMINAL(self), FALSE);
	vte_terminal_set_scroll_on_keystroke(VTE_TERMINAL(self), TRUE);
	vte_terminal_set_mouse_autohide(VTE_TERMINAL(self), TRUE);

    gtkterm_terminal_apply_config (self);
    gtkterm_configuration_load_macros (priv->app->config, priv->section);

    g_signal_connect (gtkterm_serial_port_get_tx_queue (priv->serial_port), "stalled",
                      G_CALLBACK (gtkterm_terminal_tx_stalled), self);

    G_OBJECT_CLASS (gtkterm_terminal_parent_class)->constructed (object);
}

/**
 * @brief Called when distroying the terminal
 * 
 * This is used to clean up an freeing the variables in the terminal structure.
 * 
 * @param object The object.
 * 
 */
static void gtkterm_terminal_dispose (GObject *object) {
    GtkTermTerminal *self = GTKTERM_TERMINAL(object);
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    g_clear_handle_id (&priv->redraw_source, g_source_remove);
    g_clear_handle_id (&priv->resize_source, g_source_remove);
    g_clear_handle_id (&priv->release_source, g_source_remove);

    if (priv->serial_port != NULL) {
        g_signal_handlers_disconnect_by_data (priv->serial_port, self);
        g_signal_handlers_disconnect_by_data (gtkterm_serial_port_get_tx_queue (priv->serial_port), self);
        gtkterm_serial_port_set_buffer (priv->serial_port, NULL);
    }

    g_clear_pointer (&priv->term_buffer, gtkterm_buffer_free);
    g_clear_object (&priv->serial_port);
    g_clear_object (&priv->log);

    G_OBJECT_CLASS (gtkterm_terminal_parent_class)->dispose (object);
}

/**
 * @brief Free the data of the terminal.
 *
 * @param object The terminal.
 */
static void gtkterm_terminal_finalize (GObject *object) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (GTKTERM_TERMINAL (object));

    g_free (priv->section);
    if (priv->term_conf != NULL && priv->port_conf != NULL)
        gtkterm_configuration_clear (priv->port_conf, priv->term_conf);
    g_free (priv->term_conf);
    g_free (priv->port_conf);

    G_OBJECT_CLASS (gtkterm_terminal_parent_class)->finalize (object);
}

/**
 * @brief Set the property of the GtkTermTerminal structure
 * 
 * This is used to initialize the variables when creating a new terminal
 * 
 * @param object The object.
 * 
 * @param prop_id The id of the property to set.
 * 
 * @param value The value for the property
 * 
 * @param pspec Metadata for property setting.
 * 
 */
static void gtkterm_terminal_set_property (GObject *object,
                             unsigned int prop_id,
                             const GValue *value,
                             GParamSpec *pspec)
{
    GtkTermTerminal *self = GTKTERM_TERMINAL(object);
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    switch (prop_id) {
    	case PROP_SECTION:
        	priv->section = g_value_dup_string (value);
        	break;

    	case PROP_GTKTERM_APP:
        	priv->app = g_value_get_object (value);
        	break;

    	case PROP_MAIN_WINDOW:
        	priv->main_window = g_value_get_object (value);
        	break;			


    	default:
        	G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

/**
 * @brief Initializing the terminal class
 * 
 * Setting the properties and callback functions
 * 
 * @param class The terminal class
 * 
 */
static void gtkterm_terminal_class_init (GtkTermTerminalClass *class) {

  	GObjectClass *object_class = G_OBJECT_CLASS (class);
    object_class->set_property = gtkterm_terminal_set_property;
    object_class->constructed = gtkterm_terminal_constructed;
  	object_class->dispose = gtkterm_terminal_dispose;
    object_class->finalize = gtkterm_terminal_finalize;	
    GTK_WIDGET_CLASS (class)->size_allocate = gtkterm_terminal_size_allocate;


	/** 
     * Parameters to hand over at creation of the object
	 * We need the section to load the config from the keyfile.
     */
  	gtkterm_terminal_properties[PROP_SECTION] = g_param_spec_string (
        "section",
        "section",
        "section",
        NULL,
        G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY);

  	gtkterm_terminal_properties[PROP_GTKTERM_APP] = g_param_spec_object (
        "app",
        "app",
        "app",
        GTKTERM_TYPE_APP,
        G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY);

  	gtkterm_terminal_properties[PROP_MAIN_WINDOW] = g_param_spec_object (
        "main_window",
        "main_window",
        "main_window",
        GTKTERM_TYPE_GTKTERM_WINDOW,
        G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY);		        

    g_object_class_install_properties (object_class, N_PROPS, gtkterm_terminal_properties);
}

/**
 * @brief Initialize the terminal with the actions, etc.
 * 
 * @param self The terminal we are initializing.
 * 
 */
static void gtkterm_terminal_init (GtkTermTerminal *self) {
    GtkTermTerminalPrivate *priv = gtkterm_terminal_get_instance_private (self);

    priv->log = gtkterm_log_new ();

    g_signal_connect_after (G_OBJECT (self), "commit", G_CALLBACK (gtkterm_terminal_vte_data_received), self);

}
