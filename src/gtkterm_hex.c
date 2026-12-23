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
 * @param size Number of bytes.
 *
 * @param out The terminal output is appended here.
 *
 * @param plain The hexadecimal values only, for the log file.
 */
void gtkterm_hex_format (GtkTermHex *hex, const char *data, gsize size, GString *out, GString *plain) {
	if (hex->bytes_per_line == 0)
		hex->bytes_per_line = 16;

	for (gsize i = 0; i < size; i++) {
		unsigned char c = data[i];
		unsigned int advance = (hex->bytes_per_line - hex->column) * 3 + hex->column + 2;

		if (hex->show_index && hex->column == 0)
			g_string_append_printf (out, "%6u: ", hex->total_bytes);

		g_string_append_printf (out, "%02X ", c);
		g_string_append_printf (plain, "%02X ", c);

		/** Jump right to the character column, write it and jump back */
		g_string_append_printf (out, "\033[%uC%c\033[%uD", advance, c > 0x1F && c < 0x7F ? c : '.', advance + 1);

		if (hex->column == hex->bytes_per_line / 2 - 1)
			g_string_append (out, "- ");

		if (++hex->column >= hex->bytes_per_line) {
			g_string_append (out, "\r\n");
			hex->total_bytes += hex->bytes_per_line;
			hex->column = 0;
		}
	}
}
