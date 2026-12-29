/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* macros.h                                                             */
/* --------                                                             */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for macros.c                                       */
/************************************************************************/

#ifndef MACROS_H
#define MACROS_H

#include <glib.h>
#include <gdk/gdk.h>

/**
 * @brief A key combination and the text it sends.
 */
typedef struct {
	char *shortcut;       //!< Shortcut of the macro, in accelerator notation
	char *action;         //!< Text to send, with C style escapes
	guint key;            //!< Key of the shortcut, cached by gtkterm_macros_set()
	GdkModifierType mods; //!< Modifiers of the shortcut, cached likewise
	char *data;           //!< Bytes to send, cached by gtkterm_macros_set()
	gsize length;         //!< Number of bytes, which may include zeros
} macro_t;

int macro_count (void);
void gtkterm_macros_set (const macro_t *, int);
void gtkterm_macros_load (GKeyFile *, const char *);
void gtkterm_macros_store (GKeyFile *, const char *);
const macro_t *gtkterm_macros_find (guint, GdkModifierType);

extern macro_t *macros;

#endif // MACROS_H
