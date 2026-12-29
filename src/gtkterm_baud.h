/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_baud.h                                                       */
/* --------------                                                       */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for the serial port baud rate functions            */
/************************************************************************/

#ifndef GTKTERM_BAUD_H
#define GTKTERM_BAUD_H

#include <glib.h>
/** gtkterm_baud.c gets these types from <linux/termios.h>, which clashes with <termios.h> */
#ifndef NO_TERMIOS
#include <termios.h>
#endif

/**
 * @brief A baud rate with its matching termios speed selector.
 */
typedef struct {
	unsigned int baud; /**< Rate in bit/s								*/
	speed_t speed;     /**< The Bxxxx constant for this rate			*/

} GtkTermBaudrate;

extern const GtkTermBaudrate gtkterm_baudrate_list[]; /**< Sorted by rate	*/
extern const gsize gtkterm_baudrate_count;
extern const gboolean gtkterm_speed_t_is_sane; /**< Bxxxx == xxxx	*/

speed_t gtkterm_find_standard_baudrate (unsigned int);
int gtkterm_baudrate_find_index (unsigned int);
unsigned int gtkterm_speed_t_to_baud (speed_t);
unsigned int gtkterm_set_port_baudrate (unsigned int, int);

#endif // GTKTERM_BAUD_H
