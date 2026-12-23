/************************************************************************/
/* gtkterm_config_dialog.h                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_config_dialog.c                        */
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

#ifndef GTKTERM_CONFIG_DIALOG_H
#define GTKTERM_CONFIG_DIALOG_H

#include <gtk/gtk.h>

#include "gtkterm_window.h"

void gtkterm_config_dialog_load (GtkTermWindow *);
void gtkterm_config_dialog_save (GtkTermWindow *);
void gtkterm_config_dialog_delete (GtkTermWindow *);

#endif // GTKTERM_CONFIG_DIALOG_H
