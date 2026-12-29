/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_window.h                                                   	*/
/* ----------------                                                    	*/
/*           GTKTerm Software                                          	*/
/*                      (c) Julien Schmitt                             	*/
/*                                                                     	*/
/* ------------------------------------------------------------------- 	*/
/*                                                                     	*/
/*   Purpose                                                           	*/
/*      Include file for GtkTermWindow                       			*/
/************************************************************************/

#ifndef GTKTERM_WINDOW_H
#define GTKTERM_WINDOW_H

#include <gio/gio.h>
#include <glib-object.h>
#include <glib.h>
#include <glib/gi18n.h>
#include <glib/gprintf.h>

G_BEGIN_DECLS

#define GTKTERM_TYPE_GTKTERM_WINDOW gtkterm_window_get_type ()
G_DECLARE_FINAL_TYPE (GtkTermWindow, gtkterm_window, GTKTERM, WINDOW, GtkApplicationWindow)
typedef struct _GtkTermWindow GtkTermWindow;

void create_window (GApplication *, GtkTermWindow *);
void gtkterm_show_error (GtkTermWindow *, const char *);
void gtkterm_show_info (GtkTermWindow *, const char *);
void gtkterm_window_show_status (GtkTermWindow *, const char *);
void gtkterm_window_update_statusbar (GtkTermWindow *, const char *, const char *, const char *);
void gtkterm_window_set_signals (GtkTermWindow *, unsigned int);
void gtkterm_window_show_about (GtkTermWindow *);
void gtkterm_window_show_transfer (GtkTermWindow *, gboolean);
void gtkterm_window_set_transfer_progress (GtkTermWindow *, double);
void gtkterm_window_show_hex_entry (GtkTermWindow *, gboolean);
void gtkterm_window_toggle_search (GtkTermWindow *);
void gtkterm_window_load_section (GtkTermWindow *, const char *);
void gtkterm_window_save_section (GtkTermWindow *, const char *);
struct _GtkTermTerminal *gtkterm_window_get_terminal (GtkTermWindow *);

G_END_DECLS

#endif // GTKTERM_WINDOW_H
