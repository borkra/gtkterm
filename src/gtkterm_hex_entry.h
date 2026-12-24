/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_hex_entry.h                                                  */
/* -------------------                                                  */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_hex_entry.c                            */
/************************************************************************/

#ifndef GTKTERM_HEX_ENTRY_H
#define GTKTERM_HEX_ENTRY_H

#include <gtk/gtk.h>

#include "gtkterm_window.h"

GtkWidget *gtkterm_hex_entry_new (GtkTermWindow *);

#endif // GTKTERM_HEX_ENTRY_H
