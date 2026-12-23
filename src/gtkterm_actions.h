/************************************************************************/
/* gtkterm_actions.h                                                    */
/* -----------------                                                    */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_actions.c                              */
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
/************************************************************************/

#ifndef GTKTERM_ACTIONS_H
#define GTKTERM_ACTIONS_H

#include <gtk/gtk.h>

#include "gtkterm_window.h"

void gtkterm_actions_add (GtkTermWindow *);
void gtkterm_actions_update (GtkTermWindow *);
void gtkterm_actions_set_accels (GtkApplication *, gboolean);

#endif // GTKTERM_ACTIONS_H
