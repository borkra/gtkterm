/************************************************************************/
/* gtkterm_baudrates.c                                                  */
/* -------------------                                                  */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Sorted table of the standard baud rates in <termios.h>          */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
/*                                                                      */
/* This GtkTerm is free software: you can redistribute it and/or modify	*/ 
/* it under the terms of the GNU  General Public License as published  	*/
/* by the Free Software Foundation, either version 3 of the License,   	*/
/* or (at your option) any later version.							   	*/
/*																	   	*/
/* GtkTerm is distributed in the hope that it will be useful, but	   	*/
/* WITHOUT ANY WARRANTY; without even the implied warranty of 		   	*/
/* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. 			   	*/
/* See the GNU General Public License for more details.					*/
/*																		*/
/* You should have received a copy of the GNU General Public License 	*/
/* along with GtkTerm If not, see <https://www.gnu.org/licenses/>. 		*/
/*                                                                     	*/
/************************************************************************/

#include <stdlib.h>
#include <termios.h>
#include <glib.h>

#include <config.h>

#include "gtkterm_baud.h"

const GtkTermBaudrate gtkterm_baudrate_list[] = {
#include "gtkterm_baudrates.h"
};

const gsize gtkterm_baudrate_count = G_N_ELEMENTS(gtkterm_baudrate_list);
const gboolean gtkterm_speed_t_is_sane = SPEED_T_IS_SANE;

/**
 * @brief bsearch() comparison of a rate against a table entry
 *
 * @param key The rate searched for.
 *
 * @param elem The table entry.
 *
 * @return Negative, zero or positive, as the rate is lower, equal or higher.
 */
static int cmp_baud(const void *key, const void *elem)
{
	unsigned int k = *(const unsigned int *)key;
	unsigned int e = ((const GtkTermBaudrate *)elem)->baud;
	return k < e ? -1 : k > e ? 1 : 0;
}

/**
 * @brief Return the Bxxxx selector for a rate, or B0 if it is not a standard rate.
 *
 * @param baud Rate in bit/s.
 *
 * @return The selector, or B0.
 */
speed_t gtkterm_find_standard_baudrate(unsigned int baud)
{
	const GtkTermBaudrate *p = bsearch(&baud, gtkterm_baudrate_list, gtkterm_baudrate_count,
	                                   sizeof gtkterm_baudrate_list[0], cmp_baud);
	return p ? p->speed : B0;
}

/**
 * @brief Return the 0-based index of a rate in the table, or -1 if not found.
 *
 * @param baud Rate in bit/s.
 *
 * @return The index, or -1.
 */
int gtkterm_baudrate_find_index(unsigned int baud)
{
	const GtkTermBaudrate *p = bsearch(&baud, gtkterm_baudrate_list, gtkterm_baudrate_count,
	                                   sizeof gtkterm_baudrate_list[0], cmp_baud);
	return p ? (int)(p - gtkterm_baudrate_list) : -1;
}

/**
 * @brief Convert a speed_t value back to bit/s. Returns 0 if unknown.
 *
 * @param speed The Bxxxx selector.
 *
 * @return The rate in bit/s, or 0.
 */
unsigned int gtkterm_speed_t_to_baud(speed_t speed)
{
	if (gtkterm_speed_t_is_sane)
	{
		unsigned int baud = speed;
		if (baud != speed)
			baud = 0;
		return baud;
	}
	else
	{
		gsize i;

		for (i = 0; i < gtkterm_baudrate_count; i++)
		{
			if (gtkterm_baudrate_list[i].speed == speed)
				return gtkterm_baudrate_list[i].baud;
		}
		return 0;
	}
}
