/************************************************************************/
/* gtkterm_serial_port.c                                               	*/
/* ---------------------                                               	*/
/*           GTKTerm Software                                          	*/
/*                      (c) Julien Schmitt                             	*/
/*                                                                     	*/
/* ------------------------------------------------------------------- 	*/
/*                                                                     	*/
/*   Purpose                                                           	*/
/*      Serial port access functions                                   	*/
/*                                                                     	*/
/*   ChangeLog                                                         	*/
/*		- 2.0	 : Port to Gtk4											*/
/*      - 0.99.7 : Removed auto crlf stuff - (use macros instead)      	*/
/*      - 0.99.5 : changed all calls to strerror() by strerror_utf8()  	*/
/*      - 0.99.2 : Internationalization                                	*/
/*      - 0.98.6 : new sendbreak() function                            	*/
/*      - 0.98.1 : lockfile implementation (based on minicom)          	*/
/*      - 0.98 : removed IOChannel                                     	*/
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

#include <gtk/gtk.h>
#include <glib.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <signal.h>
#include <string.h>
#include <errno.h>
#include <pwd.h>
#include <termios.h>
#include <fcntl.h>

#include <stdio.h>
#include <stdbool.h>
#include <unistd.h>
#include <config.h>
#include <stdlib.h>
#include <glib/gi18n.h>
#include <glib/gprintf.h>
#include <glib-unix.h>
#include <gio/gio.h>
#include <gio-unix-2.0/gio/gunixinputstream.h> 
#include <gio-unix-2.0/gio/gunixoutputstream.h> 
#include <gudev/gudev.h>

#include "gtkterm.h"
#include "gtkterm_serial_port.h"
#include "gtkterm_baud.h"
#include "gtkterm_modem_monitor.h"
#include "gtkterm_sleep_monitor.h"
#include "gtkterm_tx_queue.h"

const char GtkTermSerialPortStateString [][DEFAULT_STRING_LEN] = {
	N_("Connected"),
	N_("Disconnected"),
	N_("Error")
};

/** @brief State of the serial port */
typedef struct {
	GUdevClient *udev_client;			/**< The udev client for monitoring the device status 	*/
	GtkTermSleepMonitor *sleep_monitor;	/**< Reports suspend and resume							*/
	gboolean reopen_on_resume;			/**< The port was open when the system went to sleep	*/
	unsigned int usr1_source;			/**< SIGUSR1 handler									*/
	unsigned int usr2_source;			/**< SIGUSR2 handler									*/
    port_config_t *port_conf;			/**< The configuration for the serial port				*/
    struct termios port_termios;		/**< Saved port termios configuration for this port		*/
	GtkTermTxQueue *tx_queue;			/**< Queue for the data to the device					*/
    GInputStream *input_stream;			/**< The incomming stream from the device				*/
    GCancellable *cancellable;			/**< Allowing canceling async operation (reading port)	*/
	unsigned int actual_baudrate;		/**< Speed the driver reports, shown in the status	*/
    char *device_path;					/**< The device behind the port name, symlinks resolved	*/
	GtkTermModemMonitor *modem_monitor;	/**< Watches the control lines of the open port		*/

    int port_fd;						/**< The port file descriptor							*/
	int control_signals;				/**< The last serial signals (updated from the timeout)	*/
	GtkTermSerialPortState port_status;	/**< State of the serial port							*/
	GError *port_error;					/**< Last error detected on the port					*/

} GtkTermSerialPortPrivate;

/** @brief The serial port object */
struct _GtkTermSerialPort {
    GObject parent_instance;
};

/** @brief Class of the serial port */
struct _GtkTermSerialPortClass {
    GObjectClass parent_class;
};

G_DEFINE_TYPE_WITH_PRIVATE (GtkTermSerialPort, gtkterm_serial_port, G_TYPE_OBJECT)

/** @brief Properties of the serial port */
enum { 
	PROP_0, 
	PROP_PORT_CONFIG,
	PROP_PORT_STATUS,
	PROP_PORT_SIGNALS,
	N_PROPS 
};

static GParamSpec *gtkterm_serial_port_properties[N_PROPS] = {NULL};

/** Local functions */
static int gtkterm_serial_port_open (GtkTermSerialPort *, gboolean);
static void gtkterm_serial_port_open_failed (GtkTermSerialPort *, GError *, gboolean);
static int gtkterm_serial_port_close (GtkTermSerialPort *);
int gtkterm_serial_port_lock (GtkTermSerialPort *, GError **);
int gtkterm_serial_port_unlock (GtkTermSerialPort *);
void gtkterm_serial_port_set_status (GtkTermSerialPort *, GtkTermSerialPortState, GError *);
static void gtkterm_serial_port_serial_data_received (GObject *, GAsyncResult *, gpointer);

/** Data read from the port, filled again only after it has been handled */
static char receive_buffer[GTKTERM_SERIAL_PORT_RECEIVE_BUFFER_SIZE];
static gssize gtkterm_serial_port_write (const char *, gsize, gpointer);
static void gtkterm_serial_port_prepare_for_sleep (GtkTermSleepMonitor *, gboolean, gpointer);
static int gtkterm_serial_port_serial_data_transmit (GObject *, gpointer, unsigned int, gpointer);
static void gtkterm_serial_port_control_signals_read (gpointer);
static void gtkterm_serial_port_set_rts (GtkTermSerialPort *, gboolean);
void gtkterm_serial_port_set_signals (GtkTermSerialPort *, unsigned int);


static gboolean gtkterm_serial_port_handle_usr1 (gpointer);
static gboolean gtkterm_serial_port_handle_usr2 (gpointer);

/**
 * @brief Create a new serial port object.
 * 
 * This also binds the parameter to the properties of the serial port.
 * 
 * @param port_conf The section for the configuration in this terminal
 * 
 * @return The serial_port object.
 * 
 */
GtkTermSerialPort *gtkterm_serial_port_new (port_config_t *port_conf) {

    return g_object_new (GTKTERM_TYPE_SERIAL_PORT, "port_conf", port_conf, NULL);
}

/**
 * @brief Opens or closes the serial port.
 * 
 * @param self The serial port structure.
 * 
 * @param status The new status for this port
 */
static inline void gtkterm_serial_port_set(GtkTermSerialPort *self, GtkTermSerialPortStatus status) {
	if (status == GTKTERM_SERIAL_PORT_OPEN)
		gtkterm_serial_port_open (self, TRUE);
	else
		gtkterm_serial_port_close (self);	
}

/**
 * @brief Based on the action return from uevent we handle to open of close the port
 * 
 * Note: This is an inline function. Without inline it wont work!.
 * 
 * @param self Pointer to the serial port.
 * 
 * @param action The action we are performing with this device.
 */
static inline void gtkterm_serial_port_handle(GtkTermSerialPort *self, const char *action) {

	if (g_strcmp0(action, "remove") == 0)
		gtkterm_serial_port_set (self, GTKTERM_SERIAL_PORT_CLOSE);
	else if (g_strcmp0 (action, "add") == 0)
		/** The device may not be ready yet, so no error message */
		gtkterm_serial_port_open (self, FALSE);
}

/**
 * @brief Close the port before suspend and reopen it after resume.
 *
 * Built-in UARTs emit no udev event on resume, so one reconnect is tried
 * here. A USB adapter which is not back yet is opened on its udev "add".
 *
 * @param monitor The sleep monitor.
 *
 * @param going_to_sleep TRUE before suspend, FALSE after resume.
 *
 * @param user_data The GtkTermSerialPort structure.
 */
static void gtkterm_serial_port_prepare_for_sleep (GtkTermSleepMonitor *monitor G_GNUC_UNUSED,
												   gboolean going_to_sleep, gpointer user_data) {
	GtkTermSerialPort *self = GTKTERM_SERIAL_PORT (user_data);
	GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	if (going_to_sleep) {
		priv->reopen_on_resume = priv->port_fd != -1;
		if (priv->reopen_on_resume)
			gtkterm_serial_port_close (self);
	} else if (priv->reopen_on_resume) {
		/** A USB adapter may not be back yet, so no error message */
		gtkterm_serial_port_open (self, FALSE);
	}
}

/**
 * @brief Callback for the uevent signal
 * 
 * @param client The udev-client
 * 
 * @param action The action it detects
 * 
 * @param device The device.
 * 
 * @param user_data The GtkTermSerialPort structure.
 */
void gtkterm_serial_port_event_udev(GUdevClient *client G_GNUC_UNUSED, const char *action, GUdevDevice *device, gpointer user_data) {
	GtkTermSerialPort *self = GTKTERM_SERIAL_PORT(user_data);
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);	

	if (!device || !action)
		return;


	if (!g_udev_device_get_device_file(device))
		return;

	/** Check if the uevent device file matches the port of this configuration */
	const char *device_file = g_udev_device_get_device_file (device);
	g_autofree char *resolved = realpath (priv->port_conf->port, NULL);

	if (g_strcmp0 (device_file, priv->port_conf->port) != 0 &&
		g_strcmp0 (device_file, resolved) != 0 &&
		g_strcmp0 (device_file, priv->device_path) != 0)
		return;

	/** Without auto reconnect, only a port closed by suspend is reopened */
	if (g_strcmp0 (action, "add") == 0 && !priv->port_conf->auto_reconnect && !priv->reopen_on_resume)
		return;

	gtkterm_serial_port_handle (self, action);
}

/**
 * @brief Watch udev for the device and open the port if it exists.
 *
 * @param self The serial port.
 */
extern void gtkterm_serial_port_device_monitor (GtkTermSerialPort *self) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);	
	const char *const subsystems[] = {NULL, NULL};

	/** Create the udev client */
	priv->udev_client = g_udev_client_new(subsystems);

	/** A missing device is reported, as any other failure */
	gtkterm_serial_port_set (self, GTKTERM_SERIAL_PORT_OPEN);

	/** 
	 * Monitor udev devices
	 * We add self as parameter so we can access the port configuration if needed.
	 */
	g_signal_connect(G_OBJECT(priv->udev_client), "uevent", G_CALLBACK(gtkterm_serial_port_event_udev), self);
}

/**
 * @brief Set the terminal attributes from the port settings.
 *
 * @param self The serial port.
 *
 * @param termios_p Attributes to change.
 */
static void gtkterm_serial_port_config (GtkTermSerialPort *self,
                                    struct termios *termios_p) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	/** The speed is set separately, see gtkterm_set_port_baudrate() */
	termios_p->c_cflag &= ~(CSIZE | PARENB | PARODD | CSTOPB | CRTSCTS | CLOCAL);

    switch (priv->port_conf->bits) {
		case 5:
			termios_p->c_cflag |= CS5;
			break;
		case 6:
			termios_p->c_cflag |= CS6;
			break;
		case 7:
			termios_p->c_cflag |= CS7;
			break;
		case 8:
			termios_p->c_cflag |= CS8;
			break;
		default:
			g_assert_not_reached ();
    }

    switch (priv->port_conf->parity) {
		case GTKTERM_SERIAL_PORT_PARITY_NONE:
			// Nothing to set
			break;			
		case GTKTERM_SERIAL_PORT_PARITY_ODD:
			termios_p->c_cflag |= PARODD | PARENB;
			break;			
		case GTKTERM_SERIAL_PORT_PARITY_EVEN:
			termios_p->c_cflag |= PARENB;
			break;
		default:
			break;
    }

    if (priv->port_conf->stopbits == 2)
        termios_p->c_cflag |= CSTOPB;

	/** set control / enable receiver */
    termios_p->c_cflag |= CREAD;
	/** ignore break and framing errors */
    termios_p->c_iflag = IGNPAR | IGNBRK;

    switch (priv->port_conf->flow_control) {
		case GTKTERM_SERIAL_PORT_FLOWCONTROL_XON_XOFF:
			termios_p->c_iflag |= IXON | IXOFF;
			break;
		case GTKTERM_SERIAL_PORT_FLOWCONTROL_RTS_CTS:
			termios_p->c_cflag |= CRTSCTS;
			break;
		case GTKTERM_SERIAL_PORT_FLOWCONTROL_RS485_HD:
		default:
			termios_p->c_cflag |= CLOCAL;
			break;
    }

	/** clear output and local mode */
    termios_p->c_oflag = 0;
    termios_p->c_lflag = 0;

    termios_p->c_cc[VTIME] = 0;	 /**< Timeout in deciseconds for noncanonical read 	*/
    termios_p->c_cc[VMIN] = 1;	 /**< Minimal characters for noncanonical read 		*/
}

/**
 * @brief Report that the port could not be opened.
 *
 * @param self The serial port.
 *
 * @param error Why, ownership is taken.
 *
 * @param show FALSE to only show the port as disconnected.
 */
static void gtkterm_serial_port_open_failed (GtkTermSerialPort *self, GError *error, gboolean show) {
	if (show) {
		gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_ERROR, error);
	} else {
		g_debug ("%s", error->message);
		g_error_free (error);
		gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_DISCONNECTED, NULL);
	}
}

/**
 * @brief Connects to the serial port.
 *
 * The settings for this port will be set. If needed port will be locked.
 *
 * @param self The configuration class.
 *
 * @param show_errors FALSE to stay silent on failure, for automatic reconnects.
 * A port locked by another program is reported anyway.
 *
 * @return The result of the operation.
 */
static int gtkterm_serial_port_open (GtkTermSerialPort *self, gboolean show_errors) {
	GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private(self);	
    struct termios termios_p;
    GError *error = NULL;

	/** udev "add", resume and SIGUSR1 may ask for a port which is open already */
	if (priv->port_fd != -1)
		return true;

	/** Handle to cancel async read operaton */

    priv->port_fd = open (priv->port_conf->port, O_RDWR | O_NOCTTY | O_NDELAY);
    if (priv->port_fd == -1) {
        error = g_error_new (G_IO_ERROR,
                             g_io_error_from_errno (errno),
                             _ ("Cannot open %s: %s"),
                             priv->port_conf->port,
                             g_strerror (errno));

        gtkterm_serial_port_open_failed (self, error, show_errors);
        return false;
    }

	if (!isatty (priv->port_fd)) {
		error = g_error_new (G_IO_ERROR, G_IO_ERROR_FAILED,
							 _ ("%s is not a valid serial port"), priv->port_conf->port);
		close (priv->port_fd);
		priv->port_fd = -1;
		gtkterm_serial_port_open_failed (self, error, show_errors);
		return false;
	}

	/** Remember the device, a symlink is gone already when it is unplugged */
	g_free (priv->device_path);
	priv->device_path = realpath (priv->port_conf->port, NULL);

	/** get termios for the file descriptor */
    tcgetattr (priv->port_fd, &termios_p);
	/** And back it up */
    memcpy (&(priv->port_termios), &termios_p, sizeof (struct termios));

	/** Lock the port */
    if (gtkterm_serial_port_lock (self, &error)) {
        gtkterm_serial_port_close (self);
        gtkterm_serial_port_open_failed (self, error, TRUE);

        return false;
    }

    gtkterm_serial_port_config (self, &termios_p);

	/** Set the created termios to the file descriptor */
    tcsetattr (priv->port_fd, TCSANOW, &termios_p);

	/** Allow 1/3 bit time of error at the end of the first stop bit */
	unsigned int baud = priv->port_conf->baudrate;
	unsigned int margin = baud / (3U * (2U + priv->port_conf->bits +
						(priv->port_conf->parity != GTKTERM_SERIAL_PORT_PARITY_NONE)));
	unsigned int actual = gtkterm_set_port_baudrate (baud, priv->port_fd);

	if (actual == 0 || actual + margin < baud || actual > baud + margin) {
		error = g_error_new (G_IO_ERROR, G_IO_ERROR_FAILED,
							 _ ("Unable to set baud rate %u"), baud);
		gtkterm_serial_port_close (self);
		gtkterm_serial_port_open_failed (self, error, show_errors);

		return false;
	}

	/** Flush the in- output data which is not written/read */
	priv->actual_baudrate = actual;

    tcflush (priv->port_fd, TCIOFLUSH);

	/** Set the streams for communicating with the device */
    priv->input_stream = g_unix_input_stream_new (priv->port_fd, FALSE);
    priv->cancellable = g_cancellable_new ();
    gtkterm_tx_queue_attach (priv->tx_queue, priv->port_fd, gtkterm_serial_port_write, self);

    g_input_stream_read_async (priv->input_stream,
                                     receive_buffer,
                                     sizeof receive_buffer,
                                     G_PRIORITY_DEFAULT,
                                     priv->cancellable,
                                     gtkterm_serial_port_serial_data_received,
                                     self);

	/** Ports without control lines, like pseudo terminals, are not watched */
	/** Unknown, so the first reading is shown */
	priv->control_signals = -1;
	int lines;
	if (ioctl (priv->port_fd, TIOCMGET, &lines) == 0) {
		priv->modem_monitor = gtkterm_modem_monitor_new (priv->port_fd,
														 gtkterm_serial_port_control_signals_read,
														 self);
		gtkterm_serial_port_control_signals_read (self);
	}

    priv->reopen_on_resume = FALSE;
    gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_CONNECTED, NULL);

    return true;
}

/**
 * @brief Closes the serial port.
 * 
 * It check is there is an open port and if yes it closes the port.
 * Port will also be unlocked (if locked).
 * 
 * @param self The Serial Port structure.
 * 
 * @return int Result of the operation
 */
static int gtkterm_serial_port_close (GtkTermSerialPort *self) {
	GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private(self);	
	
	if(priv->port_fd != -1) {

		/** The monitor uses the descriptor, so it goes first */
		g_clear_pointer (&priv->modem_monitor, gtkterm_modem_monitor_free);

		/** Drop pending data while the port is still open */
		gtkterm_tx_queue_detach (priv->tx_queue);

		/** Set the saved termios back to the port */
		tcsetattr(priv->port_fd , TCSANOW, &priv->port_termios);

		/** Flush input and output data */
		tcflush(priv->port_fd , TCOFLUSH);
		tcflush(priv->port_fd, TCIFLUSH);

        if (priv->cancellable != NULL) {
            g_cancellable_cancel (priv->cancellable);
            g_clear_object (&priv->cancellable);
        }

		/** Unlock the port */
		gtkterm_serial_port_unlock (self);

		/** Close streams and port **/
        /** close() may run before the streams exist, e.g. when locking fails */
        if (priv->input_stream != NULL)
            g_input_stream_close (priv->input_stream, NULL, NULL);
        g_clear_object (&priv->input_stream);
		close(priv->port_fd);
		priv->port_fd = -1;
	}

    gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_DISCONNECTED, NULL);

	return true;
}

/**
 * @brief Convert port config to a string.
 * 
 * This is used for setting the configuration in the statusbar and window title.
 * 
 * @param self The SerialPort structure
 * 
 * @param msg Returns the port configuration as string.
 *
 * @param size Size of msg.
 */
void gtkterm_serial_port_get_string (GtkTermSerialPort *self, char *msg, size_t size)
{
	char parity;
	GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private(self);	

	if(priv->port_fd == -1)	{
		g_strlcpy (msg, _("No open port"), size);
	} else {
		// 0: none, 1: odd, 2: even
		switch(priv->port_conf->parity)
		{
			case GTKTERM_SERIAL_PORT_PARITY_NONE:
				parity = 'N';
				break;
			case GTKTERM_SERIAL_PORT_PARITY_ODD:
				parity = 'O';
				break;
			case GTKTERM_SERIAL_PORT_PARITY_EVEN:
				parity = 'E';
				break;
			default:
				parity = 'N';
		}

		/* "GtkTerm: device  baud-bits-parity-stopbits"  */
		g_snprintf (msg, size, "%.15s  %u-%d-%c-%d",
		                      priv->port_conf->port,
		                      priv->actual_baudrate,
		                      priv->port_conf->bits,
		                      parity,
		                      priv->port_conf->stopbits
		                     );
	}
}

/**
 * @brief  Connect callback functions to signals.
 *
 * The callback functions performs the operation on the keyfile or configuration.
 *
 * @param object The configuration class object.
 *
 */
static void gtkterm_serial_port_class_constructed(GObject *object) {
	GtkTermSerialPort *self = GTKTERM_SERIAL_PORT(object);

	gtkterm_serial_port_device_monitor (self);

    g_signal_connect (self, "serial-data-transmit", G_CALLBACK(gtkterm_serial_port_serial_data_transmit), self);    

	/** Install the user signals */
	GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);
	priv->usr1_source = g_unix_signal_add(SIGUSR1, gtkterm_serial_port_handle_usr1, self);
	priv->usr2_source = g_unix_signal_add(SIGUSR2, gtkterm_serial_port_handle_usr2, self);

	priv->sleep_monitor = gtkterm_sleep_monitor_new ();
	g_signal_connect (priv->sleep_monitor, "prepare-for-sleep", G_CALLBACK (gtkterm_serial_port_prepare_for_sleep), self);	
}

/**
 * @brief get the property of the GtkTermSerialPort structure
 * 
 * This is used to update the properties. For now it is uses
 * to update the notify.
 * 
 * @param object The object.
 * 
 * @param prop_id The id of the property to get.
 * 
 * @param value The value for the property
 * 
 * @param pspec Metadata for property setting.
 * 
 */
static void gtkterm_serial_port_get_property (GObject *object,
                             unsigned int prop_id,
                             GValue *value,
                             GParamSpec *pspec)
{
    GtkTermSerialPort *self = GTKTERM_SERIAL_PORT(object);
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

    switch (prop_id) {
    	case PROP_PORT_STATUS:
        	g_value_set_int (value, priv->port_status);
        	break;

    	case PROP_PORT_SIGNALS:
        	g_value_set_int (value, priv->control_signals);
        	break;		


    	default:
        	G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

/**
 * @brief Set the property of the GtkTermSerialPort structure
 * 
 * This is used to initialize the variables when creating a new serial_port
 * 
 * @param object The object.
 * 
 * @param prop_id The id of the property to set.
 * 
 * @param value The value for the property
 * 
 * @param pspec Metadata for property setting.
 * 
 */
static void gtkterm_serial_port_set_property (GObject *object,
                             unsigned int prop_id,
                             const GValue *value,
                             GParamSpec *pspec)
{
    GtkTermSerialPort *self = GTKTERM_SERIAL_PORT(object);
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

    switch (prop_id) {
    	case PROP_PORT_CONFIG:
        	priv->port_conf = g_value_get_pointer(value);
        	break;		

    	default:
        	G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

/**
 * @brief Remote all pointers when removing the object.
 * 
 * @param object The pointer to the serial port object.
 */
static void gtkterm_serial_port_finalize (GObject *object) {
    GtkTermSerialPort *self = GTKTERM_SERIAL_PORT(object);
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	/** Nothing may call back into a freed object */
	g_clear_handle_id (&priv->usr1_source, g_source_remove);
	g_clear_handle_id (&priv->usr2_source, g_source_remove);
	g_clear_pointer (&priv->device_path, free);
	g_clear_object (&priv->sleep_monitor);
	g_clear_object (&priv->udev_client);

	/** Close port, clear error */
	gtkterm_serial_port_close (self);	
    g_clear_error (&priv->port_error);
    g_clear_object (&priv->tx_queue);

    GObjectClass *object_class = G_OBJECT_CLASS (gtkterm_serial_port_parent_class);
    object_class->finalize (object);
}

/**
 * @brief Initializing the serial_port class
 * 
 * Setting the properties and callback functions
 * 
 * @param class The serial_portclass
 * 
 */
static void gtkterm_serial_port_class_init (GtkTermSerialPortClass *class) {

  	GObjectClass *object_class = G_OBJECT_CLASS (class);
    object_class->set_property = gtkterm_serial_port_set_property;
    object_class->get_property = gtkterm_serial_port_get_property;	
	object_class->constructed = gtkterm_serial_port_class_constructed;
	object_class->finalize = gtkterm_serial_port_finalize;	

	/**
	 *  Parameters to hand over at creation of the object
	 */
  	gtkterm_serial_port_properties[PROP_PORT_CONFIG] = g_param_spec_pointer (
        "port_conf",
        "port_conf",
        "port_conf",
        G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY);

  	gtkterm_serial_port_properties[PROP_PORT_STATUS] = g_param_spec_int (
        "port-status",
        "port-status",
        "port-status",
		0,
		G_MAXINT,
		0,
        G_PARAM_READABLE| G_PARAM_STATIC_STRINGS);

  	gtkterm_serial_port_properties[PROP_PORT_SIGNALS] = g_param_spec_int (
        "port-signals",
        "port-signals",
        "port-signals",
		0,
		G_MAXINT,
		0,
        G_PARAM_READABLE| G_PARAM_STATIC_STRINGS);    				

    g_object_class_install_properties (object_class, N_PROPS, gtkterm_serial_port_properties);

    gtkterm_signals[SIGNAL_GTKTERM_SERIAL_DATA_RECEIVED] = g_signal_new ("serial-data-received",
                                                   GTKTERM_TYPE_SERIAL_PORT,
                                                   G_SIGNAL_RUN_FIRST,
                                                   0,
                                                   NULL,
                                                   NULL,
                                                   NULL,
                                                   G_TYPE_NONE,
                                                   2,
                                                   G_TYPE_POINTER,
                                                   G_TYPE_UINT);
}

/**
 * @brief Initialize the serial with the config parameters
 * 
 * @param self The port we are initializing.
 * 
 */
static void gtkterm_serial_port_init (GtkTermSerialPort *self) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	/** Not yet connected */
	priv->port_fd = -1;
	/** Unknown, so the first reading is shown */
	priv->control_signals = -1;
	priv->tx_queue = gtkterm_tx_queue_new ();
}

/**
 * @brief Unlocks the serial port
 * 
 * @param self The serial port
 * 
 * @return int The result of the lock operation.
 */
int gtkterm_serial_port_unlock (GtkTermSerialPort *self) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);
	int rc = 0;

	if (!priv->port_conf->disable_port_lock)
		rc = flock(priv->port_fd, LOCK_UN);

	return rc;
}

/**
 * @brief Locks the serial port
 * 
 * @param self The serial port
 * 
 * @param error The error occured when locking the port
 * 
 * @return int The result of the lock operation.
 */
int gtkterm_serial_port_lock (GtkTermSerialPort *self, GError **error) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);
	int rc = 0;

	if (!priv->port_conf->disable_port_lock) {
		rc = flock(priv->port_fd, LOCK_EX | LOCK_NB);

		if (rc) {
			gtkterm_serial_port_close (self);

			g_propagate_error (error, 
								g_error_new (G_IO_ERROR, g_io_error_from_errno (errno),
								_("Can't get lock on port %s: %s"), priv->port_conf->port, g_strerror (errno))
								);
		}
	}

	return rc;	
}

/**
 * @brief Set the status of the serial port
 * 
 * @param self The serial port
 * 
 * @param new_status The new status of the serial port.
 * 
 * @param error The port error to set.
 */
void gtkterm_serial_port_set_status (GtkTermSerialPort *self, GtkTermSerialPortState new_status, GError *error) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	priv->port_status = new_status;

	/** If there is a previous error, clear it */
	if (priv->port_error != NULL)
		g_error_free (priv->port_error);
	
	priv->port_error = error;

	/** Notify that we have a change on the port */
	g_object_notify(G_OBJECT(self), "port-status");		
}

/**
 * @brief Return the status of the serial port
 * 
 * @param self The serial port
 * 
 * @return GtkTermSerialPortState The status of the serial port.
 */
GtkTermSerialPortState gtkterm_serial_port_get_status (GtkTermSerialPort *self) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	return (priv->port_status);
}

/**
 * @brief Return the last error which occured.
 * 
 * @param self The serial port
 * 
 * @return GERrror The pointer to the GError struct
 */
GError *gtkterm_serial_port_get_error (GtkTermSerialPort *self) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	return (priv->port_error);
}

/**
 * @brief Write function of the transmit queue.
 *
 * If necessary the RS485 signals are set.
 *
 * @param data The data to write.
 *
 * @param length The length of the data.
 *
 * @param user_data The serial port struct.
 *
 * @return The bytes written, 0 if the port would block, -1 on error.
 */
static gssize gtkterm_serial_port_write (const char *data, gsize length, gpointer user_data) {
    GtkTermSerialPort *self = GTKTERM_SERIAL_PORT (user_data);
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);
	gboolean half_duplex = priv->port_conf->flow_control == GTKTERM_SERIAL_PORT_FLOWCONTROL_RS485_HD;
	gssize written;

	if (priv->port_fd == -1)
		return -1;

	if (half_duplex) {
		/* set RTS (start to send) */
		gtkterm_serial_port_set_rts (self, TRUE);

		if (priv->port_conf->rs485_rts_time_before_transmit > 0)
			usleep (priv->port_conf->rs485_rts_time_before_transmit * 1000);

		/** Setting RTS closes the port on failure */
		if (priv->port_fd == -1)
			return -1;
	}

	written = write (priv->port_fd, data, length);

	/** The port is non-blocking: a full kernel buffer is not an error */
	if (written == -1 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
		written = 0;

	if (written == -1) {
		GError *error = g_error_new (G_IO_ERROR, g_io_error_from_errno (errno),
									 _ ("Write failed: %s"), g_strerror (errno));

		gtkterm_serial_port_close (self);
		gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_ERROR, error);

		return -1;
	}

	if (half_duplex) {
		/** Wait till all chars are send */
		tcdrain (priv->port_fd);

		if (priv->port_conf->rs485_rts_time_after_transmit > 0)
			usleep (priv->port_conf->rs485_rts_time_after_transmit * 1000);

		/** Reset RTS (end of send, now receiving back) */
		gtkterm_serial_port_set_rts (self, FALSE);
	}

	return written;
}

/**
 * @brief Callback for signal where data is transmitted to the port
 *
 * The data is queued and sent without blocking the main loop.
 *
 * @param object Not used
 *
 * @param data The string with data to send.
 *
 * @param length The length of the string.
 *
 * @param user_data The serial port struct.
 *
 * @return int The bytes accepted for transmission
 */
static int gtkterm_serial_port_serial_data_transmit (GObject *object G_GNUC_UNUSED, gpointer data, unsigned int length, gpointer user_data) {
    GtkTermSerialPort *self = GTKTERM_SERIAL_PORT (user_data);
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	return gtkterm_tx_queue_send (priv->tx_queue, data, length);
}

/**
 * @brief Callback where data is received from the input stream.
 * 
 * Because of the async operation the listener has to restart at the end of this
 * callback. It isn't a continious loop.
 * 
 * @param source The inputstream
 * 
 * @param res The result of the async function
 * 
 * @param user_data The serial port struct.
 */
static void gtkterm_serial_port_serial_data_received (GObject *source, GAsyncResult *res, gpointer user_data) {
    GError *error = NULL;

	/** Read bytes from the inputstream */
    gssize size = g_input_stream_read_finish (G_INPUT_STREAM (source), res, &error);

	/** A cancelled read can complete after the port object is freed: don't touch it */
	if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
		g_clear_error (&error);
		return;
	}

    GtkTermSerialPort *self = GTKTERM_SERIAL_PORT (user_data);
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

    if (error != NULL) {
		/** \todo send to terminal window and show in infobar */
        g_clear_error (&error);
        gtkterm_serial_port_close (self);
        gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_DISCONNECTED, NULL);

        return;
    }

	/** Reading nothing means the device is gone */
	if (size == 0) {
		gtkterm_serial_port_close (self);
		gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_DISCONNECTED, NULL);
		return;
	}

	/** Send signal to buffer when new data is arrived */
    g_signal_emit (self, gtkterm_signals[SIGNAL_GTKTERM_SERIAL_DATA_RECEIVED], 0, receive_buffer, (unsigned int)size);

	/** Sending or a signal handler may have closed the port */
	if (priv->port_fd == -1)
		return;

	/**
	 * A file transfer may be waiting for a character from the device. Only now
	 * that the data is in the buffer, so the echo of what it sends comes after.
	 */
	gtkterm_tx_queue_data_received (priv->tx_queue, receive_buffer, size);

	/** Restart listener */
    g_input_stream_read_async (priv->input_stream,
                                     receive_buffer,
                                     sizeof receive_buffer,
                                     G_PRIORITY_DEFAULT,
                                     priv->cancellable,
                                     gtkterm_serial_port_serial_data_received,
                                     self);
}

/**
 * @brief Handles USR1 signal. It opens the port.
 * 
 * @param user_data The serial port structure. Last param when installing the signal
 * 
 * @return Continue the signal operation.
 */
static gboolean gtkterm_serial_port_handle_usr1(gpointer user_data) {
	GtkTermSerialPort *self = GTKTERM_SERIAL_PORT(user_data);

	gtkterm_serial_port_open (self, TRUE);

	return G_SOURCE_CONTINUE;
}

/**
 * @brief Handles USR2 signal. It closes the port.
 * 
 * @param user_data The serial port structure. Last param when installing the signal
 * 
 * @return Continue the signal operation.
 */
static gboolean gtkterm_serial_port_handle_usr2(gpointer user_data) {
	GtkTermSerialPort *self = GTKTERM_SERIAL_PORT(user_data);

	gtkterm_serial_port_close (self);

	return G_SOURCE_CONTINUE;
}

/**
 * @brief Set the signals for the Serial Port structure.
 * 
 * @param self The serial port structure.
 * 
 * @param param The signals for the serial port.
 */
void gtkterm_serial_port_set_signals (GtkTermSerialPort *self, unsigned int param) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);
    int stat_;

    if (priv->port_fd == -1)
        return;

	/** Get the terminal status */
    if (ioctl (priv->port_fd, TIOCMGET, &stat_) == -1) {
		GError *error = NULL;

		gtkterm_serial_port_close (self);
		error = g_error_new (G_IO_ERROR,
								g_io_error_from_errno (errno),
								_ ("Control signals read: %s"),
								g_strerror (errno));

		gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_ERROR, error);

        return;
    }

    /** Set the DTR signal */
    if (param == 0) {
        if (stat_ & TIOCM_DTR)
            stat_ &= ~TIOCM_DTR;
        else
            stat_ |= TIOCM_DTR;

		/** Failure during setting the signal */
        if (ioctl (priv->port_fd, TIOCMSET, &stat_) == -1) {
			GError *error = NULL;

			gtkterm_serial_port_close (self);
			error = g_error_new (G_IO_ERROR,
									g_io_error_from_errno (errno),
									_ ("DTR write failed: %s"),
									g_strerror (errno));

			gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_ERROR, error);
        }
    }
    /** Set the RTS signal */
    else if (param == 1) {
        if (stat_ & TIOCM_RTS)
            stat_ &= ~TIOCM_RTS;
        else
            stat_ |= TIOCM_RTS;
			
        if (ioctl (priv->port_fd, TIOCMSET, &stat_) == -1) {
   			GError *error = NULL;

			gtkterm_serial_port_close (self);
			error = g_error_new (G_IO_ERROR,
									g_io_error_from_errno (errno),
									_ ("RTS write failed: %s"),
									g_strerror (errno));

			gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_ERROR, error);		
		}
    }

	/** The driver does not report changes of DTR and RTS, so show them now */
    if (priv->port_fd != -1)
        gtkterm_serial_port_control_signals_read (self);
}

/**
 * @brief Get the signals from the Serial Port structure.
 * 
 * This is also used for external reading.
 * 
 * @param self The serial port to read the signals for.
 *
 * @return unsigned int The latest serial port signals
 */
unsigned int gtkterm_serial_port_get_signals (GtkTermSerialPort *self) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

    return priv->control_signals;
}

/**
 * @brief Does the actual reading of the serial signals
 * 
 * @param self The serial port to read the signals for.
 *
 * @return int The terminal status bits.
 */
static int gtkterm_serial_port_read_signals (GtkTermSerialPort *self) {
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);
    int stat_read;

	/**
	 * Check if we have af valid file desciptor and
	 * if the file destriptor points to a terminal device (tty*)
	 */
    if (priv->port_fd != -1 && isatty(priv->port_fd)) {
		/** Get the terminal statusbits */
        if (ioctl (priv->port_fd, TIOCMGET, &stat_read) == -1) {
            /** 
			 * Ignore EINVAL, as some serial ports genuinely lack these lines
             * Thanks to Elie De Brauwer on ubuntu launchpad
			 */

            /** 
			 * Apparently recently trying this on Linux PTYs fails with ENOTTY
             * instead, so exempt this as well
			 */
            if (errno != EINVAL && errno != ENOTTY) {
                GError *error = NULL;

                gtkterm_serial_port_close (self);
                error = g_error_new (G_IO_ERROR,
                                     g_io_error_from_errno (errno),
                                     _ ("Control signals read failed: %s"),
                                     g_strerror (errno));

                gtkterm_serial_port_set_status (self, GTKTERM_SERIAL_PORT_ERROR, error);
            }

            return -1;
        }

        return stat_read;
    }

    return -1;
}

/**
 * @brief Reads the serial port signals (DTR, etc)
 *
 * @param data The serial port to read the signals for.
 */
static void gtkterm_serial_port_control_signals_read (gpointer data) {
    GtkTermSerialPort *self = GTKTERM_SERIAL_PORT (data);
    GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);
    int control_signals = gtkterm_serial_port_read_signals (self);

	/** A real failure has closed the port already */
    if (control_signals < 0)
        return;

	/** 
	 * If the signals are changed then notify the terminal so the statusbar
	 * can be updated
	 */
    if (control_signals != priv->control_signals) {
        priv->control_signals = control_signals;

        g_object_notify (G_OBJECT (self), "port-signals");
    }
}

/**
 * @brief Set or clear RTS, used to key a half duplex transceiver.
 *
 * @param self The serial port.
 *
 * @param on The new level.
 */
static void gtkterm_serial_port_set_rts (GtkTermSerialPort *self, gboolean on) {
	GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);
	int bit = TIOCM_RTS;

	if (priv->port_fd != -1)
		ioctl (priv->port_fd, on ? TIOCMBIS : TIOCMBIC, &bit);
}

/**
 * @brief Close and open the port, to apply a changed configuration.
 *
 * @param self The serial port.
 */
void gtkterm_serial_port_reopen (GtkTermSerialPort *self) {
	gtkterm_serial_port_close (self);
	gtkterm_serial_port_open (self, TRUE);
}

/**
 * @brief Open or close the port on request of the user.
 *
 * @param self The serial port.
 *
 * @param open TRUE to open the port.
 */
void gtkterm_serial_port_set_open (GtkTermSerialPort *self, gboolean open) {
	gtkterm_serial_port_set (self, open ? GTKTERM_SERIAL_PORT_OPEN : GTKTERM_SERIAL_PORT_CLOSE);
}

/**
 * @brief Send a break condition.
 *
 * @param self The serial port.
 *
 * @return TRUE if the port is open and the break was sent.
 */
gboolean gtkterm_serial_port_send_break (GtkTermSerialPort *self) {
	GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	return priv->port_fd != -1 && tcsendbreak (priv->port_fd, 0) == 0;
}

/**
 * @brief The transmit queue of the port, used for sending files.
 *
 * @param self The serial port.
 *
 * @return The queue, owned by the port.
 */
GtkTermTxQueue *gtkterm_serial_port_get_tx_queue (GtkTermSerialPort *self) {
	GtkTermSerialPortPrivate *priv = gtkterm_serial_port_get_instance_private (self);

	return priv->tx_queue;
}
