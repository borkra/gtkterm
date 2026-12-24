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
