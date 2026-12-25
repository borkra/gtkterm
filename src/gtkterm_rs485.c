/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_rs485.c                                                      */
/* ---------------                                                      */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Lets the serial driver switch RTS for half duplex. When it      */
/*      cannot, the transmit queue does it.                             */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Initial file creation                                   */
/************************************************************************/

#include <config.h>
#include <sys/ioctl.h>
#include <termios.h>
#ifdef HAVE_LINUX_SERIAL_H
#include <linux/serial.h>
#endif

#include "gtkterm_rs485.h"

/**
 * @brief Let the serial driver switch RTS, which it can time much better.
 *
 * The driver is only used when it takes the delays as they are: it limits
 * them, usually to 100 ms, and some adapters support no delay at all.
 *
 * @param driver Gets the settings to restore.
 *
 * @param fd The port.
 *
 * @param before Time between RTS on and the data (ms).
 *
 * @param after Time between the data and RTS off (ms).
 *
 * @return TRUE when the driver does the half duplex.
 */
gboolean gtkterm_rs485_driver_enable (GtkTermRs485Driver *driver, int fd, int before, int after) {
	driver->active = FALSE;

#if defined(HAVE_LINUX_SERIAL_H) && defined(TIOCSRS485)
	struct serial_rs485 config;

	if (ioctl (fd, TIOCGRS485, &config) != 0)
		return FALSE;

	driver->flags = config.flags;
	driver->before = config.delay_rts_before_send;
	driver->after = config.delay_rts_after_send;

	config.flags |= SER_RS485_ENABLED | SER_RS485_RTS_ON_SEND;
	config.flags &= ~SER_RS485_RTS_AFTER_SEND;
	config.delay_rts_before_send = before;
	config.delay_rts_after_send = after;

	if (ioctl (fd, TIOCSRS485, &config) != 0)
		return FALSE;

	/** The driver returns what it really does */
	driver->active = TRUE;
	if ((config.flags & (SER_RS485_ENABLED | SER_RS485_RTS_ON_SEND)) != (SER_RS485_ENABLED | SER_RS485_RTS_ON_SEND) ||
		config.delay_rts_before_send != (guint32) before || config.delay_rts_after_send != (guint32) after)
		gtkterm_rs485_driver_restore (driver, fd);
#endif

	return driver->active;
}

/**
 * @brief Put back the settings the driver had.
 *
 * @param driver The saved settings.
 *
 * @param fd The port.
 */
void gtkterm_rs485_driver_restore (GtkTermRs485Driver *driver, int fd) {
	if (!driver->active)
		return;

#if defined(HAVE_LINUX_SERIAL_H) && defined(TIOCSRS485)
	struct serial_rs485 config;

	/** Keeps the fields which were not changed, like the termination */
	if (ioctl (fd, TIOCGRS485, &config) == 0) {
		config.flags = driver->flags;
		config.delay_rts_before_send = driver->before;
		config.delay_rts_after_send = driver->after;
		ioctl (fd, TIOCSRS485, &config);
	}
#endif

	driver->active = FALSE;
}
