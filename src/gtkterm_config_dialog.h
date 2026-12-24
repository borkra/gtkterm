/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_config_dialog.h                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_config_dialog.c                        */
/************************************************************************/

#ifndef GTKTERM_CONFIG_DIALOG_H
#define GTKTERM_CONFIG_DIALOG_H

#include <gtk/gtk.h>

#include "gtkterm_window.h"

void gtkterm_config_dialog_load (GtkTermWindow *);
void gtkterm_config_dialog_save (GtkTermWindow *);
void gtkterm_config_dialog_delete (GtkTermWindow *);

#endif // GTKTERM_CONFIG_DIALOG_H
