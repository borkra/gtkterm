/************************************************************************/
/* gtkterm_file_transfer.c                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Send files to the port and save the received data               */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
/*                                                                      */
/* This GtkTerm is free software: you can redistribute it and/or modify */
/* it under the terms of the GNU  General Public License as published   */
/* by the Free Software Foundation, either version 3 of the License,    */
/* or (at your option) any later version.                               */
/*                                                                      */
/* GtkTerm is distributed in the hope that it will be useful, but       */
/* WITHOUT ANY WARRANTY; without even the implied warranty of           */
/* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.                 */
/* See the GNU General Public License for more details.                 */
/*                                                                      */
/* You should have received a copy of the GNU General Public License    */
/* along with GtkTerm If not, see <https://www.gnu.org/licenses/>.      */
/************************************************************************/

#include <limits.h>
#include <errno.h>
#include <stdio.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>

#include "gtkterm_terminal.h"
#include "gtkterm_tx_queue.h"
#include "gtkterm_actions.h"
#include "gtkterm_file_transfer.h"

/** The last file used, offered again in the next dialog */
static char *last_file = NULL;

/**
 * @brief A file operation waiting for the user or the port.
 */
typedef struct {
	GtkTermWindow *window;			/**< The window which started it			*/
	gboolean text;					/**< Script resp. ASCII instead of binary	*/
	GtkWindow *progress_window;		/**< Progress of a transfer					*/
	GtkProgressBar *progress;	/**< Progress of the transfer */
	GtkTermTxQueue *queue;	/**< Queue which sends the file */

} GtkTermFileJob;

/**
 * @brief Create the state of one file dialog.
 *
 * @param window The main window.
 *
 * @param text TRUE to treat the file as text.
 *
 * @return The job, freed with job_free().
 */
static GtkTermFileJob *job_new (GtkTermWindow *window, gboolean text) {
	GtkTermFileJob *job = g_new0 (GtkTermFileJob, 1);

	job->window = g_object_ref (window);
	job->text = text;

	return job;
}

/**
 * @brief Free the state of a file dialog.
 *
 * @param job State of the file transfer.
 */
static void job_free (GtkTermFileJob *job) {
	g_object_unref (job->window);
	g_clear_object (&job->queue);
	g_free (job);
}

/**
 * @brief The last used file, else the one given with --term_raw_filename
 *
 * @param window The main window.
 *
 * @return The file to preselect, or NULL.
 */
static const char *data_file (GtkTermWindow *window) {
	return last_file != NULL ? last_file :
		   gtkterm_terminal_get_config (gtkterm_window_get_terminal (window))->default_file;
}

/**
 * @brief Show a file dialog, the callback receives the job
 *
 * @param job State handed to the callback.
 *
 * @param title Title of the dialog.
 *
 * @param save TRUE to choose a file to write.
 *
 * @param initial File to preselect, or NULL.
 *
 * @param callback Called with the answer.
 */
static void run_dialog (GtkTermFileJob *job, const char *title, gboolean save, const char *initial,
						GAsyncReadyCallback callback) {
	GtkFileDialog *dialog = gtk_file_dialog_new ();

	gtk_file_dialog_set_title (dialog, title);

	if (initial != NULL) {
		g_autoptr (GFile) file = g_file_new_for_path (initial);

		gtk_file_dialog_set_initial_file (dialog, file);
	}

	if (save)
		gtk_file_dialog_save (dialog, GTK_WINDOW (job->window), NULL, callback, job);
	else
		gtk_file_dialog_open (dialog, GTK_WINDOW (job->window), NULL, callback, job);

	g_object_unref (dialog);
}

/**
 * @brief The chosen file name, NULL if the dialog was cancelled
 *
 * @param window The window which shows an error.
 *
 * @param source The file dialog.
 *
 * @param result The answer.
 *
 * @param save TRUE if the file is written.
 *
 * @return The file name, to be freed, or NULL.
 */
static char *finish_dialog (GtkTermWindow *window, GObject *source, GAsyncResult *result, gboolean save) {
	g_autoptr (GError) error = NULL;
	g_autoptr (GFile) file = save ? gtk_file_dialog_save_finish (GTK_FILE_DIALOG (source), result, &error)
								  : gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, &error);

	/** Closing the dialog is not an error */
	if (error != NULL && !g_error_matches (error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
		gtkterm_show_infobar (window, error->message, GTK_MESSAGE_ERROR);

	return file != NULL ? g_file_get_path (file) : NULL;
}

/**
 * @brief Report that a file cannot be opened.
 *
 * @param window The main window.
 *
 * @param filename The file, errno holds the reason.
 */
static void show_file_error (GtkTermWindow *window, const char *filename) {
	int reason = errno;
	char message[PATH_MAX + 256];

	g_snprintf (message, sizeof message, _("Cannot open file %s: %s"), filename, g_strerror (reason));

	gtkterm_show_infobar (window, message, GTK_MESSAGE_ERROR);
}

/* ---- Sending ---- */

/**
 * @brief Show how much of the file is sent.
 *
 * @param queue Not used.
 *
 * @param written Bytes sent.
 *
 * @param total Size of the file.
 *
 * @param job State of the file transfer.
 */
static void on_progress (GtkTermTxQueue *queue G_GNUC_UNUSED, gint64 written, gint64 total, GtkTermFileJob *job) {
	if (total > 0)
		gtk_progress_bar_set_fraction (job->progress, (double)written / total);
}

/**
 * @brief Disconnect from the queue and close the progress window
 *
 * @param job State of the file transfer.
 */
static void transfer_end (GtkTermFileJob *job) {
	g_signal_handlers_disconnect_by_data (job->queue, job);
	gtkterm_terminal_set_sending_file (gtkterm_window_get_terminal (job->window), FALSE);
	gtk_window_destroy (job->progress_window);
	job_free (job);
}

/**
 * @brief Report a failed transfer and close the progress window.
 *
 * @param queue Not used.
 *
 * @param success FALSE if the file was not sent.
 *
 * @param job State of the file transfer.
 */
static void on_file_done (GtkTermTxQueue *queue G_GNUC_UNUSED, gboolean success, GtkTermFileJob *job) {
	if (!success)
		gtkterm_show_infobar (job->window, _("Error sending file"), GTK_MESSAGE_ERROR);

	transfer_end (job);
}

/**
 * @brief Abort the transfer when the progress window is closed.
 *
 * @param window The window.
 *
 * @param job State of the file transfer.
 *
 * @return FALSE, so the window closes.
 */
static gboolean on_transfer_close_request (GtkWindow *window G_GNUC_UNUSED, GtkTermFileJob *job) {
	g_signal_handlers_disconnect_by_data (job->queue, job);
	gtkterm_tx_queue_abort (job->queue);
	gtkterm_terminal_set_sending_file (gtkterm_window_get_terminal (job->window), FALSE);
	job_free (job);

	return FALSE;
}

/**
 * @brief Close the window of the button.
 *
 * @param button The button.
 *
 * @param user_data Not used.
 */
static void on_cancel_clicked (GtkButton *button, gpointer user_data G_GNUC_UNUSED) {
	gtk_window_close (GTK_WINDOW (gtk_widget_get_root (GTK_WIDGET (button))));
}

/**
 * @brief Start sending the chosen file.
 *
 * @param source The object which finished.
 *
 * @param result The result.
 *
 * @param data Data given when the callback was connected.
 */
static void on_send_response (GObject *source, GAsyncResult *result, gpointer data) {
	GtkTermFileJob *job = data;
	GtkTermTerminal *terminal = gtkterm_window_get_terminal (job->window);
	term_config_t *conf = gtkterm_terminal_get_config (terminal);
	g_autofree char *filename = finish_dialog (job->window, source, result, FALSE);
	g_autoptr (GError) error = NULL;

	if (filename == NULL) {
		job_free (job);
		return;
	}

	g_set_str (&last_file, filename);

	g_autoptr (GtkBuilderScope) scope = gtk_builder_cscope_new ();
	g_autoptr (GtkBuilder) builder = gtk_builder_new ();

	gtk_builder_cscope_add_callback_symbols (GTK_BUILDER_CSCOPE (scope),
		"close_all", G_CALLBACK (on_cancel_clicked),
		NULL);
	gtk_builder_set_scope (builder, scope);
	gtk_builder_add_from_resource (builder, "/com/github/jeija/gtkterm/file_transfer_dialog.ui", NULL);

	job->progress_window = GTK_WINDOW (gtk_builder_get_object (builder, "file_transfer_window"));
	job->progress = GTK_PROGRESS_BAR (gtk_builder_get_object (builder, "file_transfer_progress"));
	job->queue = g_object_ref (gtkterm_serial_port_get_tx_queue (gtkterm_terminal_get_serial_port (terminal)));

	GtkTermTxFileOptions options = {
		.text_mode = job->text,
		.crlf_auto = conf->auto_lf || conf->auto_cr,
		.line_delay = conf->delay,
		.wait_char = conf->char_queue > 0 ? conf->char_queue : -1,
	};

	g_signal_connect (job->queue, "progress", G_CALLBACK (on_progress), job);
	g_signal_connect (job->queue, "file-done", G_CALLBACK (on_file_done), job);
	gtkterm_terminal_set_sending_file (terminal, TRUE);

	gtk_window_set_transient_for (job->progress_window, GTK_WINDOW (job->window));
	gtk_window_set_title (job->progress_window, _("Transfer in progress..."));

	g_signal_connect (job->progress_window, "close-request", G_CALLBACK (on_transfer_close_request), job);
	gtk_window_present (job->progress_window);

	if (!gtkterm_tx_queue_send_file (job->queue, filename, &options, &error)) {
		gtkterm_show_infobar (job->window, error != NULL ? error->message : _("Error sending file"), GTK_MESSAGE_ERROR);
		transfer_end (job);
	}
}

/**
 * @brief Choose a file and send it to the port.
 *
 * @param window The window with the terminal.
 *
 * @param script Send line by line with the configured delay.
 */
void gtkterm_file_transfer_send (GtkTermWindow *window, gboolean script) {
	run_dialog (job_new (window, script), script ? _("Execute Script File") : _("Send Binary File"),
				FALSE, data_file (window), on_send_response);
}

/* ---- Saving ---- */

/**
 * @brief Write the received data to the chosen file.
 *
 * @param source The object which finished.
 *
 * @param result The result.
 *
 * @param data Data given when the callback was connected.
 */
static void on_save_response (GObject *source, GAsyncResult *result, gpointer data) {
	GtkTermFileJob *job = data;
	g_autofree char *filename = finish_dialog (job->window, source, result, TRUE);
	gsize length;

	if (filename != NULL) {
		g_set_str (&last_file, filename);

		const char *bytes = gtkterm_terminal_get_data (gtkterm_window_get_terminal (job->window), &length);
		FILE *file = g_fopen (filename, "w");

		if (file == NULL) {
			show_file_error (job->window, filename);
		} else {
			for (gsize i = 0; i < length; i++) {
				/** An ASCII file only keeps text and line ends */
				if (!job->text || (unsigned char)bytes[i] > 0x1F || bytes[i] == '\n' || bytes[i] == '\r')
					fputc (bytes[i], file);
			}

			if (fclose (file) != 0)
				show_file_error (job->window, filename);
		}
	}

	job_free (job);
}

/**
 * @brief Save the received data.
 *
 * @param window The window with the terminal.
 *
 * @param ascii Leave out control characters.
 */
void gtkterm_file_transfer_save (GtkTermWindow *window, gboolean ascii) {
	run_dialog (job_new (window, ascii), ascii ? _("Save ASCII File") : _("Save RAW File"),
				TRUE, data_file (window), on_save_response);
}

/* ---- Logging ---- */

/**
 * @brief Start logging to the chosen file.
 *
 * @param source The object which finished.
 *
 * @param result The result.
 *
 * @param data Data given when the callback was connected.
 */
static void on_log_response (GObject *source, GAsyncResult *result, gpointer data) {
	GtkTermFileJob *job = data;
	g_autofree char *filename = finish_dialog (job->window, source, result, TRUE);
	g_autoptr (GError) error = NULL;

	if (filename != NULL &&
		!gtkterm_log_start (gtkterm_terminal_get_log (gtkterm_window_get_terminal (job->window)), filename, &error))
		gtkterm_show_infobar (job->window, error->message, GTK_MESSAGE_ERROR);

	gtkterm_actions_update (job->window);
	job_free (job);
}

/**
 * @brief Choose a log file and start logging.
 *
 * @param window The main window.
 */
void gtkterm_file_transfer_log (GtkTermWindow *window) {
	GtkTermLog *log = gtkterm_terminal_get_log (gtkterm_window_get_terminal (window));

	run_dialog (job_new (window, TRUE), _("Log to file"), TRUE, gtkterm_log_get_filename (log), on_log_response);
}
