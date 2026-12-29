/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_configuration.h                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for gtkterm_configuration.c                        */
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
void gtkterm_configuration_clear (port_config_t *, term_config_t *);
char *gtkterm_configuration_open (GtkTermConfiguration *);
gboolean gtkterm_configuration_has_failed (GtkTermConfiguration *);
void gtkterm_configuration_load (GtkTermConfiguration *, const char *, port_config_t *, term_config_t *);
gboolean gtkterm_configuration_save (GtkTermConfiguration *, const char *, const port_config_t *, const term_config_t *,
									 GError **);
void gtkterm_configuration_set (GtkTermConfiguration *, const char *, const char *, const char *);
void gtkterm_configuration_print (GtkTermConfiguration *, const char *);
char **gtkterm_configuration_get_sections (GtkTermConfiguration *);
gboolean gtkterm_configuration_has_section (GtkTermConfiguration *, const char *);
gboolean gtkterm_configuration_delete_section (GtkTermConfiguration *, const char *, GError **);
void gtkterm_configuration_load_macros (GtkTermConfiguration *, const char *);

G_END_DECLS

#endif // GTKTERM_CONFIGURATION_H
