/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_rs485.h                                                      */
/* ---------------                                                      */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_rs485.c                                */
/************************************************************************/

#ifndef GTKTERM_RS485_H
#define GTKTERM_RS485_H

#include <glib.h>

/** Settings the driver had before GtkTerm switched it to half duplex */
typedef struct {
	gboolean active;		/**< The driver switches RTS itself		*/
	guint32 flags;			/**< Saved flags						*/
	guint32 before;			/**< Saved delay before sending (ms)	*/
	guint32 after;			/**< Saved delay after sending (ms)		*/
} GtkTermRs485Driver;

gboolean gtkterm_rs485_driver_enable (GtkTermRs485Driver *, int, int, int);
void gtkterm_rs485_driver_restore (GtkTermRs485Driver *, int);


#endif // GTKTERM_RS485_H
