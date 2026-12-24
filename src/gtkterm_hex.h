/************************************************************************/
/* gtkterm_hex.h                                                        */
/* -------------                                                        */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_hex.c                                  */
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

#ifndef GTKTERM_HEX_H
#define GTKTERM_HEX_H

#include <glib.h>

/**
 * @brief State of a hexadecimal dump.
 */
typedef struct {
	unsigned int bytes_per_line;	/**< Number of bytes on one line			*/
	gboolean show_index;			/**< Start each line with the offset		*/
	unsigned int total_bytes;		/**< Offset of the current line				*/
	unsigned int column;			/**< Number of bytes on the current line	*/

} GtkTermHex;

/** Bytes formatted by one call */
#define GTKTERM_HEX_BLOCK 128
/** Room for the terminal output of one block, at most 40 characters per byte */
#define GTKTERM_HEX_OUT_SIZE (GTKTERM_HEX_BLOCK * 40)
/** Room for the values of one block, "XX " per byte */
#define GTKTERM_HEX_PLAIN_SIZE (GTKTERM_HEX_BLOCK * 3 + 1)

void gtkterm_hex_reset (GtkTermHex *);
void gtkterm_hex_format (GtkTermHex *, const char *, gsize, char *, gsize *, char *, gsize *);

#endif // GTKTERM_HEX_H
