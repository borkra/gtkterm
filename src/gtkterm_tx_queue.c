/* SPDX-License-Identifier: GPL-3.0-or-later */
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

#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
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
	guint8 *buffer;       /**< Ring buffer, too big for private data	*/
	gsize head;           /**< Index of the next byte to send			*/
	gsize length;         /**< Number of bytes pending				*/
	GByteArray *overflow; /**< Data which does not fit in the buffer yet		*/
	gsize overflow_sent;  /**< Bytes of it already moved to the buffer		*/

	int port_fd;                /**< Port to watch, -1 if detached			*/
	GtkTermTxFailedFunc failed; /**< Told when writing to the port fails		*/
	gpointer failed_data;       /**< User data for failed					*/
	gboolean half_duplex;       /**< RTS is switched here around the data		*/
	gboolean rts_on;            /**< RTS is on for sending						*/
	unsigned int rts_source;    /**< Waiting before the data or after it		*/
	int rts_before;             /**< Time between RTS on and the data (ms)		*/
	int rts_after;              /**< Time between the data and RTS off (ms)		*/
	unsigned int char_time;     /**< Time to send one character (us)			*/
	GtkTermBuffer *echo;        /**< Gets what was written, or NULL			*/

	unsigned int io_source;    /**< G_IO_OUT watch							*/
	unsigned int stall_source; /**< Stall watchdog							*/
	unsigned int delay_source; /**< Delay between lines					*/
	unsigned int generation;   /**< Incremented on abort					*/
	gboolean draining;         /**< Guards against recursion from handlers	*/

	FILE *file;                   /**< File being sent, NULL if none			*/
	GtkTermTxFileOptions options; /**< Options of this transfer				*/
	goffset file_total;           /**< Size of the file						*/
	goffset file_written;         /**< Bytes written since the start			*/
	goffset file_base;            /**< Bytes queued before the file			*/
	gboolean paused;              /**< Waiting for wait_char					*/
	gboolean pause_pending;       /**< Pause once the line has drained		*/
	gboolean wait_seen;           /**< The wait character came before the pause		*/

} GtkTermTxQueuePrivate;

/** @brief The queue object */
struct _GtkTermTxQueue {
	GObject parent_instance;
};

G_DEFINE_TYPE_WITH_PRIVATE (GtkTermTxQueue, gtkterm_tx_queue, G_TYPE_OBJECT)

/** @brief Properties of the queue */
/** @brief Signals of the queue */
enum { SIGNAL_PROGRESS, SIGNAL_FILE_DONE, SIGNAL_STALLED, N_SIGNALS };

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

	g_signal_emit (self, gtkterm_tx_queue_signals[SIGNAL_FILE_DONE], 0, success);
}

/**
 * @brief Switch RTS of the port.
 *
 * @param self The queue.
 *
 * @param on The new state.
 */
static void gtkterm_tx_queue_set_rts (GtkTermTxQueue *self, gboolean on) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	int bit = TIOCM_RTS;

	ioctl (priv->port_fd, on ? TIOCMBIS : TIOCMBIC, &bit);
	priv->rts_on = on;
}

/**
 * @brief End half duplex sending at once, dropping what has not left yet.
 *
 * @param self The queue.
 */
static void gtkterm_tx_queue_stop_rts (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	g_clear_handle_id (&priv->rts_source, g_source_remove);

	if (priv->rts_on && priv->port_fd != -1) {
		tcflush (priv->port_fd, TCOFLUSH);
		gtkterm_tx_queue_set_rts (self, FALSE);
	}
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
	gtkterm_tx_queue_stop_rts (self);
	priv->head = 0;
	priv->length = 0;
	g_byte_array_set_size (priv->overflow, 0);
	priv->overflow_sent = 0;
	priv->generation++;
	priv->wait_seen = FALSE;

	gtkterm_tx_queue_file_complete (self, FALSE);
}

/**
 * @brief Attach the queue to an open port.
 *
 * @param self The queue.
 *
 * @param port_fd File descriptor of the non-blocking port.
 *
 * @param failed Called when writing fails. It is expected to close the port.
 *
 * @param user_data User data for failed.
 */
void gtkterm_tx_queue_attach (GtkTermTxQueue *self, int port_fd, GtkTermTxFailedFunc failed, gpointer user_data) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	gtkterm_tx_queue_detach (self);

	priv->port_fd = port_fd;
	priv->failed = failed;
	priv->failed_data = user_data;
}

/**
 * @brief Disconnect from the port. Call this before closing the port.
 *
 * @param self The queue.
 */
void gtkterm_tx_queue_detach (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	/** RTS goes off while there is still a port */
	gtkterm_tx_queue_stop_rts (self);
	priv->half_duplex = FALSE;
	priv->port_fd = -1;
	gtkterm_tx_queue_abort (self);
}

/**
 * @brief Copy data to the end of the ring buffer, as far as there is room.
 *
 * @param self The queue.
 *
 * @param data The data.
 *
 * @param length Number of bytes.
 *
 * @return The number of bytes stored.
 */
static gsize gtkterm_tx_queue_store (GtkTermTxQueue *self, const char *data, gsize length) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	gsize stored = MIN (length, GTKTERM_TX_QUEUE_CAPACITY - priv->length);
	gsize tail = (priv->head + priv->length) % GTKTERM_TX_QUEUE_CAPACITY;
	gsize first = MIN (stored, GTKTERM_TX_QUEUE_CAPACITY - tail);

	memcpy (priv->buffer + tail, data, first);
	memcpy (priv->buffer, data + first, stored - first);
	priv->length += stored;

	return stored;
}

/**
 * @brief Refill the empty buffer with data which was held back.
 *
 * @param self The queue.
 *
 * @return FALSE when nothing is held back.
 */
static gboolean gtkterm_tx_queue_refill (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	if (priv->overflow->len == 0)
		return FALSE;

	priv->overflow_sent += gtkterm_tx_queue_store (self, (const char *) priv->overflow->data + priv->overflow_sent,
												   priv->overflow->len - priv->overflow_sent);

	if (priv->overflow_sent == priv->overflow->len) {
		g_byte_array_set_size (priv->overflow, 0);
		priv->overflow_sent = 0;
	}

	return TRUE;
}

/**
 * @brief Queue data and try to send it immediately.
 *
 * Nothing is accepted while a file is being sent, so typed characters
 * cannot interleave with the file. What does not fit in the buffer, as in a
 * large paste, is held back and follows as the port takes the data.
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
	gsize fits = 0;

	if (length == 0 || priv->port_fd == -1 || priv->file != NULL)
		return 0;

	/** Data already held back goes first */
	if (priv->overflow->len == 0)
		fits = gtkterm_tx_queue_store (self, data, length);
	if (fits < length)
		g_byte_array_append (priv->overflow, (const guint8 *) data + fits, length - fits);

	gtkterm_tx_queue_drain (self);

	return length;
}

/**
 * @brief Put a whole file into the queue, if it fits and needs no pacing.
 *
 * It is then sent like typed data, without progress or a locked window.
 *
 * @param self The queue.
 *
 * @param filename The file.
 *
 * @param options How to send it.
 *
 * @return FALSE if nothing was queued, send it with gtkterm_tx_queue_send_file().
 */
gboolean gtkterm_tx_queue_put_file (GtkTermTxQueue *self, const char *filename, const GtkTermTxFileOptions *options) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	g_autofree char *contents = NULL;
	g_autoptr (GString) text = NULL;
	gsize length = 0;
	GStatBuf info;

	if (priv->port_fd == -1 || priv->file != NULL || priv->overflow->len > 0)
		return FALSE;

	if (options->text_mode && (options->line_delay > 0 || options->wait_char != -1))
		return FALSE;

	gsize space = GTKTERM_TX_QUEUE_CAPACITY - priv->length;

	/** Anything else, like a pipe, cannot be checked before reading it */
	if (g_stat (filename, &info) != 0 || !S_ISREG (info.st_mode) || (guint64) info.st_size > space ||
		!g_file_get_contents (filename, &contents, &length, NULL))
		return FALSE;

	const char *data = contents;

	if (options->text_mode && options->crlf_auto) {
		text = g_string_sized_new (length);

		for (gsize i = 0; i < length; i++) {
			if (contents[i] == '\n' && (i == 0 || contents[i - 1] != '\r'))
				g_string_append_c (text, '\r');
			g_string_append_c (text, contents[i]);
		}
		data = text->str;
		length = text->len;
	}

	if (length > space)
		return FALSE;

	gtkterm_tx_queue_send (self, data, length);

	return TRUE;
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
gboolean gtkterm_tx_queue_send_file (GtkTermTxQueue *self, const char *filename, const GtkTermTxFileOptions *options,
									 GError **error) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	FILE *file;
	goffset total = -1;

	if (priv->port_fd == -1 || priv->file != NULL) {
		g_set_error_literal (error, G_IO_ERROR, priv->file ? G_IO_ERROR_BUSY : G_IO_ERROR_NOT_CONNECTED,
							 priv->file ? _("A file is already being sent") : _("No open port"));
		return FALSE;
	}

	file = g_fopen (filename, "rb");
	if (file != NULL && fseeko (file, 0, SEEK_END) == 0)
		total = ftello (file);

	if (total < 0 || fseeko (file, 0, SEEK_SET) != 0) {
		int saved = errno;

		g_set_error (error, G_IO_ERROR, g_io_error_from_errno (saved), _("Cannot open %s: %s"), filename,
					 g_strerror (saved));
		if (file != NULL)
			fclose (file);
		return FALSE;
	}

	priv->file = file;
	priv->options = *options;
	priv->file_total = total;
	priv->file_written = 0;
	priv->file_base = priv->length + priv->overflow->len - priv->overflow_sent;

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

	if (priv->file == NULL || priv->options.wait_char == -1)
		return;

	if (memchr (data, priv->options.wait_char, length) == NULL)
		return;

	if (priv->paused) {
		priv->paused = FALSE;
		gtkterm_tx_queue_drain (self);
	} else if (priv->rts_on) {
		/** The answer is here before the line counts as sent */
		priv->wait_seen = TRUE;
	}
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

	priv->paused = priv->options.wait_char != -1 && !priv->wait_seen;
	priv->wait_seen = FALSE;
	if (!priv->paused)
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
static gboolean gtkterm_tx_queue_writable (GIOChannel *channel G_GNUC_UNUSED, GIOCondition condition G_GNUC_UNUSED,
										   gpointer user_data) {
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
 * @brief Send all data with RTS on, for a driver which cannot do that itself.
 *
 * Call this after attaching, detaching ends it.
 *
 * @param self The queue.
 *
 * @param before Time between RTS on and the data (ms).
 *
 * @param after Time between the data and RTS off (ms).
 *
 * @param char_time Time to send one character (us).
 */
void gtkterm_tx_queue_set_half_duplex (GtkTermTxQueue *self, int before, int after, unsigned int char_time) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	priv->half_duplex = TRUE;
	priv->rts_before = before;
	priv->rts_after = after;
	priv->char_time = char_time;
}

/**
 * @brief The delay before the data is over.
 *
 * @param user_data The queue.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean gtkterm_tx_queue_rts_ready (gpointer user_data) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (user_data);

	priv->rts_source = 0;
	gtkterm_tx_queue_drain (user_data);

	return G_SOURCE_REMOVE;
}

/**
 * @brief The delay after the data is over, listen again.
 *
 * @param user_data The queue.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean gtkterm_tx_queue_rts_release (gpointer user_data) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (user_data);

	priv->rts_source = 0;
	gtkterm_tx_queue_set_rts (user_data, FALSE);
	gtkterm_tx_queue_drain (user_data);

	return G_SOURCE_REMOVE;
}

/**
 * @brief Time the kernel needs to send what it still holds.
 *
 * @param self The queue.
 *
 * @return The time in ms, 0 when its buffer is empty.
 */
static unsigned int gtkterm_tx_queue_unsent_time (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	int unsent = 0;

	if (ioctl (priv->port_fd, TIOCOUTQ, &unsent) != 0 || unsent <= 0)
		return 0;

	return (guint64) unsent * priv->char_time / 1000 + 1;
}

/**
 * @brief Check on a timer whether the data has left.
 *
 * @param user_data The queue.
 *
 * @return G_SOURCE_REMOVE.
 */
static gboolean gtkterm_tx_queue_check_sent (gpointer user_data) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (user_data);
	unsigned int wait = gtkterm_tx_queue_unsent_time (user_data);

	if (wait > 0) {
		priv->rts_source = g_timeout_add_full (G_PRIORITY_HIGH, wait, gtkterm_tx_queue_check_sent, user_data, NULL);
		return G_SOURCE_REMOVE;
	}

	/** Only the last bytes in the UART are left, which this waits for */
	tcdrain (priv->port_fd);

	if (priv->rts_after > 0)
		priv->rts_source =
			g_timeout_add_full (G_PRIORITY_HIGH, priv->rts_after, gtkterm_tx_queue_rts_release, user_data, NULL);
	else
		gtkterm_tx_queue_rts_release (user_data);

	return G_SOURCE_REMOVE;
}

/**
 * @brief Write to the port.
 *
 * @param self The queue.
 *
 * @param data The data.
 *
 * @param length Number of bytes.
 *
 * @return The number of bytes written, 0 if the port would block, or -1 with
 *         errno set.
 */
static gssize gtkterm_tx_queue_write (GtkTermTxQueue *self, const char *data, gsize length) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);
	gssize written = write (priv->port_fd, data, length);

	/** The port is non-blocking: a full kernel buffer is not an error */
	if (written == -1 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
		written = 0;

	return written;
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

	/** While RTS is switching, its timer continues from here */
	while (generation == priv->generation && priv->rts_source == 0) {
		if (priv->length > 0) {
			if (priv->half_duplex && !priv->rts_on) {
				gtkterm_tx_queue_set_rts (self, TRUE);
				if (priv->rts_before > 0) {
					priv->rts_source = g_timeout_add (priv->rts_before, gtkterm_tx_queue_rts_ready, self);
					break;
				}
			}

			gsize chunk = MIN (priv->length, GTKTERM_TX_QUEUE_CAPACITY - priv->head);
			const char *data = (const char *) priv->buffer + priv->head;
			gssize n = gtkterm_tx_queue_write (self, data, chunk);

			if (n < 0) {
				int reason = errno;

				gtkterm_tx_queue_abort (self);
				priv->failed (reason, priv->failed_data);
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
					priv->stall_source = g_timeout_add (GTKTERM_TX_QUEUE_STALL_TIMEOUT, gtkterm_tx_queue_stalled, self);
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
							   (gint64) MAX (priv->file_written - priv->file_base, 0), (gint64) priv->file_total);
			}
			continue;
		}

		if (gtkterm_tx_queue_refill (self))
			continue;

		/** Release RTS before any pause, the answer has to get through */
		if (priv->rts_on) {
			priv->rts_source = g_timeout_add_full (G_PRIORITY_HIGH, gtkterm_tx_queue_unsent_time (self),
												   gtkterm_tx_queue_check_sent, self, NULL);
			break;
		}

		if (priv->paused || priv->delay_source != 0)
			break;

		if (priv->pause_pending) {
			priv->pause_pending = FALSE;

			if (priv->options.line_delay > 0) {
				priv->delay_source = g_timeout_add (priv->options.line_delay, gtkterm_tx_queue_delay_done, self);
				break;
			}
			if (priv->options.wait_char != -1 && !priv->wait_seen) {
				priv->paused = TRUE;
				break;
			}
			priv->wait_seen = FALSE;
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
	g_byte_array_unref (priv->overflow);
	G_OBJECT_CLASS (gtkterm_tx_queue_parent_class)->finalize (object);
}

/**
 * @brief Initializing the tx_queue class
 *
 * @param class The class.
 */
static void gtkterm_tx_queue_class_init (GtkTermTxQueueClass *class) {
	GObjectClass *object_class = G_OBJECT_CLASS (class);

	object_class->dispose = gtkterm_tx_queue_dispose;
	object_class->finalize = gtkterm_tx_queue_finalize;

	gtkterm_tx_queue_signals[SIGNAL_PROGRESS] =
		g_signal_new ("progress", GTKTERM_TYPE_TX_QUEUE, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE, 2,
					  G_TYPE_INT64, G_TYPE_INT64);
	gtkterm_tx_queue_signals[SIGNAL_FILE_DONE] = g_signal_new ("file-done", GTKTERM_TYPE_TX_QUEUE, G_SIGNAL_RUN_FIRST,
															   0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
	gtkterm_tx_queue_signals[SIGNAL_STALLED] =
		g_signal_new ("stalled", GTKTERM_TYPE_TX_QUEUE, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

/**
 * @brief Initialize a detached queue
 *
 * @param self The queue.
 */
static void gtkterm_tx_queue_init (GtkTermTxQueue *self) {
	GtkTermTxQueuePrivate *priv = gtkterm_tx_queue_get_instance_private (self);

	priv->buffer = g_malloc (GTKTERM_TX_QUEUE_CAPACITY);
	priv->overflow = g_byte_array_new ();
	priv->port_fd = -1;
}
