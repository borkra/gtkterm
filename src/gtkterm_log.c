/************************************************************************/
/* gtkterm_log.c                                                        */
/* -------------                                                        */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Log the data of a terminal to a file                            */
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

#include <errno.h>
#include <stdio.h>

#include <glib/gi18n.h>
#include <glib/gstdio.h>

#include "gtkterm_log.h"

/** @brief The log object */
struct _GtkTermLog {
	GObject parent_instance;

	FILE *file;				/**< The log file, NULL if not logging			*/
	char *filename;			/**< Last used file, kept as the next default	*/
	gboolean paused;		/**< Discard data while TRUE					*/
	gsize unflushed;		/**< Bytes written since the last flush			*/
};

G_DEFINE_TYPE (GtkTermLog, gtkterm_log, G_TYPE_OBJECT)

/**
 * @brief Create a new log object.
 *
 * @return The log object.
 */
GtkTermLog *gtkterm_log_new (void) {

	return g_object_new (GTKTERM_TYPE_LOG, NULL);
}

/**
 * @brief Set a GError from errno
 *
 * @param error Return location.
 *
 * @param format Message with the file name and the reason.
 *
 * @param filename The file.
 */
static void gtkterm_log_set_error (GError **error, const char *format, const char *filename) {
	int saved = errno;

	g_set_error (error, G_IO_ERROR, g_io_error_from_errno (saved), format, filename, g_strerror (saved));
}

/**
 * @brief Start logging, appending to the file.
 *
 * A running log is closed first.
 *
 * @return FALSE if the file cannot be opened.
 *
 * @param self The log.
 *
 * @param filename File to write to.
 *
 * @param error Return location, or NULL.
 */
gboolean gtkterm_log_start (GtkTermLog *self, const char *filename, GError **error) {
	g_return_val_if_fail (filename != NULL && *filename != '\0', FALSE);

	/** The argument may be our own filename */
	g_autofree char *name = g_strdup (filename);

	gtkterm_log_stop (self);

	self->file = g_fopen (name, "a");
	if (self->file == NULL) {
		gtkterm_log_set_error (error, _ ("Cannot open file %s: %s"), name);
		return FALSE;
	}

	g_free (self->filename);
	self->filename = g_steal_pointer (&name);

	return TRUE;
}

/**
 * @brief Stop logging and close the file.
 *
 * @param self The log.
 */
void gtkterm_log_stop (GtkTermLog *self) {

	g_clear_pointer (&self->file, fclose);
	self->paused = FALSE;
	self->unflushed = 0;
}

/**
 * @brief Truncate the running log.
 *
 * @return FALSE if the file cannot be reopened, logging is then stopped.
 *
 * @param self The log.
 *
 * @param error Return location, or NULL.
 */
gboolean gtkterm_log_clear (GtkTermLog *self, GError **error) {

	if (self->file == NULL)
		return TRUE;

	/** freopen() closes the stream also when it fails */
	self->file = freopen (self->filename, "w", self->file);
	self->unflushed = 0;

	if (self->file == NULL) {
		gtkterm_log_set_error (error, _ ("Cannot open file %s: %s"), self->filename);
		gtkterm_log_stop (self);
		return FALSE;
	}

	return TRUE;
}

/**
 * @brief Pause or resume a running log
 *
 * @param self The log.
 *
 * @param paused TRUE to pause.
 */
void gtkterm_log_set_paused (GtkTermLog *self, gboolean paused) {

	self->paused = self->file != NULL && paused;
}

/**
 * @brief Add data to the log. Does nothing if not logging or paused.
 *
 * @return FALSE if writing fails, logging is then stopped.
 *
 * @param self The log.
 *
 * @param data The data.
 *
 * @param length Number of bytes.
 *
 * @param error Return location, or NULL.
 */
gboolean gtkterm_log_write (GtkTermLog *self, const char *data, gsize length, GError **error) {

	if (self->file == NULL || self->paused)
		return TRUE;

	gboolean ok = fwrite (data, 1, length, self->file) == length;

	self->unflushed += length;
	if (ok && self->unflushed >= GTKTERM_LOG_FLUSH_THRESHOLD) {
		ok = fflush (self->file) == 0;
		self->unflushed = 0;
	}

	if (!ok) {
		gtkterm_log_set_error (error, _ ("Failed to log data to %s: %s"), self->filename);
		gtkterm_log_stop (self);
	}

	return ok;
}

/**
 * @brief TRUE while a log file is open
 *
 * @param self The log.
 *
 * @return TRUE if logging.
 */
gboolean gtkterm_log_is_open (GtkTermLog *self) {

	return self->file != NULL;
}

/**
 * @brief TRUE while the log is paused
 *
 * @param self The log.
 *
 * @return TRUE if paused.
 */
gboolean gtkterm_log_is_paused (GtkTermLog *self) {

	return self->paused;
}

/**
 * @brief The current or last used log file, or NULL
 *
 * @param self The log.
 *
 * @return The file name, or NULL.
 */
const char *gtkterm_log_get_filename (GtkTermLog *self) {

	return self->filename;
}

/**
 * @brief Close the file and free the name
 *
 * @param object The log.
 */
static void gtkterm_log_finalize (GObject *object) {
	GtkTermLog *self = GTKTERM_LOG (object);

	gtkterm_log_stop (self);
	g_free (self->filename);

	G_OBJECT_CLASS (gtkterm_log_parent_class)->finalize (object);
}

/**
 * @brief Initializing the log class
 *
 * @param class The class.
 */
static void gtkterm_log_class_init (GtkTermLogClass *class) {

	G_OBJECT_CLASS (class)->finalize = gtkterm_log_finalize;
}

/**
 * @brief A new log is not open
 *
 * @param self The log.
 */
static void gtkterm_log_init (GtkTermLog *self G_GNUC_UNUSED) {
}
