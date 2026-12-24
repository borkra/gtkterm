/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_modem_monitor.h                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_modem_monitor.c                        */
/************************************************************************/

#ifndef GTKTERM_MODEM_MONITOR_H
#define GTKTERM_MODEM_MONITOR_H

#include <glib.h>

G_BEGIN_DECLS

/** @brief Watches the modem lines of an open port */
typedef struct _GtkTermModemMonitor GtkTermModemMonitor;

/** @brief Called in the main loop when the lines may have changed */
typedef void (*GtkTermModemChanged) (gpointer user_data);

GtkTermModemMonitor *gtkterm_modem_monitor_new (int, GtkTermModemChanged, gpointer);
void gtkterm_modem_monitor_free (GtkTermModemMonitor *);

G_END_DECLS

#endif // GTKTERM_MODEM_MONITOR_H
