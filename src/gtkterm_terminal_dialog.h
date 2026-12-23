/************************************************************************/
/* gtkterm_terminal_dialog.h                                            */
/* -------------------------                                            */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Terminal settings dialog (font, colors, cursor, scrollback)     */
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
/*                                                                      */
/************************************************************************/

#ifndef GTKTERM_TERMINAL_DIALOG_H
#define GTKTERM_TERMINAL_DIALOG_H

#include <gtk/gtk.h>

#include "gtkterm_terminal.h"

G_BEGIN_DECLS

void gtkterm_terminal_dialog_show (GtkWindow *, GtkTermTerminal *);

G_END_DECLS

#endif // GTKTERM_TERMINAL_DIALOG_H
