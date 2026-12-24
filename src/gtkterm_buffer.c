/************************************************************************/
/* gtkterm_buffer.c                                                   	*/
/* ----------------                                                    	*/
/*           GTKTerm Software                                          	*/
/*                      (c) Julien Schmitt                             	*/
/*                                                                     	*/
/* ------------------------------------------------------------------- 	*/
/*                                                                     	*/
/*   Purpose                                                           	*/
/*      Main program file                                              	*/
/*                                                                     	*/
/*   ChangeLog                                                         	*/
/*      - 2.0 	 : Ported to GTK4                                     	*/
/*      - 0.99.7 : removed (send)auto crlf stuff - (use macros instead) */
/*      - 0.99.5 : Corrected segfault in case of buffer overlap         */
/*      - 0.99.2 : Internationalization                                 */
/*      - 0.98.4 : file creation by Julien                              */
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
#include <termios.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <config.h>
#include <string.h>
#include <time.h>
#include <glib/gi18n.h>

#include "gtkterm_window.h"
#include "gtkterm_defaults.h"
#include "gtkterm_terminal.h"
#include "gtkterm_serial_port.h"
#include "gtkterm_buffer.h"

#define TIMESTAMP_SIZE 50
/** Processed data is handed on in pieces of this size */
#define CHUNK_SIZE 4096

/** @brief State needed to complete lines and add timestamps */
typedef struct {
    char *buffer;								/**< The actual buffer										*/
	size_t tail;								/**< The tail of the buffer									*/
	term_config_t *term_conf;	/**< Settings of the terminal */

	bool lf_received;							/**< Reminder if we have a LF received						*/
	bool cr_received;							/**< Reminder if we have a CR received						*/
	bool need_to_write_timestamp;				/**< Reminder we need to write the timestamp (after a CR)	*/

	GError *config_error;						/**< Error of the last file operation						*/
	GtkTermBufferState config_status;			/**< Status when operating the buffer						*/

	GtkTermSerialPort *serial_port;				/**< For connecting to the serial-data-received signals 	*/
	GtkTermTerminal *terminal;					/**< For connecting to the vte-data-received signals 		*/
	GError *error;	/**< Last error */

} GtkTermBufferPrivate;

/** @brief The buffer object */
struct _GtkTermBuffer {
	
    GObject parent_instance;
};

/** @brief Class of the buffer */
struct _GtkTermBufferClass {

    GObjectClass parent_class;
};

G_DEFINE_TYPE_WITH_PRIVATE (GtkTermBuffer, gtkterm_buffer, G_TYPE_OBJECT)

/** @brief Signals of the buffer */
enum { 
	PROP_0, 
	PROP_SERIAL_PORT,
	PROP_TERMINAL,		
	PROP_TERM_CONF,	
	N_PROPS 
};

static GParamSpec *gtkterm_buffer_properties[N_PROPS] = {NULL};

static GtkTermBufferState gtkterm_buffer_add_data (GObject *, gpointer, gpointer);
GtkTermBufferState gtkterm_buffer_set_status(GtkTermBuffer *, GtkTermBufferState, GError *);
unsigned int insert_timestamp (char *);
static void gtkterm_buffer_append (GtkTermBuffer *, const char *, size_t);

/**
 * @brief Create a new buffer object
 *
 * @return The buffer object.
 *
 * @param serial_port The port which delivers the data.
 *
 * @param terminal The terminal which shows the data.
 *
 * @param term_conf Settings of the terminal.
 */
GtkTermBuffer *gtkterm_buffer_new (GtkTermSerialPort * serial_port, GtkTermTerminal *terminal, term_config_t *term_conf) {

    return g_object_new (GTKTERM_TYPE_BUFFER, "serial_port", serial_port, "terminal", terminal, "term_conf", term_conf, NULL);
}

/**
 * @brief Finalizing the buffer class
 * 
 * Clears the pointer of the buffer.
 * 
 * @param object The object which is finialized
 * 
 */
static void gtkterm_buffer_finalize (GObject *object) {
    GtkTermBuffer *self = GTKTERM_BUFFER (object);
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);
    GObjectClass *object_class = G_OBJECT_CLASS (gtkterm_buffer_parent_class);

    g_clear_pointer (&priv->buffer, g_free);
	g_clear_error (&priv->config_error);

    object_class->finalize (object);    
}

/**
 * @brief Constructs the buffer.
 * 
 * Setup signals etc.
 * 
 * @param object The buffer object we are constructing.
 * 
 */
static void gtkterm_buffer_constructed (GObject *object) {
    GtkTermBuffer *self = GTKTERM_BUFFER(object);
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);   

	/** Connect to data received signals from vte and serial */
   	g_signal_connect (priv->serial_port, "serial-data-received", G_CALLBACK(gtkterm_buffer_add_data), self);
  	g_signal_connect (priv->terminal, "vte-data-received", G_CALLBACK(gtkterm_buffer_add_data), self);

    G_OBJECT_CLASS (gtkterm_buffer_parent_class)->constructed (object);
}

/**
 * @brief Set the property of the GtkTermBuffer structure
 * 
 * This is used to initialize the variables when creating a new buffer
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
static void gtkterm_buffer_set_property (GObject *object,
                             unsigned int prop_id,
                             const GValue *value,
                             GParamSpec *pspec) {

    GtkTermBuffer *self = GTKTERM_BUFFER(object);
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);

    switch (prop_id) {
    	case PROP_SERIAL_PORT:
        	priv->serial_port = g_value_get_object (value);
        	break;

    	case PROP_TERMINAL:
        	priv->terminal = g_value_get_object (value);
        	break;					

    	case PROP_TERM_CONF:
        	priv->term_conf = g_value_get_pointer(value);
        	break;		

    	default:
        	G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

/**
 * @brief Initializing the buffer class
 * 
 * Setting the properties and callback functions
 * 
 * @param class The buffer port class
 * 
 */
static void gtkterm_buffer_class_init (GtkTermBufferClass *class) {
    GObjectClass *object_class = G_OBJECT_CLASS (class);

    object_class->set_property = gtkterm_buffer_set_property;
    object_class->finalize = gtkterm_buffer_finalize;
    object_class->constructed = gtkterm_buffer_constructed;

    gtkterm_signals[SIGNAL_GTKTERM_BUFFER_UPDATED] = g_signal_new ("buffer-updated",
                                               GTKTERM_TYPE_BUFFER,
                                               G_SIGNAL_RUN_FIRST,
                                               0,
                                               NULL,
                                               NULL,
                                               NULL,
                                               G_TYPE_NONE,
                                               2,
                                               G_TYPE_POINTER,
                                               G_TYPE_UINT);

	/** 
     * Parameters to hand over at creation of the object
	 * We need the section to load the config from the keyfile.
     */
  	gtkterm_buffer_properties[PROP_SERIAL_PORT] = g_param_spec_object (
        "serial_port",
        "serial_port",
        "serial_port",
        GTKTERM_TYPE_SERIAL_PORT,
        G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY);

  	gtkterm_buffer_properties[PROP_TERMINAL] = g_param_spec_object (
        "terminal",
        "terminal",
        "terminal",
        GTKTERM_TYPE_TERMINAL,
        G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY);	   

  	gtkterm_buffer_properties[PROP_TERM_CONF] = g_param_spec_pointer (
        "term_conf",
        "term_conf",
        "term_conf",
        G_PARAM_WRITABLE | G_PARAM_CONSTRUCT_ONLY);		

    g_object_class_install_properties (object_class, N_PROPS, gtkterm_buffer_properties);
}

/**
 * @brief Initialize the buffer with size BUFFER_SIZE.
 * 
 * @param self The buffer we are initializing.
 * 
 */
static void gtkterm_buffer_init (GtkTermBuffer *self) {
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);

    priv->buffer = g_malloc0 (BUFFER_SIZE);
	priv->tail = 0;

	priv->lf_received = false;
	priv->cr_received = false;
	priv->need_to_write_timestamp = false;
}

/**
 * @brief Store processed data and send it to the terminal.
 *
 * @param self The buffer.
 *
 * @param data The data.
 *
 * @param length Number of bytes.
 */
static void gtkterm_buffer_pass_on (GtkTermBuffer *self, const char *data, size_t length) {
	gtkterm_buffer_append (self, data, length);
	g_signal_emit (self, gtkterm_signals[SIGNAL_GTKTERM_BUFFER_UPDATED], 0, data, (unsigned int)length);
}

/**
 * @brief New data is available to add to the buffer.
 *
 * Line ends are completed and timestamps inserted as configured, the result is
 * stored and signalled to the terminal.
 *
 * @param object Not used.
 *
 * @param data The new byte-string of data for the buffer.
 *
 * @param user_data The buffer.
 *
 * @return Result of the operation.
 */
static GtkTermBufferState gtkterm_buffer_add_data (GObject *object, gpointer data, gpointer user_data) {
    GtkTermBuffer *self = GTKTERM_BUFFER(user_data);
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);
	term_config_t *conf = priv->term_conf;
	size_t size;
    const char *string = g_bytes_get_data ((GBytes *)data, &size);

	/** Built on the stack and passed on whenever it fills up */
	char chunk[CHUNK_SIZE];
	size_t length = 0;

	for (size_t i = 0; i < size; i++) {
		char c = string[i];

		/** Room for a LF, a CR, the timestamp and the character */
		if (length + TIMESTAMP_SIZE + 3 > sizeof chunk) {
			gtkterm_buffer_pass_on (self, chunk, length);
			length = 0;
		}

		/** A CR without a LF gets one */
		if (conf->auto_cr && priv->cr_received && c != '\n') {
			chunk[length++] = '\n';
			priv->need_to_write_timestamp = true;
		}

		/** A LF without a CR gets one */
		if (conf->auto_lf && c == '\n' && !priv->cr_received)
			chunk[length++] = '\r';

		priv->cr_received = c == '\r';

		if (conf->timestamp && priv->need_to_write_timestamp) {
			char stamp[TIMESTAMP_SIZE];

			insert_timestamp (stamp);

			size_t stamp_length = strlen (stamp);

			memcpy (chunk + length, stamp, stamp_length);
			length += stamp_length;
			priv->need_to_write_timestamp = false;
		}

		/** Remember until we have a new character to print */
		if (c == '\n')
			priv->need_to_write_timestamp = true;

		chunk[length++] = c;
	}

	gtkterm_buffer_pass_on (self, chunk, length);

    g_bytes_unref (data);

	return GTKTERM_BUFFER_SUCCESS;
}

/**
 * @brief Store data, dropping the oldest when the buffer is full.
 *
 * @param self The buffer.
 *
 * @param data The data to store.
 *
 * @param length Number of bytes.
 */
static void gtkterm_buffer_append (GtkTermBuffer *self, const char *data, size_t length) {
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);

	if (length > BUFFER_SIZE) {
		data += length - BUFFER_SIZE;
		length = BUFFER_SIZE;
	}

	if (priv->tail + length > BUFFER_SIZE) {
		size_t drop = priv->tail + length - BUFFER_SIZE;

		/** Drop an eighth at once, so we do not move the data on every call */
		drop = MIN (MAX (drop, BUFFER_SIZE / 8), priv->tail);
		memmove (priv->buffer, priv->buffer + drop, priv->tail - drop);
		priv->tail -= drop;
	}

	memcpy (priv->buffer + priv->tail, data, length);
	priv->tail += length;
}

/**
 * @brief The stored data, for saving and redrawing.
 *
 * @param self The buffer.
 *
 * @param length Returns the number of bytes.
 *
 * @return The data, owned by the buffer.
 */
const char *gtkterm_buffer_get_data (GtkTermBuffer *self, size_t *length) {
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);

	*length = priv->tail;

	return priv->buffer;
}

/**
 * @brief Forget all stored data.
 *
 * @param self The buffer.
 */
void gtkterm_buffer_clear (GtkTermBuffer *self) {
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);

	priv->tail = 0;
	priv->cr_received = false;
	priv->need_to_write_timestamp = false;
}

/**
 * @brief Add a timestamp.
 *
 * @param buffer Room for TIMESTAMP_SIZE bytes.
 *
 * @return unsigned int Length of the timestamp added.
 *
 */
unsigned int insert_timestamp (char *buffer) {
	struct timespec ts;
	struct tm tm;

	timespec_get (&ts, TIME_UTC);
	localtime_r (&ts.tv_sec, &tm);

	return g_snprintf (buffer, TIMESTAMP_SIZE, "[%d.%02dh.%02dm.%02ds.%03ld] ",
					   tm.tm_yday, tm.tm_hour, tm.tm_min, tm.tm_sec, ts.tv_nsec / 1000000L);
}

/**
 * @brief  Sets the status and error of the last operation.
 *
 * @param self The configuration for which the get the status for.
 *
 * @param status The status to be set.
 * 
 * @param error The error message (can be NULL)
 *
 * @return  The latest status.
 *
 */
GtkTermBufferState gtkterm_buffer_set_status (GtkTermBuffer *self, GtkTermBufferState status, GError *error) {
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);

	priv->config_status = status;

	/** If there is a previous error, clear it */
	if (priv->config_error != NULL)
		g_error_free (priv->config_error);
	
	priv->config_error = error;	

	return status;
}

/**
 * @brief  Return the latest status condiation for the buffer operation.
 *
 * @param self The configuration for which the get the status for.
 *
 * @return  The latest status.
 *
 */
GtkTermBufferState gtkterm_buffer_get_status (GtkTermBuffer*self) {
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);

	return (priv->config_status);
}

/**
 * @brief  Return the latest error for the buffer operation.
 *
 * @param self The configuration for which the get the status for.
 *
 * @return  The latest error.
 *
 */
GError *gtkterm_buffer_get_error (GtkTermBuffer *self) {
    GtkTermBufferPrivate *priv = gtkterm_buffer_get_instance_private (self);

	return (priv->config_error);
}