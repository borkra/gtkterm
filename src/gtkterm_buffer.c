/* SPDX-License-Identifier: GPL-3.0-or-later */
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
#include "gtkterm_serial_port.h"
#include "gtkterm_terminal.h"
#include "gtkterm_buffer.h"

#define TIMESTAMP_SIZE 50
/** Processed data is handed on in pieces of this size */
#define CHUNK_SIZE 4096

/** @brief The buffer and the state needed to complete lines and add timestamps */
struct _GtkTermBuffer {
	GtkTermTerminal *terminal;    /**< Shows the processed data								*/
	term_config_t *term_conf;     /**< Settings of the terminal								*/
	size_t tail;                  /**< Number of bytes stored									*/
	size_t dropped;               /**< Number of older bytes no longer stored					*/
	bool cr_received;             /**< Reminder if we have a CR received						*/
	bool need_to_write_timestamp; /**< Reminder we need to write the timestamp (after a CR)	*/
	char data[BUFFER_SIZE];       /**< The actual buffer										*/
};

static unsigned int insert_timestamp (char *);

/**
 * @brief Create a new buffer.
 *
 * @param terminal The terminal which shows the data.
 *
 * @param term_conf Settings of the terminal.
 *
 * @return The buffer.
 */
GtkTermBuffer *gtkterm_buffer_new (GtkTermTerminal *terminal, term_config_t *term_conf) {
	GtkTermBuffer *self = g_new0 (GtkTermBuffer, 1);

	self->terminal = terminal;
	self->term_conf = term_conf;

	return self;
}

/**
 * @brief Free a buffer.
 *
 * @param self The buffer.
 */
void gtkterm_buffer_free (GtkTermBuffer *self) {
	g_free (self);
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
	if (length > BUFFER_SIZE) {
		self->dropped += length - BUFFER_SIZE;
		data += length - BUFFER_SIZE;
		length = BUFFER_SIZE;
	}

	if (self->tail + length > BUFFER_SIZE) {
		size_t drop = self->tail + length - BUFFER_SIZE;

		/** Drop an eighth at once, so we do not move the data on every call */
		drop = MIN (MAX (drop, BUFFER_SIZE / 8), self->tail);
		memmove (self->data, self->data + drop, self->tail - drop);
		self->tail -= drop;
		self->dropped += drop;
	}

	memcpy (self->data + self->tail, data, length);
	self->tail += length;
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
	gtkterm_terminal_show_data (self->terminal, data, length);
}

/**
 * @brief Add received or locally echoed data to the buffer.
 *
 * Line ends are completed and timestamps inserted as configured, the result is
 * stored and shown in the terminal.
 *
 * @param self The buffer.
 *
 * @param data The new data for the buffer.
 *
 * @param size Number of bytes.
 */
void gtkterm_buffer_add_data (GtkTermBuffer *self, const char *data, gsize size) {
	term_config_t *conf = self->term_conf;

	/** Nothing to insert: pass the data on as it is */
	if (!conf->auto_cr && !conf->auto_lf && !conf->timestamp) {
		if (size == 0)
			return;
		/** Kept up to date for when a setting is switched on */
		self->cr_received = data[size - 1] == '\r';
		if (memchr (data, '\n', size) != NULL)
			self->need_to_write_timestamp = true;
		gtkterm_buffer_pass_on (self, data, size);
		return;
	}

	/** Passed on whenever it fills up */
	static char chunk[CHUNK_SIZE];
	size_t length = 0;

	for (size_t i = 0; i < size; i++) {
		char c = data[i];

		/** Room for a LF, a CR, the timestamp and the character */
		if (length + TIMESTAMP_SIZE + 3 > sizeof chunk) {
			gtkterm_buffer_pass_on (self, chunk, length);
			length = 0;
		}

		/** A CR without a LF gets one */
		if (conf->auto_cr && self->cr_received && c != '\n') {
			chunk[length++] = '\n';
			self->need_to_write_timestamp = true;
		}

		/** A LF without a CR gets one */
		if (conf->auto_lf && c == '\n' && !self->cr_received)
			chunk[length++] = '\r';

		self->cr_received = c == '\r';

		if (conf->timestamp && self->need_to_write_timestamp) {
			char stamp[TIMESTAMP_SIZE];

			insert_timestamp (stamp);

			size_t stamp_length = strlen (stamp);

			memcpy (chunk + length, stamp, stamp_length);
			length += stamp_length;
			self->need_to_write_timestamp = false;
		}

		/** Remember until we have a new character to print */
		if (c == '\n')
			self->need_to_write_timestamp = true;

		chunk[length++] = c;
	}

	gtkterm_buffer_pass_on (self, chunk, length);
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
	*length = self->tail;

	return self->data;
}

/**
 * @brief How much was received before the stored data.
 *
 * @param self The buffer.
 *
 * @return The number of bytes no longer stored.
 */
size_t gtkterm_buffer_get_dropped (GtkTermBuffer *self) {
	return self->dropped;
}

/**
 * @brief Forget all stored data.
 *
 * @param self The buffer.
 */
void gtkterm_buffer_clear (GtkTermBuffer *self) {
	self->tail = 0;
	self->dropped = 0;
	self->cr_received = false;
	self->need_to_write_timestamp = false;
}

/**
 * @brief Data was written to the port, show it when local echo is on.
 *
 * @param self The buffer.
 *
 * @param data The bytes written.
 *
 * @param size Number of bytes.
 */
void gtkterm_buffer_echo (GtkTermBuffer *self, const char *data, gsize size) {
	if (self->term_conf->echo)
		gtkterm_buffer_add_data (self, data, size);
}

/**
 * @brief Add a timestamp.
 *
 * @param buffer Room for TIMESTAMP_SIZE bytes.
 *
 * @return unsigned int Length of the timestamp added.
 *
 */
static unsigned int insert_timestamp (char *buffer) {
	struct timespec ts;
	struct tm tm;

	timespec_get (&ts, TIME_UTC);
	localtime_r (&ts.tv_sec, &tm);

	return g_snprintf (buffer, TIMESTAMP_SIZE, "[%d.%02dh.%02dm.%02ds.%03ld] ", tm.tm_yday, tm.tm_hour, tm.tm_min,
					   tm.tm_sec, ts.tv_nsec / 1000000L);
}
