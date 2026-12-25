/***********************************************************************/
/* files.c (fichier.c)                                                 */
/* ---------                                                           */
/*           GTKTerm Software                                          */
/*                      (c) Julien Schmitt                             */
/*                                                                     */
/* ------------------------------------------------------------------- */
/*                                                                     */
/*   Purpose                                                           */
/*      Raw / text file transfer management                            */
/*      Ported to GTK4                                                 */
/*                                                                     */
/***********************************************************************/

#include <gtk/gtk.h>
#include <stdio.h>
#include <errno.h>

#include "term_config.h"
#include "interface.h"
#include "serial.h"
#include "txqueue.h"
#include "buffer.h"

#include <glib/gi18n.h>

/* Global variables */
static FILE *Fic;
static gint last_pct = -1;
static gboolean cancelled = FALSE;
gchar *fic_defaut = NULL;

/* Local functions prototype */
static void on_file_progress(goffset written, goffset total, gpointer user_data);
static void on_file_done(gboolean success, gpointer user_data);

/* ---- Send RAW file ---- */

/* Completes an open or save dialog, returns the selected path (caller owns it)
 * or NULL on cancel/error. */
static gchar *finish_file_dialog(GObject *source, GAsyncResult *result,
                                 gboolean is_save, const gchar *err_msg)
{
	gchar *fileName;
	GError *error = NULL;

	GFile *file = is_save
	    ? gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), result, &error)
	    : gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, &error);
	if (!file)
	{
		if (!g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
			show_message(MSG_ERR, err_msg);
		g_clear_error(&error);
		return NULL;
	}

	fileName = g_file_get_path(file);
	g_object_unref(file);
	return fileName;
}

/* Shared body for save-raw and save-ascii: opens fileName for writing,
 * drains the buffer through writer, then takes ownership of fileName. */
static void save_to_file(gchar *fileName, void (*writer)(const char *, gsize))
{
	Fic = fopen(fileName, "w");
	if (Fic == NULL)
	{
		show_messagef(MSG_ERR, _("Cannot open file %s: %s\n"),
		              fileName, g_strerror(errno));
		g_free(fileName);
	}
	else
	{
		g_free(fic_defaut);
		fic_defaut = fileName;
		write_buffer_with_func(writer);
		fclose(Fic);
	}
}

static void run_file_dialog(const gchar *title, gboolean is_save,
                            GAsyncReadyCallback callback)
{
	GtkFileDialog *dialog = gtk_file_dialog_new();

	gtk_file_dialog_set_title(dialog, title);
	gtk_file_dialog_set_modal(dialog, TRUE);

	if (fic_defaut != NULL)
	{
		GFile *f = g_file_new_for_path(fic_defaut);
		gtk_file_dialog_set_initial_file(dialog, f);
		g_object_unref(f);
	}

	if (is_save)
		gtk_file_dialog_save(dialog, Fenetre, NULL, callback, NULL);
	else
		gtk_file_dialog_open(dialog, Fenetre, NULL, callback, NULL);
	g_object_unref(dialog);
}

static void start_transfer(const gchar *fileName, gboolean text_mode)
{
	gtk_label_set_text(GTK_LABEL(StatusBar), _("Transfer in progress..."));
	last_pct = -1;
	interface_show_transfer(TRUE);
	if (!txqueue_send_file(fileName, text_mode, on_file_progress, on_file_done, NULL))
	{
		show_messagef(MSG_ERR, _("Cannot open file %s: %s\n"), fileName, g_strerror(errno));
		gtk_label_set_text(GTK_LABEL(StatusBar), "");
		interface_show_transfer(FALSE);
	}
}

static void on_send_raw_response(GObject *source, GAsyncResult *result, gpointer data G_GNUC_UNUSED)
{
	gchar *fileName = finish_file_dialog(source, result, FALSE, _("Error opening file\n"));
	if (!fileName)
		return;

	g_free(fic_defaut);
	fic_defaut = fileName;

	start_transfer(fileName, FALSE);
}

void send_raw_file(GSimpleAction *action G_GNUC_UNUSED, GVariant *param G_GNUC_UNUSED, gpointer data G_GNUC_UNUSED)
{
	run_file_dialog(_("Send Binary File"), FALSE, on_send_raw_response);
}

static void on_send_text_response(GObject *source, GAsyncResult *result, gpointer data G_GNUC_UNUSED)
{
	gchar *fileName = finish_file_dialog(source, result, FALSE, _("Error opening file\n"));
	if (!fileName)
		return;

	g_free(fic_defaut);
	fic_defaut = fileName;

	start_transfer(fileName, TRUE);
}

void send_text_file(GSimpleAction *action G_GNUC_UNUSED, GVariant *param G_GNUC_UNUSED, gpointer data G_GNUC_UNUSED)
{
	run_file_dialog(_("Execute Script File"), FALSE, on_send_text_response);
}

/* File transfer progress and done callbacks ---- */

static void on_file_progress(goffset written, goffset total, gpointer data G_GNUC_UNUSED)
{
	gint pct = (total > 0) ? (gint)((written * 100) / total) : 0;
	if (pct != last_pct)
	{
		last_pct = pct;
		interface_set_transfer_progress(pct / 100.0);
	}
}

static void on_file_done(gboolean success, gpointer data G_GNUC_UNUSED)
{
	interface_show_transfer(FALSE);
	if (!success && !cancelled)
		show_message(MSG_ERR, _("Error sending file\n"));
}

/* Stop the file being sent, without reporting it as an error */
static void abort_transfer(void)
{
	cancelled = TRUE;
	txqueue_abort();
	cancelled = FALSE;
}

void cancel_send(GSimpleAction *action G_GNUC_UNUSED, GVariant *param G_GNUC_UNUSED, gpointer data G_GNUC_UNUSED)
{
	abort_transfer();
}

void files_cancel_send(void)
{
	abort_transfer();
}

void write_file(const char *data, gsize size)
{
	fwrite(data, size, 1, Fic);
}

static void write_ascii_file(const char *data, gsize size)
{
	/* Use a static chunk buffer to avoid a heap allocation up to BUFFER_SIZE
	 * (128 KB) on every save.  Flush when full; stdio buffers the fwrites. */
	static char cleanbuff[4096];
	gsize newsize = 0;
	gsize x;
	for (x = 0; x < size; ++x)
	{
		if (data[x] > 0x1F || data[x] == 0x0A || data[x] == 0x0D)
		{
			cleanbuff[newsize++] = data[x];
			if (newsize == sizeof(cleanbuff))
			{
				fwrite(cleanbuff, newsize, 1, Fic);
				newsize = 0;
			}
		}
	}
	if (newsize > 0)
		fwrite(cleanbuff, newsize, 1, Fic);
}


/* ---- Save RAW file ---- */

static void on_save_raw_response(GObject *source, GAsyncResult *result, gpointer data G_GNUC_UNUSED)
{
	gchar *fileName = finish_file_dialog(source, result, TRUE, _("File error\n"));
	if (fileName)
		save_to_file(fileName, write_file);
}

void save_raw_file(GSimpleAction *action G_GNUC_UNUSED, GVariant *param G_GNUC_UNUSED, gpointer data G_GNUC_UNUSED)
{
	run_file_dialog(_("Save RAW File"), TRUE, on_save_raw_response);
}


/* ---- Save ASCII file ---- */

static void on_save_ascii_response(GObject *source, GAsyncResult *result, gpointer data G_GNUC_UNUSED)
{
	gchar *fileName = finish_file_dialog(source, result, TRUE, _("File error\n"));
	if (fileName)
		save_to_file(fileName, write_ascii_file);
}

void save_ascii_file(GSimpleAction *action G_GNUC_UNUSED, GVariant *param G_GNUC_UNUSED, gpointer data G_GNUC_UNUSED)
{
	run_file_dialog(_("Save ASCII File"), TRUE, on_save_ascii_response);
}

void files_cleanup(void)
{
	g_free(fic_defaut);
	fic_defaut = NULL;
}
