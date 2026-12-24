/************************************************************************/
/* macros.h                                                             */
/* --------                                                             */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for macros.c                                       */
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

#ifndef MACROS_H
#define MACROS_H

#include <glib.h>
#include <gdk/gdk.h>

/**
 * @brief A key combination and the text it sends.
 */
typedef struct
{
	char *shortcut;		//!< Shortcut of the macro, in accelerator notation
	char *action;		//!< Text to send, with C style escapes
	char *data;			//!< Bytes to send, cached by gtkterm_macros_set()
	gsize length;		//!< Number of bytes, which may include zeros
}
macro_t;

int macro_count (void);
void gtkterm_macros_set (const macro_t *, int);
void gtkterm_macros_load (GKeyFile *, const char *);
void gtkterm_macros_store (GKeyFile *, const char *);
const macro_t *gtkterm_macros_find (guint, GdkModifierType);

extern macro_t *macros;

#endif // MACROS_H
