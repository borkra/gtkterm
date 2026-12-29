/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_hex.h                                                        */
/* -------------                                                        */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_hex.c                                  */
/************************************************************************/

#ifndef GTKTERM_HEX_H
#define GTKTERM_HEX_H

#include <glib.h>

/**
 * @brief State of a hexadecimal dump.
 */
typedef struct {
	unsigned int bytes_per_line; /**< Number of bytes on one line			*/
	gboolean show_index;         /**< Start each line with the offset		*/
	unsigned int total_bytes;    /**< Offset of the current line				*/
	unsigned int column;         /**< Number of bytes on the current line	*/
	char line[32];               /**< Those bytes, to write the line again	*/
	unsigned int window_columns; /**< Cut lines to this width, 0 for no limit	*/

} GtkTermHex;

/** Bytes formatted by one call */
#define GTKTERM_HEX_BLOCK 4096
/** Most bytes on one line */
#define GTKTERM_HEX_MAX_WIDTH 32
/** Room for the terminal output of one block, at most 40 characters per byte */
#define GTKTERM_HEX_OUT_SIZE (GTKTERM_HEX_BLOCK * 40)
/** Room for the values of one block, "XX " per byte */
#define GTKTERM_HEX_PLAIN_SIZE (GTKTERM_HEX_BLOCK * 3 + 1)

void gtkterm_hex_reset (GtkTermHex *);
unsigned int gtkterm_hex_columns (const GtkTermHex *);
void gtkterm_hex_format (GtkTermHex *, const char *, gsize, char *, gsize *, char *, gsize *);

#endif // GTKTERM_HEX_H
