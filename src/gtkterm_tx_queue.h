/* SPDX-License-Identifier: GPL-3.0-or-later */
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
/************************************************************************/

#ifndef GTKTERM_TX_QUEUE_H
#define GTKTERM_TX_QUEUE_H

#include <gio/gio.h>

/** Number of bytes which can be waiting for transmission */
#define GTKTERM_TX_QUEUE_CAPACITY 65536
/** Abort if nothing can be written for this long (ms) */
#define GTKTERM_TX_QUEUE_STALL_TIMEOUT 5000

/**
 * @brief Writing to the port failed.
 *
 * @param reason The errno of the write.
 *
 * @param user_data The user data.
 */
typedef void (*GtkTermTxFailedFunc) (int reason, gpointer user_data);

/**
 * @brief Options for sending a file.
 */
typedef struct {
	gboolean text_mode;      /**< Line by line with pacing, else raw binary		*/
	gboolean crlf_auto;      /**< Send CR LF for a bare LF (text mode)				*/
	unsigned int line_delay; /**< Pause after each line in ms (text mode)		*/
	int wait_char;           /**< Wait for this character after a line, -1 = off	*/

} GtkTermTxFileOptions;

G_BEGIN_DECLS

#define GTKTERM_TYPE_TX_QUEUE gtkterm_tx_queue_get_type ()
G_DECLARE_FINAL_TYPE (GtkTermTxQueue, gtkterm_tx_queue, GTKTERM, TX_QUEUE, GObject)
typedef struct _GtkTermTxQueue GtkTermTxQueue;
typedef struct _GtkTermBuffer GtkTermBuffer;

GtkTermTxQueue *gtkterm_tx_queue_new (void);
void gtkterm_tx_queue_set_echo (GtkTermTxQueue *, GtkTermBuffer *);

void gtkterm_tx_queue_attach (GtkTermTxQueue *, int, GtkTermTxFailedFunc, gpointer);
void gtkterm_tx_queue_set_half_duplex (GtkTermTxQueue *, int, int, unsigned int);
void gtkterm_tx_queue_detach (GtkTermTxQueue *);
gsize gtkterm_tx_queue_send (GtkTermTxQueue *, const char *, gsize);
gboolean gtkterm_tx_queue_put_file (GtkTermTxQueue *, const char *, const GtkTermTxFileOptions *);
gboolean gtkterm_tx_queue_send_file (GtkTermTxQueue *, const char *, const GtkTermTxFileOptions *, GError **);
void gtkterm_tx_queue_data_received (GtkTermTxQueue *, const char *, gsize);
void gtkterm_tx_queue_abort (GtkTermTxQueue *);

G_END_DECLS

#endif // GTKTERM_TX_QUEUE_H
