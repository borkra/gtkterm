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
/*                                                                      */
/* This GtkTerm is free software: you can redistribute it and/or modify	*/ 
/* it under the terms of the GNU  General Public License as published  	*/
/* by the Free Software Foundation, either version 3 of the License,   	*/
/* or (at your option) any later version.							   	*/
/*																	   	*/
/* GtkTerm is distributed in the hope that it will be useful, but	   	*/
/* WITHOUT ANY WARRANTY; without even the implied warranty of 		   	*/
/* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. 			   	*/
/* See the GNU General Public License for more details.					*/
/*																		*/
/* You should have received a copy of the GNU General Public License 	*/
/* along with GtkTerm If not, see <https://www.gnu.org/licenses/>. 		*/
/*                                                                     	*/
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
