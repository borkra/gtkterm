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

#include <string.h>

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

/** Digits of the hexadecimal values */
static const char digits[] = "0123456789ABCDEF";

/**
 * @brief Append a string.
 *
 * @param out Where to write.
 *
 * @param text The string.
 *
 * @return The end of the output.
 */
static inline char *put (char *out, const char *text) {
	gsize length = strlen (text);

	memcpy (out, text, length);

	return out + length;
}

/**
 * @brief Format data for the terminal.
 *
 * The hexadecimal values are written on the left, the characters on the right.
 * A line which is not full is written again, as a whole, when more data comes.
 * Each line is cut to the width of the window, so it stays on one row.
 *
 * @param hex The dump state.
 *
 * @param data The bytes to format.
 *
 * @param size Number of bytes, at most GTKTERM_HEX_BLOCK.
 *
 * @param out Terminal output, GTKTERM_HEX_OUT_SIZE bytes.
 *
 * @param out_length Set to the length of the terminal output.
 *
 * @param plain The hexadecimal values only, for the log file, GTKTERM_HEX_PLAIN_SIZE bytes.
 *
 * @param plain_length Set to the length of the values.
 */
void gtkterm_hex_format (GtkTermHex *hex, const char *data, gsize size, char *out, gsize *out_length,
						 char *plain, gsize *plain_length) {
	char *o = out;
	char *p = plain;

	g_return_if_fail (size <= GTKTERM_HEX_BLOCK);

	if (hex->bytes_per_line == 0 || hex->bytes_per_line > GTKTERM_HEX_MAX_WIDTH)
		hex->bytes_per_line = 16;

	/** A dash and two more columns of characters follow the first half */
	unsigned int width = hex->bytes_per_line;
	unsigned int half = width / 2;

	o = put (o, "\033[?7l");
	if (hex->column != 0)
		*o++ = '\r';

	for (gsize i = 0; i < size; ) {
		unsigned int first = hex->column;
		unsigned int count = MIN (size - i, width - first);
		unsigned int end = first + count;

		memcpy (hex->line + first, data + i, count);

		/** Every character written from here takes one column */
		char *line = o;

		if (hex->show_index)
			o += g_snprintf (o, GTKTERM_HEX_OUT_SIZE - (o - out), "%6u: ", hex->total_bytes);

		for (unsigned int column = 0; column < end; column++) {
			unsigned char c = hex->line[column];
			char value[] = { digits[c >> 4], digits[c & 0x0F], ' ' };

			memcpy (o, value, sizeof value);
			o += sizeof value;

			/** The log gets each value only once */
			if (column >= first) {
				memcpy (p, value, sizeof value);
				p += sizeof value;
			}

			if (half != 0 && column == half - 1) {
				*o++ = '-';
				*o++ = ' ';
			}
		}

		/** Where the cursor is, and the column of the characters */
		unsigned int cursor = 3 * end + (half != 0 && end >= half ? 2 : 0);
		unsigned int start = 3 * width + 5;

		memset (o, ' ', start - cursor);
		o += start - cursor;

		for (unsigned int column = 0; column < end; column++) {
			unsigned char c = hex->line[column];

			/** Skip the two columns under the dash */
			if (half != 0 && column == half) {
				*o++ = ' ';
				*o++ = ' ';
			}
			*o++ = c > 0x1F && c < 0x7F ? c : '.';
		}

		if (hex->window_columns != 0 && o - line > (ptrdiff_t) hex->window_columns)
			o = line + hex->window_columns;

		i += count;
		hex->column = end;
		if (end == width) {
			o = put (o, "\r\n");
			hex->total_bytes += width;
			hex->column = 0;
		} else {
			/** Leave the cursor after the last value */
			o += g_snprintf (o, GTKTERM_HEX_OUT_SIZE - (o - out), "\033[%uG",
							 cursor + (hex->show_index ? 8 : 0) + 1);
		}
	}

	*out_length = o - out;
	*plain_length = p - plain;
}

/**
 * @brief Number of terminal columns a full line needs.
 *
 * @param hex The dump state.
 *
 * @return The number of columns.
 */
unsigned int gtkterm_hex_columns (const GtkTermHex *hex) {
	return 4 * hex->bytes_per_line + 7 + (hex->show_index ? 8 : 0);
}
