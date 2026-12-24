/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_port_dialog.h                                                */
/* ---------------------                                                */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_port_dialog.c                          */
/************************************************************************/

#ifndef GTKTERM_PORT_DIALOG_H
#define GTKTERM_PORT_DIALOG_H

#include <gtk/gtk.h>

#include "gtkterm_terminal.h"

void gtkterm_port_dialog_show (GtkWindow *, GtkTermTerminal *);

#endif // GTKTERM_PORT_DIALOG_H
