/************************************************************************/
/* gtkterm_modem_monitor.c                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Watch the modem lines of the serial port                        */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Port to Gtk4, poll when the driver cannot wait          */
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


#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <sys/ioctl.h>

#include "gtkterm_defaults.h"
#include "gtkterm_modem_monitor.h"

/** @brief The modem monitor */
struct _GtkTermModemMonitor {
	int fd;							/**< The port, not owned								*/
	GtkTermModemChanged changed;	/**< Called when the lines may have changed				*/
	gpointer user_data;				/**< Argument of changed								*/

	pthread_t thread;				/**< Blocks in TIOCMIWAIT								*/
	gboolean threaded;				/**< The thread has to be joined						*/
	int stopping;					/**< Atomic, ask the thread to end						*/
	int finished;					/**< Atomic, the thread is about to return				*/

	GMutex lock;					/**< Protects the two members below						*/
	unsigned int idle_source;		/**< Pending report to the main loop					*/
	gboolean unsupported;			/**< The driver cannot wait for a change				*/

	unsigned int poll_source;		/**< Used when the driver cannot wait					*/
};

/** @brief Only there to interrupt TIOCMIWAIT */
static void on_interrupt (int signal_number G_GNUC_UNUSED) {
}

/**
 * @brief Report the lines while polling.
 *
 * @param user_data The monitor.
 *
 * @return Keep polling.
 */
static gboolean poll_lines (gpointer user_data) {
	GtkTermModemMonitor *self = user_data;

	/** This may free the monitor, which removes this source */
	self->changed (self->user_data);

	return G_SOURCE_CONTINUE;
}

/** @brief Poll the lines from now on */
static void start_polling (GtkTermModemMonitor *self) {
	if (self->poll_source == 0)
		self->poll_source = g_timeout_add (POLL_DELAY, poll_lines, self);
}

/**
 * @brief Handle a report of the thread in the main loop.
 *
 * @param user_data The monitor.
 *
 * @return Remove the source.
 */
static gboolean report (gpointer user_data) {
	GtkTermModemMonitor *self = user_data;

	g_mutex_lock (&self->lock);
	self->idle_source = 0;
	gboolean unsupported = self->unsupported;
	g_mutex_unlock (&self->lock);

	if (unsupported)
		start_polling (self);

	/** Last, as this may free the monitor */
	self->changed (self->user_data);

	return G_SOURCE_REMOVE;
}

/**
 * @brief Pass a change or a missing driver function to the main loop.
 *
 * @param self The monitor.
 *
 * @param unsupported The driver cannot wait for a change.
 */
static void schedule_report (GtkTermModemMonitor *self, gboolean unsupported) {
	g_mutex_lock (&self->lock);
	self->unsupported |= unsupported;
	if (self->idle_source == 0)
		self->idle_source = g_idle_add (report, self);
	g_mutex_unlock (&self->lock);
}

/**
 * @brief Wait for the lines to change.
 *
 * @param data The monitor.
 *
 * @return NULL.
 */
static void *wait_for_changes (void *data) {
	GtkTermModemMonitor *self = data;

	while (!g_atomic_int_get (&self->stopping)) {
		if (ioctl (self->fd, TIOCMIWAIT, TIOCM_RNG | TIOCM_DSR | TIOCM_CD | TIOCM_CTS) == 0) {
			schedule_report (self, FALSE);
			continue;
		}

		if (errno == EINTR)
			continue;

		/**
		 * Both mean the driver cannot do this. Other errors come from a removed
		 * device, reading the port or udev will close it then.
		 */
		if (errno == EINVAL || errno == ENOTTY)
			schedule_report (self, TRUE);
		break;
	}

	g_atomic_int_set (&self->finished, TRUE);

	return NULL;
}

/**
 * @brief Start to watch the lines of a port.
 *
 * @param fd The open port. It has to stay open until the monitor is freed.
 *
 * @param changed Called in the main loop when the lines may have changed.
 *
 * @param user_data Its argument.
 *
 * @return The monitor.
 */
GtkTermModemMonitor *gtkterm_modem_monitor_new (int fd, GtkTermModemChanged changed, gpointer user_data) {
	GtkTermModemMonitor *self = g_new0 (GtkTermModemMonitor, 1);
	struct sigaction action = { .sa_handler = on_interrupt };

	self->fd = fd;
	self->changed = changed;
	self->user_data = user_data;
	g_mutex_init (&self->lock);

	/** Without SA_RESTART, so TIOCMIWAIT returns */
	sigemptyset (&action.sa_mask);
	sigaction (SIGURG, &action, NULL);

	self->threaded = pthread_create (&self->thread, NULL, wait_for_changes, self) == 0;
	if (!self->threaded)
		start_polling (self);

	return self;
}

/**
 * @brief Stop watching.
 *
 * @param self The monitor.
 */
void gtkterm_modem_monitor_free (GtkTermModemMonitor *self) {
	if (self->threaded) {
		g_atomic_int_set (&self->stopping, TRUE);

		/** Repeated, the signal may arrive just before the thread blocks */
		while (!g_atomic_int_get (&self->finished)) {
			pthread_kill (self->thread, SIGURG);
			g_usleep (100);
		}
		pthread_join (self->thread, NULL);
	}

	g_clear_handle_id (&self->idle_source, g_source_remove);
	g_clear_handle_id (&self->poll_source, g_source_remove);
	g_mutex_clear (&self->lock);
	g_free (self);
}
