/************************************************************************/
/* gtkterm_tx_queue.c                                                   */
/* ------------------                                                   */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Non-blocking transmit queue for the serial port                 */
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

/*   Outgoing bytes are held in a ring buffer and drained with a        */
/*   G_IO_OUT watch when the kernel TTY buffer is full (EAGAIN).        */
/*                                                                      */
/*   Properties                                                         */
/*      "busy"          A file transfer is running (lock the console)   */
/*   Signals                                                            */
/*      "progress"      (gint64 written, gint64 total) of a file        */
/*      "file-done"     (gboolean success)                              */
/*      "stalled"       Nothing could be written, the queue was dropped */

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <glib/gi18n.h>
#include <glib/gstdio.h>

#include "gtkterm_defaults.h"
#include "gtkterm_serial_port.h"
#include "gtkterm_terminal.h"
#include "gtkterm_buffer.h"
#include "gtkterm_tx_queue.h"

/** @brief State of one file transfer */
typedef struct {
	guint8 *buffer;					/**< Ring buffer, too big for private data	*/
	gsize head;						/**< Index of the next byte to send			*/
	gsize length;					/**< Number of bytes pending				*/

	int port_fd;					/**< Port to watch, -1 if detached			*/
	GtkTermTxWriteFunc write;		/**< Writes to the port						*/
	gpointer write_data;			/**< User data for write					*/
	GtkTermBuffer *echo;			/**< Gets what was written, or NULL			*/

	unsigned int io_source;			/**< G_IO_OUT watch							*/
	unsigned int stall_source;		/**< Stall watchdog							*/
	unsigned int delay_source;		/**< Delay between lines					*/
	unsigned int stall_timeout;		/**< Watchdog timeout in ms					*/
	unsigned int generation;		/**< Incremented on abort					*/
	gboolean draining;				/**< Guards against recursion from handlers	*/

	FILE *file;						/**< File being sent, NULL if none			*/
	GtkTermTxFileOptions options;	/**< Options of this transfer				*/
	goffset file_total;				/**< Size of the file						*/
	goffset file_written;			/**< Bytes written since the start			*/
	goffset file_base;				/**< Bytes queued before the file			*/
	gboolean paused;				/**< Waiting for wait_char					*/
	gboolean pause_pending;			/**< Pause once the line has drained		*/

} GtkTermTxQueuePrivate;

/** @brief The queue object */
struct _GtkTermTxQueue {
	GObject parent_instance;
};

G_DEFINE_TYPE_WITH_PRIVATE (GtkTermTxQueue, gtkterm_tx_queue, G_TYPE_OBJECT)

/** @brief Properties of the queue */
enum {
	PROP_0,
	PROP_BUSY,
	N_PROPS
};

/** @brief Signals of the queue */
enum {
	SIGNAL_PROGRESS,
	SIGNAL_FILE_DONE,
	SIGNAL_STALLED,
	N_SIGNALS
};

static GParamSpec *gtkterm_tx_queue_properties[N_PROPS] = {NULL};
static unsigned int gtkterm_tx_queue_signals[N_SIGNALS];

static void gtkterm_tx_queue_drain (GtkTermTxQueue *);

/**
 * @brief Create a new, detached transmit queue.
 *
 * @return The queue object.
 */
GtkTermTxQueue *gtkterm_tx_queue_new (void) {

	return g_object_new (GTKTERM_TYPE_TX_QUEUE, NULL);
}

/**
 * @brief Set the buffer which shows what is written to the port.
 *
 * The buffer decides whether local echo is on. The queue keeps no reference,
 * the owner of the buffer sets NULL before releasing it.
 *
 * @param self The queue.
 *
 * @param buffer The buffer, or NULL.
 */
void gtkterm_tx_queue_set_echo (GtkTermTxQueue *self, GtkTermBuffer *buffer) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	priv->echo = buffer;
}

/**
 * @brief Close the file of the current transfer and report the result.
 *
 * @param self The queue.
 *
 * @param success TRUE if the whole file is sent.
 */
static void gtkterm_tx_queue_file_complete (GtkTermTxQueue *self, gboolean success) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	if (priv->file == NULL)
		return;

	g_clear_pointer (&priv->file, fclose);
	priv->paused = FALSE;
	priv->pause_pending = FALSE;

	g_object_notify_by_pspec (G_OBJECT (self), gtkterm_tx_queue_properties[PROP_BUSY]);
	g_signal_emit (self, gtkterm_tx_queue_signals[SIGNAL_FILE_DONE], 0, success);
}

/**
 * @brief Drop all pending data and cancel a running file transfer.
 *
 * @param self The queue.
 */
void gtkterm_tx_queue_abort (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	g_clear_handle_id (&priv->io_source, g_source_remove);
	g_clear_handle_id (&priv->stall_source, g_source_remove);
	g_clear_handle_id (&priv->delay_source, g_source_remove);
	priv->head = 0;
	priv->length = 0;
	priv->generation++;

	gtkterm_tx_queue_file_complete (self, FALSE);
}

/**
 * @brief Connect the queue to an open port.
 *
 * @param self The queue.
 *
 * @param port_fd Non-blocking file descriptor of the port.
 *
 * @param write Function which writes to the port.
 *
 * @param user_data User data for the write function.
 */
void gtkterm_tx_queue_attach (GtkTermTxQueue *self, int port_fd, GtkTermTxWriteFunc write, gpointer user_data) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	gtkterm_tx_queue_abort (self);
	priv->port_fd = port_fd;
	priv->write = write;
	priv->write_data = user_data;
}

/**
 * @brief Disconnect from the port. Call this before closing the port.
 *
 * @param self The queue.
 */
void gtkterm_tx_queue_detach (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	priv->port_fd = -1;
	gtkterm_tx_queue_abort (self);
}

/**
 * @brief Queue data and try to send it immediately.
 *
 * Nothing is accepted while a file is being sent, so typed characters
 * cannot interleave with the file.
 *
 * @return The number of bytes accepted.
 *
 * @param self The queue.
 *
 * @param data The data.
 *
 * @param length Number of bytes.
 */
gsize gtkterm_tx_queue_send (GtkTermTxQueue *self, const char *data, gsize length) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	gsize accepted, tail, first;

	if (length == 0 || priv->port_fd == -1 || priv->file != NULL)
		return 0;

	accepted = MIN (length, GTKTERM_TX_QUEUE_CAPACITY - priv->length);
	tail = (priv->head + priv->length) % GTKTERM_TX_QUEUE_CAPACITY;
	first = MIN (accepted, GTKTERM_TX_QUEUE_CAPACITY - tail);

	memcpy (priv->buffer + tail, data, first);
	memcpy (priv->buffer, data + first, accepted - first);
	priv->length += accepted;

	gtkterm_tx_queue_drain (self);

	return accepted;
}

/**
 * @brief Send a file over the port.
 *
 * Data already queued is sent first.
 *
 * @param self The queue.
 *
 * @param filename The file to send.
 *
 * @param options Line pacing and translation options.
 *
 * @param error Set if the transfer cannot be started.
 *
 * @return TRUE if the transfer is started.
 */
gboolean gtkterm_tx_queue_send_file (GtkTermTxQueue *self, const char *filename,
									 const GtkTermTxFileOptions *options, GError **error) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	FILE *file;
	goffset total = -1;

	if (priv->port_fd == -1 || priv->file != NULL) {
		g_set_error_literal (error, G_IO_ERROR,
							 priv->file ? G_IO_ERROR_BUSY : G_IO_ERROR_NOT_CONNECTED,
							 priv->file ? _ ("A file is already being sent") : _ ("No open port"));
		return FALSE;
	}

	file = g_fopen (filename, "rb");
	if (file != NULL && fseeko (file, 0, SEEK_END) == 0)
		total = ftello (file);

	if (total < 0 || fseeko (file, 0, SEEK_SET) != 0) {
		int saved = errno;

		g_set_error (error, G_IO_ERROR, g_io_error_from_errno (saved),
					 _ ("Cannot open %s: %s"), filename, g_strerror (saved));
		if (file != NULL)
			fclose (file);
		return FALSE;
	}

	priv->file = file;
	priv->options = *options;
	priv->file_total = total;
	priv->file_written = 0;
	priv->file_base = priv->length;

	g_object_notify_by_pspec (G_OBJECT (self), gtkterm_tx_queue_properties[PROP_BUSY]);
	gtkterm_tx_queue_drain (self);

	return TRUE;
}

/**
 * @brief Pass received data to the queue, which may be waiting for a character.
 *
 * @param self The queue.
 *
 * @param data The received data.
 *
 * @param length Number of bytes.
 */
void gtkterm_tx_queue_data_received (GtkTermTxQueue *self, const char *data, gsize length) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	if (priv->file == NULL || !priv->paused || priv->options.wait_char == -1)
		return;

	if (memchr (data, priv->options.wait_char, length) != NULL) {
		priv->paused = FALSE;
		gtkterm_tx_queue_drain (self);
	}
}

/**
 * @brief TRUE while a file is being sent.
 *
 * @param self The queue.
 *
 * @return TRUE if busy.
 */
gboolean gtkterm_tx_queue_is_busy (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	return priv->file != NULL;
}

/**
 * @brief Set the stall watchdog timeout in milliseconds.
 *
 * @param self The queue.
 *
 * @param timeout Time in milliseconds.
 */
void gtkterm_tx_queue_set_stall_timeout (GtkTermTxQueue *self, unsigned int timeout) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	priv->stall_timeout = timeout;
}

/**
 * @brief Refill the empty buffer from the file.
 *
 * Text mode reads one line, so a pause happens only after that line is sent.
 *
 * @return The number of bytes read, 0 at end of file, -1 on a read error.
 *
 * @param self The queue.
 */
static gssize gtkterm_tx_queue_fill (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	char *line = (char *) priv->buffer;
	gsize n = 0;

	priv->head = 0;

	if (!priv->options.text_mode) {
		n = fread (priv->buffer, 1, GTKTERM_TX_QUEUE_CAPACITY, priv->file);
	} else {
		int c = 0;

		/** Byte count, not strlen(): the line may contain NUL. Keep room for a CR */
		while (n < GTKTERM_TX_QUEUE_CAPACITY - 1 && c != '\n' && (c = getc (priv->file)) != EOF)
			line[n++] = c;

		if (n > 0 && line[n - 1] == '\n') {
			priv->pause_pending = TRUE;

			if (priv->options.crlf_auto && (n < 2 || line[n - 2] != '\r')) {
				line[n - 1] = '\r';
				line[n++] = '\n';
			}
		}
	}

	priv->length = n;

	return ferror (priv->file) ? -1 : (gssize) n;
}

/**
 * @brief The delay after a line has passed
 *
 * @param user_data The queue.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean gtkterm_tx_queue_delay_done (gpointer user_data) {
	GtkTermTxQueue *self = GTKTERM_TX_QUEUE (user_data);
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	priv->delay_source = 0;

	if (priv->options.wait_char != -1)
		priv->paused = TRUE;
	else
		gtkterm_tx_queue_drain (self);

	return G_SOURCE_REMOVE;
}

/**
 * @brief The port has room again
 *
 * @param channel Not used.
 *
 * @param condition Not used.
 *
 * @param user_data Data given when the callback was connected.
 *
 * @return Whether to keep watching the port.
 */
static gboolean gtkterm_tx_queue_writable (GIOChannel *channel G_GNUC_UNUSED,
											 GIOCondition condition G_GNUC_UNUSED, gpointer user_data) {
	GtkTermTxQueue *self = GTKTERM_TX_QUEUE (user_data);
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	unsigned int source = g_source_get_id (g_main_current_source ());

	gtkterm_tx_queue_drain (self);

	/** An abort may have removed this watch */
	if (priv->io_source != source)
		return G_SOURCE_REMOVE;

	if (priv->length > 0)
		return G_SOURCE_CONTINUE;

	priv->io_source = 0;

	return G_SOURCE_REMOVE;
}

/**
 * @brief Nothing could be written for the stall timeout
 *
 * @param user_data The queue.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean gtkterm_tx_queue_stalled (gpointer user_data) {
	GtkTermTxQueue *self = GTKTERM_TX_QUEUE (user_data);
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	priv->stall_source = 0;
	gtkterm_tx_queue_abort (self);
	g_signal_emit (self, gtkterm_tx_queue_signals[SIGNAL_STALLED], 0);

	return G_SOURCE_REMOVE;
}

/**
 * @brief Write as much as the port accepts, refilling from the file.
 *
 * Signal handlers may call abort or send, hence the checks on generation.
 *
 * @param self The queue.
 */
static void gtkterm_tx_queue_drain (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	unsigned int generation = priv->generation;

	if (priv->draining || priv->port_fd == -1)
		return;

	g_object_ref (self);
	priv->draining = TRUE;

	while (generation == priv->generation) {
		if (priv->length > 0) {
			gsize chunk = MIN (priv->length, GTKTERM_TX_QUEUE_CAPACITY - priv->head);
			const char *data = (const char *) priv->buffer + priv->head;
			gssize n = priv->write (data, chunk, priv->write_data);

			if (n < 0) {
				gtkterm_tx_queue_abort (self);
				break;
			}

			if (n == 0) {
				/** Kernel buffer full: wait for G_IO_OUT and arm the watchdog */
				if (priv->io_source == 0) {
					GIOChannel *channel = g_io_channel_unix_new (priv->port_fd);

					priv->io_source = g_io_add_watch (channel, G_IO_OUT, gtkterm_tx_queue_writable, self);
					g_io_channel_unref (channel);
				}
				if (priv->stall_source == 0)
					priv->stall_source = g_timeout_add (priv->stall_timeout, gtkterm_tx_queue_stalled, self);
				break;
			}

			g_clear_handle_id (&priv->stall_source, g_source_remove);
			/** Local echo of exactly what went out */
			if (priv->echo != NULL)
				gtkterm_buffer_echo (priv->echo, data, n);
			if (generation != priv->generation)
				break;

			priv->head = (priv->head + n) % GTKTERM_TX_QUEUE_CAPACITY;
			priv->length -= n;

			if (priv->file != NULL) {
				priv->file_written += n;
				g_signal_emit (self, gtkterm_tx_queue_signals[SIGNAL_PROGRESS], 0,
							   (gint64) MAX (priv->file_written - priv->file_base, 0),
							   (gint64) priv->file_total);
			}
			continue;
		}

		if (priv->paused || priv->delay_source != 0)
			break;

		if (priv->pause_pending) {
			priv->pause_pending = FALSE;

			if (priv->options.line_delay > 0) {
				priv->delay_source = g_timeout_add (priv->options.line_delay, gtkterm_tx_queue_delay_done, self);
				break;
			}
			if (priv->options.wait_char != -1) {
				priv->paused = TRUE;
				break;
			}
		}

		if (priv->file == NULL)
			break;

		gssize n = gtkterm_tx_queue_fill (self);
		if (n <= 0) {
			gtkterm_tx_queue_file_complete (self, n == 0);
			break;
		}
	}

	priv->draining = FALSE;
	g_object_unref (self);
}

/**
 * @brief Get a property of the queue
 *
 * @param object The queue.
 *
 * @param prop_id The property.
 *
 * @param value Return location.
 *
 * @param pspec Description of the property.
 */
static void gtkterm_tx_queue_get_property (GObject *object, unsigned int prop_id, GValue *value, GParamSpec *pspec) {

	switch (prop_id) {
		case PROP_BUSY:
			g_value_set_boolean (value, gtkterm_tx_queue_is_busy (GTKTERM_TX_QUEUE (object)));
			break;

		default:
			G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
	}
}

/**
 * @brief Cancel the sources before the object goes away
 *
 * @param object The queue.
 */
static void gtkterm_tx_queue_dispose (GObject *object) {

	gtkterm_tx_queue_detach (GTKTERM_TX_QUEUE (object));
	G_OBJECT_CLASS (gtkterm_tx_queue_parent_class)->dispose (object);
}

/**
 * @brief Free the ring buffer
 *
 * @param object The queue.
 */
static void gtkterm_tx_queue_finalize (GObject *object) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (GTKTERM_TX_QUEUE (object));

	g_free (priv->buffer);
	G_OBJECT_CLASS (gtkterm_tx_queue_parent_class)->finalize (object);
}

/**
 * @brief Initializing the tx_queue class
 *
 * @param class The class.
 */
static void gtkterm_tx_queue_class_init (GtkTermTxQueueClass *class) {
	GObjectClass *object_class = G_OBJECT_CLASS (class);

	object_class->get_property = gtkterm_tx_queue_get_property;
	object_class->dispose = gtkterm_tx_queue_dispose;
	object_class->finalize = gtkterm_tx_queue_finalize;

	gtkterm_tx_queue_properties[PROP_BUSY] = g_param_spec_boolean (
		"busy", "busy", _("A file is being sent"), FALSE,
		G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
	g_object_class_install_properties (object_class, N_PROPS, gtkterm_tx_queue_properties);

	gtkterm_tx_queue_signals[SIGNAL_PROGRESS] = g_signal_new ("progress",
		GTKTERM_TYPE_TX_QUEUE, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL,
		G_TYPE_NONE, 2, G_TYPE_INT64, G_TYPE_INT64);
	gtkterm_tx_queue_signals[SIGNAL_FILE_DONE] = g_signal_new ("file-done",
		GTKTERM_TYPE_TX_QUEUE, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL,
		G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
	gtkterm_tx_queue_signals[SIGNAL_STALLED] = g_signal_new ("stalled",
		GTKTERM_TYPE_TX_QUEUE, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL,
		G_TYPE_NONE, 0);
}

/**
 * @brief Initialize a detached queue
 *
 * @param self The queue.
 */
static void gtkterm_tx_queue_init (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	priv->buffer = g_malloc (GTKTERM_TX_QUEUE_CAPACITY);
	priv->port_fd = -1;
	priv->stall_timeout = GTKTERM_TX_QUEUE_STALL_TIMEOUT;
}
