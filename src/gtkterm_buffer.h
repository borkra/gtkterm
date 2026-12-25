/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_buffer.h                                                   	*/
/* ----------------                                                    	*/
/*           GTKTerm Software                                          	*/
/*                      (c) Julien Schmitt                             	*/
/*                                                                     	*/
/* ------------------------------------------------------------------- 	*/
/*                                                                     	*/
/*   Purpose                                                           	*/
/*      Include file for GtkTermBuffer                                	*/
/************************************************************************/

#ifndef GTKTERM_BUFFER_H
#define GTKTERM_BUFFER_H

#include "gtkterm_terminal.h"

typedef struct _GtkTermBuffer GtkTermBuffer;

GtkTermBuffer *gtkterm_buffer_new (GtkTermTerminal *, term_config_t *);
void gtkterm_buffer_free (GtkTermBuffer *);
void gtkterm_buffer_add_data (GtkTermBuffer *, const char *, gsize);
void gtkterm_buffer_echo (GtkTermBuffer *, const char *, gsize);
const char *gtkterm_buffer_get_data (GtkTermBuffer *, size_t *);
void gtkterm_buffer_clear (GtkTermBuffer *);
size_t gtkterm_buffer_get_dropped (GtkTermBuffer *);

#endif // GTKTERM_BUFFER_H
