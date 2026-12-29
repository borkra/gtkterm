/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_cmdline.h                                                   	*/
/* ------------------                                                 	*/
/*           GTKTerm Software                                          	*/
/*                      (c) Julien Schmitt                             	*/
/*                                                                     	*/
/* ------------------------------------------------------------------- 	*/
/*                                                                     	*/
/*   Purpose                                                           	*/
/*      Include file for GtkTerm commandline functions                 	*/
/************************************************************************/

#ifndef GTKTERM_CMDLINE_H
#define GTKTERM_CMDLINE_H

void gtkterm_add_cmdline_options (GtkTerm *app);
char **gtkterm_cmdline_prepare (int *argc, char **argv);

#endif // GTKTERM_CMDLINE_H
