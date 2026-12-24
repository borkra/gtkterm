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

#ifndef GTMTERM_BUFFER_H
#define GTKTERM_BUFFER_H

/**
 * @brief  Enum buffer_error id.
 * 
 * Many of the gtk_buffer functions return
 * an error id.
 */
typedef enum {
	GTKTERM_BUFFER_SUCCESS,
	GTKTERM_BUFFER_NOT_INITALIZED,
	GTKTERM_BUFFER_OVERFLOW,
	GTKTERM_BUFFER_LAST

} GtkTermBufferState;

G_BEGIN_DECLS

#define GTKTERM_TYPE_BUFFER gtkterm_buffer_get_type ()
G_DECLARE_FINAL_TYPE (GtkTermBuffer, gtkterm_buffer, GTKTERM, BUFFER, GObject)
typedef struct _GtkTermBuffer GtkTermBuffer;

GtkTermBuffer *gtkterm_buffer_new (GtkTermSerialPort *, term_config_t *);

G_END_DECLS

GtkTermBufferState gtkterm_buffer_get_status (GtkTermBuffer *);
GError *gtkterm_buffer_get_error (GtkTermBuffer*);
void gtkterm_buffer_add_data (GtkTermBuffer *, const char *, gsize);
void gtkterm_buffer_echo (GtkTermBuffer *, const char *, gsize);
const char *gtkterm_buffer_get_data (GtkTermBuffer *, size_t *);
void gtkterm_buffer_clear (GtkTermBuffer *);

#endif // GTKTERM_BUFFER_H