/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_log.h                                                        */
/* -------------                                                        */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for GtkTermLog                                     */
/************************************************************************/

#ifndef GTKTERM_LOG_H
#define GTKTERM_LOG_H

#include <gio/gio.h>

/** Flush to disk after this many bytes */
#define GTKTERM_LOG_FLUSH_THRESHOLD 4096

G_BEGIN_DECLS

#define GTKTERM_TYPE_LOG gtkterm_log_get_type ()
G_DECLARE_FINAL_TYPE (GtkTermLog, gtkterm_log, GTKTERM, LOG, GObject)
typedef struct _GtkTermLog GtkTermLog;

GtkTermLog *gtkterm_log_new (void);

gboolean gtkterm_log_start (GtkTermLog *, const char *, GError **);
void gtkterm_log_stop (GtkTermLog *);
gboolean gtkterm_log_clear (GtkTermLog *, GError **);
void gtkterm_log_set_paused (GtkTermLog *, gboolean);
gboolean gtkterm_log_write (GtkTermLog *, const char *, gsize, GError **);
gboolean gtkterm_log_is_open (GtkTermLog *);
gboolean gtkterm_log_is_paused (GtkTermLog *);
const char *gtkterm_log_get_filename (GtkTermLog *);

G_END_DECLS

#endif // GTKTERM_LOG_H
