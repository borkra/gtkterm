/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_actions.h                                                    */
/* -----------------                                                    */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_actions.c                              */
/************************************************************************/

#ifndef GTKTERM_ACTIONS_H
#define GTKTERM_ACTIONS_H

#include <gtk/gtk.h>

#include "gtkterm_window.h"

void gtkterm_actions_add (GtkTermWindow *);
void gtkterm_actions_set_sending (GtkTermWindow *, gboolean);
void gtkterm_actions_update (GtkTermWindow *);
void gtkterm_actions_set_accels (GtkApplication *, gboolean);

#endif // GTKTERM_ACTIONS_H
