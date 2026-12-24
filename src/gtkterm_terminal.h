/************************************************************************/
/* gtkterm_terminal.h                                               	*/
/* ------------------                                               	*/
/*           GTKTerm Software                                          	*/
/*                      (c) Julien Schmitt                             	*/
/*                                                                     	*/
/* ------------------------------------------------------------------- 	*/
/*                                                                     	*/
/*   Purpose                                                           	*/
/*      Include file for GtkTermTerminal	                 			*/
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

#ifndef GTKTERM_TERMINAL_H
#define GTKTERM_TERMINAL_H

#include <glib-object.h>
#include <gtk/gtk.h>
#include <vte/vte.h>

#include "gtkterm.h"
#include "gtkterm_window.h"
#include "gtkterm_serial_port.h"
#include "gtkterm_log.h"

/**
 * @brief The typedef for mode in which the output of the terminal can be viewed.
 *
 */
typedef enum  {
    GTKTERM_TERMINAL_VIEW_ASCII,
    GTKTERM_TERMINAL_VIEW_HEX

} GtkTermTerminalView;

/**
 * @brief The typedef for the terminal configuration.
 *
 */
typedef struct term_config {
	
	bool block_cursor;					/**< Show a block shape cursor	*/
	bool show_cursor;					/**< Show cursor in window. \todo This is not possible, so remove? */
	char char_queue;            		/**< character in queue			*/
	bool echo;               			/**< local echo 					*/
	bool auto_lf;           			/**< auto line feed				*/
	bool auto_cr;           			/**< auto return					*/
	bool timestamp;						/**< Show timestamp in output	*/
	int delay;                  		/**< end of char delay: in ms	*/
	int rows;							/**< Number of rows in terminal  */
	int columns;						/**< Number of cols in terminal  */
	int scrollback;						/**< Number of scrollback lines  */
	int show_index;						/**< Show index in output		*/
	GtkTermTerminalView view_mode;		/**< Mode to view output in		*/
	int hex_chars;						/**< Number of chars in hex mode	*/
	bool visual_bell;					/**<	Visual bell					*/
	bool esc_clear_screen;				/**< ESC key clears the screen	*/
	bool backspace_ctrl_h;				/**< Backspace sends ^H, not DEL	*/
	bool disable_shortcuts;				/**< Keyboard shortcuts off		*/
	int window_width;					/**< Saved window width, 0 = unset	*/
	int window_height;					/**< Saved window height, 0 = unset	*/
	GdkRGBA foreground_color;			/**< Terminal foreground color	*/
	GdkRGBA background_color;			/**< Terminal background color   */
	PangoFontDescription *font;			/**< Terminal Font				*/
	char *default_file;              /**< File offered first when sending or saving */

} term_config_t;

G_BEGIN_DECLS

#define GTKTERM_TYPE_TERMINAL gtkterm_terminal_get_type()
G_DECLARE_FINAL_TYPE (GtkTermTerminal, gtkterm_terminal, GTKTERM, TERMINAL, VteTerminal)
typedef struct _GtkTermTerminal GtkTermTerminal;

GtkTermTerminal *gtkterm_terminal_new (char *, GtkTerm *, GtkTermWindow *);
term_config_t *gtkterm_terminal_get_config (GtkTermTerminal *);
port_config_t *gtkterm_terminal_get_port_config (GtkTermTerminal *);
GtkTermSerialPort *gtkterm_terminal_get_serial_port (GtkTermTerminal *);
GtkTermLog *gtkterm_terminal_get_log (GtkTermTerminal *);
const char *gtkterm_terminal_get_data (GtkTermTerminal *, gsize *);
gsize gtkterm_terminal_send (GtkTermTerminal *, const char *, gsize);
void gtkterm_terminal_set_sending_file (GtkTermTerminal *, gboolean);
void gtkterm_terminal_redraw (GtkTermTerminal *);
void gtkterm_terminal_update_backspace (GtkTermTerminal *);
void gtkterm_terminal_clear_screen (GtkTermTerminal *);
void gtkterm_terminal_clear_scrollback (GtkTermTerminal *);
void gtkterm_terminal_load_section (GtkTermTerminal *, const char *);
gboolean gtkterm_terminal_save_section (GtkTermTerminal *, const char *);

G_END_DECLS

#endif // GTKTERM_TERMINAL_H