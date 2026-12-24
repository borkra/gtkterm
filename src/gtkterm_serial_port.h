/************************************************************************/
/* gtkterm_serial_port.h                                               	*/
/* ---------------------                                               	*/
/*           GTKTerm Software                                          	*/
/*                      (c) Julien Schmitt                             	*/
/*                                                                     	*/
/* ------------------------------------------------------------------- 	*/
/*                                                                     	*/
/*   Purpose                                                           	*/
/*      Include file for GtkTermSerialPort                  			*/
/*                                                                     	*/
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

#ifndef GTKTERM_SERIAL_H_
#define GTKTERM_SERIAL_H_

#include <stdbool.h>
#include "gtkterm_tx_queue.h"

/** @brief State of the port */
typedef enum {
	GTKTERM_SERIAL_PORT_OPEN,
	GTKTERM_SERIAL_PORT_CLOSE
	
} GtkTermSerialPortStatus;

/** @brief Parity of a character */
typedef enum {
	GTKTERM_SERIAL_PORT_PARITY_NONE,	
	GTKTERM_SERIAL_PORT_PARITY_EVEN,
	GTKTERM_SERIAL_PORT_PARITY_ODD

} GtkTermSerialPortParity;

/** @brief Flow control of the line */
typedef enum {
	GTKTERM_SERIAL_PORT_FLOWCONTROL_NONE,	
	GTKTERM_SERIAL_PORT_FLOWCONTROL_XON_XOFF,
	GTKTERM_SERIAL_PORT_FLOWCONTROL_RTS_CTS,
	GTKTERM_SERIAL_PORT_FLOWCONTROL_RS485_HD,	

} GtkTermSerialPortFlowControl;

/** @brief Signal lines of the port */
typedef enum {
    GTKTERM_SERIAL_PORT_CONNECTED,
    GTKTERM_SERIAL_PORT_DISCONNECTED,
    GTKTERM_SERIAL_PORT_ERROR

} GtkTermSerialPortState;

/**
 * @brief The typedef for the serial configuration.
 *
 */
typedef struct port_config {

	char *port;	/**< Device of the port */
	long int baudrate;              			/**< 300 - 600 - 1200 - ... - 2000000 								*/
	int bits;                   				/**< 5 - 6 - 7 - 8													*/
	int stopbits;                   			/**< 1 - 2															*/
	GtkTermSerialPortParity parity;     		/**< 0 : None, 1 : Odd, 2 : Even									*/
	GtkTermSerialPortFlowControl flow_control;  /**< 0 : None, 1 : Xon/Xoff, 2 : RTS/CTS, 3 : RS485halfduplex		*/
	int rs485_rts_time_before_transmit; 		/**< Waiting time between RTS onand start to transmit				*/
	int rs485_rts_time_after_transmit;			/**< Waiting time between end of transmit and RTS on				*/
	bool disable_port_lock;						/**< Lock the serial port to one terminal (can cause garbage if no)	*/
	bool auto_reconnect;						/**< Reopen the port when the device reappears						*/

} port_config_t;

G_BEGIN_DECLS

#define GTKTERM_TYPE_SERIAL_PORT gtkterm_serial_port_get_type ()
G_DECLARE_FINAL_TYPE (GtkTermSerialPort, gtkterm_serial_port, GTKTERM, SERIAL_PORT, GObject)
typedef struct _GtkTermSerialPort GtkTermSerialPort;

GtkTermSerialPort *gtkterm_serial_port_new (port_config_t *);

/** Global functions */
void gtkterm_serial_port_get_string (GtkTermSerialPort *, char *, size_t);
GtkTermSerialPortState gtkterm_serial_port_get_status (GtkTermSerialPort *);
unsigned int gtkterm_serial_port_get_signals (GtkTermSerialPort *);
GError *gtkterm_serial_port_get_error (GtkTermSerialPort *);
void gtkterm_serial_port_reopen (GtkTermSerialPort *);
void gtkterm_serial_port_set_open (GtkTermSerialPort *, gboolean);
void gtkterm_serial_port_set_signals (GtkTermSerialPort *, unsigned int);
gboolean gtkterm_serial_port_send_break (GtkTermSerialPort *);
GtkTermTxQueue *gtkterm_serial_port_get_tx_queue (GtkTermSerialPort *);

extern const char GtkTermSerialPortStateString [][DEFAULT_STRING_LEN];

G_END_DECLS

#endif // GTKTERM_SERIAL_H
