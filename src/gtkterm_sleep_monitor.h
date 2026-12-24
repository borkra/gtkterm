/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_sleep_monitor.h                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for GtkTermSleepMonitor                            */
/************************************************************************/

#ifndef GTKTERM_SLEEP_MONITOR_H
#define GTKTERM_SLEEP_MONITOR_H

#include <gio/gio.h>

G_BEGIN_DECLS

#define GTKTERM_TYPE_SLEEP_MONITOR gtkterm_sleep_monitor_get_type ()
G_DECLARE_FINAL_TYPE (GtkTermSleepMonitor, gtkterm_sleep_monitor, GTKTERM, SLEEP_MONITOR, GObject)
typedef struct _GtkTermSleepMonitor GtkTermSleepMonitor;

GtkTermSleepMonitor *gtkterm_sleep_monitor_new (void);

G_END_DECLS

#endif // GTKTERM_SLEEP_MONITOR_H
