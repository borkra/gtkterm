/************************************************************************/
/* gtkterm_configuration.h                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_configuration.c                        */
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

#ifndef GTKTERM_CONFIGURATION_H
#define GTKTERM_CONFIGURATION_H

#include <gio/gio.h>

/** Defined in gtkterm_serial_port.h and gtkterm_terminal.h */
typedef struct port_config port_config_t;
typedef struct term_config term_config_t;

G_BEGIN_DECLS

#define GTKTERM_TYPE_CONFIGURATION gtkterm_configuration_get_type ()
G_DECLARE_FINAL_TYPE (GtkTermConfiguration, gtkterm_configuration, GTKTERM, CONFIGURATION, GObject)
typedef struct _GtkTermConfiguration GtkTermConfiguration;

GtkTermConfiguration *gtkterm_configuration_new (void);
char *gtkterm_configuration_open (GtkTermConfiguration *);
void gtkterm_configuration_load (GtkTermConfiguration *, const char *, port_config_t *, term_config_t *);
gboolean gtkterm_configuration_save (GtkTermConfiguration *, const char *, const port_config_t *, const term_config_t *, GError **);
void gtkterm_configuration_set (GtkTermConfiguration *, const char *, const char *, const char *);
void gtkterm_configuration_print (GtkTermConfiguration *, const char *);
char **gtkterm_configuration_get_sections (GtkTermConfiguration *);
gboolean gtkterm_configuration_has_section (GtkTermConfiguration *, const char *);
gboolean gtkterm_configuration_delete_section (GtkTermConfiguration *, const char *, GError **);
void gtkterm_configuration_load_macros (GtkTermConfiguration *, const char *);

G_END_DECLS

#endif // GTKTERM_CONFIGURATION_H
