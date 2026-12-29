/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_terminal_dialog.h                                            */
/* -------------------------                                            */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Terminal settings dialog (font, colors, cursor, scrollback,     */
/*      theme)                                                          */
/************************************************************************/

#ifndef GTKTERM_TERMINAL_DIALOG_H
#define GTKTERM_TERMINAL_DIALOG_H

#include <gtk/gtk.h>

#include "gtkterm_terminal.h"

G_BEGIN_DECLS

void gtkterm_terminal_dialog_show (GtkWindow *, GtkTermTerminal *);
void gtkterm_apply_theme (GtkTermTheme);

G_END_DECLS

#endif // GTKTERM_TERMINAL_DIALOG_H
