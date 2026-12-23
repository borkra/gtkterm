/************************************************************************/
/* gtkterm_baud.c                                                       */
/* --------------                                                       */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Serial port baud rate setting (termios2, cfsetobaud, POSIX)     */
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

/*   <linux/termios.h> conflicts with <termios.h>, hence this is a      */
/*   separate file. One of three implementations is selected by meson.  */

#include <errno.h>

#include <config.h>

#define CHK(x) do { if (x) return 0; } while (0)

#ifdef HAVE_CFSETOBAUD

#include "gtkterm_baud.h"

/**
 * @brief Set the baud rate of an open serial port.
 *
 * Call this after tcsetattr(): it only changes the speed. A struct termios
 * read before this call is no longer valid after it.
 *
 * @param baud The requested rate in bit/s.
 *
 * @param port_fd File descriptor of the serial port.
 *
 * @return The rate reported by the system, or 0 on error.
 */
unsigned int gtkterm_set_port_baudrate(unsigned int baud, int port_fd)
{
	struct termios tio;

	CHK(tcgetattr(port_fd, &tio));
	CHK(cfsetobaud(&tio, baud));
	CHK(cfsetibaud(&tio, baud));
	CHK(tcsetattr(port_fd, TCSANOW, &tio));
	CHK(tcgetattr(port_fd, &tio));
	return cfgetobaud(&tio);
}

#elif defined(HAVE_LINUX_TERMIOS2)

/* <asm/termbits.h> supplies struct termios2, BOTHER, CBAUD and CIBAUD, and
 * <sys/ioctl.h> supplies ioctl() and the TCGETS2/TCSETS2 numbers. The kernel
 * header must come first: those numbers depend on struct termios2 on some
 * architectures. <linux/termios.h> and glibc's <termios.h> cannot be used here,
 * as both redefine types from the other headers. */
#include <asm/termbits.h>
#include <sys/ioctl.h>

#define NO_TERMIOS
#include "gtkterm_baud.h"

#ifndef CIBAUD
# define CIBAUD (CBAUD << 16)	/* Missing input-speed field on some arches */
#endif
#ifndef IBSHIFT
# define IBSHIFT 16		/* CIBAUD = CBAUD << IBSHIFT (input-speed offset) */
#endif

/* A few C libraries expose the "use c_ispeed/c_ospeed" flag as __BOTHER
 * rather than BOTHER.  Resolve it once into a constant instead of redefining
 * the macro, so an existing BOTHER definition is never clobbered. */
#if defined(BOTHER)
static const tcflag_t OTHER_BAUD = BOTHER;
#else
static const tcflag_t OTHER_BAUD = __BOTHER;
#endif

/**
 * @brief Set the baud rate of an open serial port.
 *
 * Call this after tcsetattr(): it only changes the speed. A struct termios
 * read before this call is no longer valid after it.
 *
 * @param baud The requested rate in bit/s.
 *
 * @param port_fd File descriptor of the serial port.
 *
 * @return The rate reported by the system, or 0 on error.
 */
unsigned int gtkterm_set_port_baudrate(unsigned int baud, int port_fd)
{
	struct termios2 tio;
	speed_t std = gtkterm_find_standard_baudrate(baud);

	CHK(ioctl(port_fd, TCGETS2, &tio));

	tio.c_cflag &= ~(CBAUD | CIBAUD);
	if (std != B0)
		/* Standard rate: use the matching Bxxxx selector, understood by
		 * every driver.  BOTHER is reserved for non-standard rates that
		 * cannot be expressed as a Bxxxx constant. */
		tio.c_cflag |= std | ((tcflag_t)std << IBSHIFT);
	else
		tio.c_cflag |= OTHER_BAUD;
	tio.c_ispeed = tio.c_ospeed = baud;

	CHK(ioctl(port_fd, TCSETS2, &tio));
	CHK(ioctl(port_fd, TCGETS2, &tio));

	/* Report the actual speed the kernel applied; the caller validates it
	 * against the requested rate.  Do NOT additionally require CBAUD==BOTHER:
	 * for a standard rate (e.g. 115200) many drivers normalise CBAUD back to
	 * the matching Bxxxx selector, which is still success. */
	return tio.c_ospeed;
}

#else  /* No baud_t interface, not Linux */

#include "gtkterm_baud.h"

/**
 * @brief Set the baud rate of an open serial port.
 *
 * Call this after tcsetattr(): it only changes the speed. A struct termios
 * read before this call is no longer valid after it.
 *
 * @param baud The requested rate in bit/s.
 *
 * @param port_fd File descriptor of the serial port.
 *
 * @return The rate reported by the system, or 0 on error.
 */
unsigned int gtkterm_set_port_baudrate(unsigned int baud, int port_fd)
{
	struct termios tio;
	speed_t speed;

	if (gtkterm_speed_t_is_sane)
	{
		speed = baud;

		/* Check for type conversion errors */
		if (speed != baud)
			speed = B0;
	} else {
		speed = gtkterm_find_standard_baudrate(baud);
	}

	if (speed == B0)
	{
		errno = EINVAL;
		return 0;
	}

	CHK(tcgetattr(port_fd, &tio));
	CHK(cfsetospeed(&tio, speed));
	CHK(cfsetispeed(&tio, speed));
	CHK(tcsetattr(port_fd, TCSANOW, &tio));
	CHK(tcgetattr(port_fd, &tio));
	return gtkterm_speed_t_to_baud(cfgetospeed(&tio));
}

#endif
