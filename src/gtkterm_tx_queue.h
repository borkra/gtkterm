/************************************************************************/
/* gtkterm_tx_queue.h                                                   */
/* ------------------                                                   */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Include file for GtkTermTxQueue                                 */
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

#ifndef GTKTERM_TX_QUEUE_H
#define GTKTERM_TX_QUEUE_H

#include <gio/gio.h>

/** Number of bytes which can be waiting for transmission */
#define GTKTERM_TX_QUEUE_CAPACITY		65536
/** Abort if nothing can be written for this long (ms) */
#define GTKTERM_TX_QUEUE_STALL_TIMEOUT	5000

/**
 * @brief Writes data to the port.
 *
 * @return The number of bytes written, 0 if the port would block,
 *         or -1 on a fatal error.
 */
typedef gssize (*GtkTermTxWriteFunc) (const char *data, gsize length, gpointer user_data);

/**
 * @brief Options for sending a file.
 */
typedef struct {
	gboolean text_mode;		/**< Line by line with pacing, else raw binary		*/
	gboolean crlf_auto;		/**< Send CR LF for a bare LF (text mode)				*/
	unsigned int line_delay;/**< Pause after each line in ms (text mode)		*/
	int wait_char;			/**< Wait for this character after a line, -1 = off	*/

} GtkTermTxFileOptions;

G_BEGIN_DECLS

#define GTKTERM_TYPE_TX_QUEUE gtkterm_tx_queue_get_type ()
G_DECLARE_FINAL_TYPE (GtkTermTxQueue, gtkterm_tx_queue, GTKTERM, TX_QUEUE, GObject)
typedef struct _GtkTermTxQueue GtkTermTxQueue;
typedef struct _GtkTermBuffer GtkTermBuffer;

GtkTermTxQueue *gtkterm_tx_queue_new (void);
void gtkterm_tx_queue_set_echo (GtkTermTxQueue *, GtkTermBuffer *);

void gtkterm_tx_queue_attach (GtkTermTxQueue *, int, GtkTermTxWriteFunc, gpointer);
void gtkterm_tx_queue_detach (GtkTermTxQueue *);
gsize gtkterm_tx_queue_send (GtkTermTxQueue *, const char *, gsize);
gboolean gtkterm_tx_queue_send_file (GtkTermTxQueue *, const char *, const GtkTermTxFileOptions *, GError **);
void gtkterm_tx_queue_data_received (GtkTermTxQueue *, const char *, gsize);
void gtkterm_tx_queue_abort (GtkTermTxQueue *);
gboolean gtkterm_tx_queue_is_busy (GtkTermTxQueue *);
void gtkterm_tx_queue_set_stall_timeout (GtkTermTxQueue *, unsigned int);

G_END_DECLS

#endif // GTKTERM_TX_QUEUE_H
