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
 * @brief Move the cursor to the right.
 *
 * @param out Where to write.
 *
 * @param columns Number of columns, 1 to 999.
 *
 * @return The end of the output.
 */
static inline char *put_jump (char *out, unsigned int columns) {
	out = put (out, "\033[");

	if (columns >= 100)
		*out++ = '0' + columns / 100 % 10;
	if (columns >= 10)
		*out++ = '0' + columns / 10 % 10;
	*out++ = '0' + columns % 10;
	*out++ = 'C';

	return out;
}

/**
 * @brief Format data for the terminal.
 *
 * The hexadecimal values are written on the left, the characters on the right
 * so a line can be completed by a later call. A full line is written from left
 * to right. A part of a line needs the cursor to move to the characters and back.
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
	char *o = out;
	char *p = plain;

	g_return_if_fail (size <= GTKTERM_HEX_BLOCK);

	if (hex->bytes_per_line == 0)
		hex->bytes_per_line = 16;

	/** A dash and two more columns of characters follow the first half */
	unsigned int width = hex->bytes_per_line;
	unsigned int half = width / 2;

	for (gsize i = 0; i < size; ) {
		unsigned int first = hex->column;
		unsigned int count = MIN (size - i, width - first);
		unsigned int end = first + count;

		if (hex->show_index && first == 0)
			o += g_snprintf (o, GTKTERM_HEX_OUT_SIZE - (o - out), "%6u: ", hex->total_bytes);

		for (unsigned int column = first; column < end; column++) {
			unsigned char c = data[i + column - first];

			*p++ = *o++ = digits[c >> 4];
			*p++ = *o++ = digits[c & 0x0F];
			*p++ = *o++ = ' ';

			if (half != 0 && column == half - 1) {
				*o++ = '-';
				*o++ = ' ';
			}
		}

		/** A full line is written from left to right, without moving the cursor */
		gboolean full = first == 0 && end == width;

		/** Where the cursor is, and the column of the first character */
		unsigned int cursor = 3 * end + (half != 0 && end >= half ? 2 : 0);
		unsigned int start = 3 * width + 5 + first + (half != 0 && first >= half ? 2 : 0);

		if (full) {
			/** Without wrapping, a narrow window cuts the characters off */
			o = put (o, "\033[?7l");
			memset (o, ' ', start - cursor);
			o += start - cursor;
		} else {
			/** Without wrapping, a narrow window cannot break the following lines */
			o = put (o, "\0337\033[?7l");
			o = put_jump (o, start - cursor);
		}

		for (unsigned int column = first; column < end; column++) {
			unsigned char c = data[i + column - first];

			/** Skip the two columns under the dash */
			if (half != 0 && column == half && column != first) {
				if (full) {
					*o++ = ' ';
					*o++ = ' ';
				} else {
					o = put_jump (o, 2);
				}
			}
			*o++ = c > 0x1F && c < 0x7F ? c : '.';
		}

		o = put (o, full ? "\033[?7h" : "\0338\033[?7h");

		i += count;
		hex->column = end;
		if (end == width) {
			o = put (o, "\r\n");
			hex->total_bytes += width;
			hex->column = 0;
		}
	}

	*out_length = o - out;
	*plain_length = p - plain;
}
