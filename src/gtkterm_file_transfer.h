/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_file_transfer.h                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_file_transfer.c                        */
/************************************************************************/

#ifndef GTKTERM_FILE_TRANSFER_H
#define GTKTERM_FILE_TRANSFER_H

#include <gtk/gtk.h>

#include "gtkterm_window.h"

void gtkterm_file_transfer_send (GtkTermWindow *, gboolean);
void gtkterm_file_transfer_cancel (GtkTermWindow *);
void gtkterm_file_transfer_save (GtkTermWindow *, gboolean);
void gtkterm_file_transfer_log (GtkTermWindow *);

#endif // GTKTERM_FILE_TRANSFER_H
