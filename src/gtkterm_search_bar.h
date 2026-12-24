/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_search_bar.h                                                 */
/* --------------------                                                 */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_search_bar.c                           */
/************************************************************************/

#ifndef GTKTERM_SEARCH_BAR_H
#define GTKTERM_SEARCH_BAR_H

#include <gtk/gtk.h>
#include <vte/vte.h>

GtkWidget *gtkterm_search_bar_new (GtkWindow *, VteTerminal *);
void gtkterm_search_bar_toggle (GtkWidget *);

#endif // GTKTERM_SEARCH_BAR_H
