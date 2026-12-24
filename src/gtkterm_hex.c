/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_hex.c                                                        */
/* -------------                                                        */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Formats received data as a hexadecimal dump                     */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
/************************************************************************/

#include "gtkterm_hex.h"

/**
 * @brief Start a new dump.
 *
 * @param hex The dump state.
 */
void gtkterm_hex_reset (GtkTermHex *hex) {
	hex->total_bytes = 0;
	hex->column = 0;
}

/**
 * @brief Format data for the terminal.
 *
 * The hexadecimal values are written on the left, the characters on the right
 * using cursor movements, so a line can be completed by a later call.
 *
 * @param hex The dump state.
 *
 * @param data The bytes to format.
 *
 * @param size Number of bytes, at most GTKTERM_HEX_BLOCK.
 *
 * @param out Terminal output, GTKTERM_HEX_OUT_SIZE bytes.
 *
 * @param out_length Returns the number of bytes in out.
 *
 * @param plain The hexadecimal values only, for the log file, GTKTERM_HEX_PLAIN_SIZE bytes.
 *
 * @param plain_length Returns the number of bytes in plain.
 */
void gtkterm_hex_format (GtkTermHex *hex, const char *data, gsize size, char *out, gsize *out_length,
						 char *plain, gsize *plain_length) {
	gsize o = 0;
	gsize p = 0;

	g_return_if_fail (size <= GTKTERM_HEX_BLOCK);

	if (hex->bytes_per_line == 0)
		hex->bytes_per_line = 16;

	for (gsize i = 0; i < size; i++) {
		unsigned char c = data[i];
		unsigned int advance = (hex->bytes_per_line - hex->column) * 3 + hex->column + 2;

		if (hex->show_index && hex->column == 0)
			o += g_snprintf (out + o, GTKTERM_HEX_OUT_SIZE - o, "%6u: ", hex->total_bytes);

		o += g_snprintf (out + o, GTKTERM_HEX_OUT_SIZE - o, "%02X ", c);
		p += g_snprintf (plain + p, GTKTERM_HEX_PLAIN_SIZE - p, "%02X ", c);

		/** Jump right to the character column, write it and jump back */
		o += g_snprintf (out + o, GTKTERM_HEX_OUT_SIZE - o, "\033[%uC%c\033[%uD",
						 advance, c > 0x1F && c < 0x7F ? c : '.', advance + 1);

		if (hex->column == hex->bytes_per_line / 2 - 1)
			o += g_snprintf (out + o, GTKTERM_HEX_OUT_SIZE - o, "- ");

		if (++hex->column >= hex->bytes_per_line) {
			o += g_snprintf (out + o, GTKTERM_HEX_OUT_SIZE - o, "\r\n");
			hex->total_bytes += hex->bytes_per_line;
			hex->column = 0;
		}
	}

	*out_length = o;
	*plain_length = p;
}
