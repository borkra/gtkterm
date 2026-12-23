/************************************************************************/
/* gtkterm_configuration_save.h                                         */
/* ----------------------------                                         */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Saving a configuration needs the port and terminal types        */
/*                                                                      */
/* This GtkTerm is free software: you can redistribute it and/or modify */
/* it under the terms of the GNU  General Public License as published   */
/* by the Free Software Foundation, either version 3 of the License,    */
/* or (at your option) any later version.                               */
/*                                                                      */
/* GtkTerm is distributed in the hope that it will be useful, but       */
/* WITHOUT ANY WARRANTY; without even the implied warranty of           */
/* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.                 */
/* See the GNU General Public License for more details.                 */
/*                                                                      */
/* You should have received a copy of the GNU General Public License    */
/* along with GtkTerm If not, see <https://www.gnu.org/licenses/>.      */
/************************************************************************/

#ifndef GTKTERM_CONFIGURATION_SAVE_H
#define GTKTERM_CONFIGURATION_SAVE_H

#include "gtkterm_configuration.h"
#include "gtkterm_serial_port.h"
#include "gtkterm_terminal.h"

gboolean gtkterm_configuration_save_section (GtkTermConfiguration *, const char *, port_config_t *, term_config_t *);

#endif // GTKTERM_CONFIGURATION_SAVE_H
