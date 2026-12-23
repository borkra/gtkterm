/************************************************************************/
/* gtkterm_sleep_monitor.c                                              */
/* -----------------------                                              */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------- */
/*                                                                      */
/*   Purpose                                                            */
/*      Report system suspend and resume, as announced by logind        */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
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

/*   Signals                                                            */
/*      "prepare-for-sleep" (gboolean going_to_sleep)                   */

#include "gtkterm_sleep_monitor.h"

/** @brief The sleep monitor object */
struct _GtkTermSleepMonitor {
	GObject parent_instance;

	GDBusConnection *bus;			/**< The system bus, NULL if not available	*/
	unsigned int subscription;		/**< PrepareForSleep subscription			*/
};

G_DEFINE_TYPE (GtkTermSleepMonitor, gtkterm_sleep_monitor, G_TYPE_OBJECT)

/** @brief Signals of the sleep monitor */
enum {
	SIGNAL_PREPARE_FOR_SLEEP,
	N_SIGNALS
};

static unsigned int gtkterm_sleep_monitor_signals[N_SIGNALS];

/**
 * @brief Create a new sleep monitor.
 *
 * @return The monitor.
 */
GtkTermSleepMonitor *gtkterm_sleep_monitor_new (void) {

	return g_object_new (GTKTERM_TYPE_SLEEP_MONITOR, NULL);
}

/**
 * @brief Forward the PrepareForSleep signal of logind
 *
 * @param bus Not used.
 *
 * @param sender Not used.
 *
 * @param path Not used.
 *
 * @param interface Not used.
 *
 * @param name Not used.
 *
 * @param parameters Argument of the signal.
 *
 * @param user_data Data given when the callback was connected.
 */
static void gtkterm_sleep_monitor_on_signal (GDBusConnection *bus G_GNUC_UNUSED,
											 const char *sender G_GNUC_UNUSED,
											 const char *path G_GNUC_UNUSED,
											 const char *interface G_GNUC_UNUSED,
											 const char *name G_GNUC_UNUSED,
											 GVariant *parameters,
											 gpointer user_data) {
	gboolean going_to_sleep = FALSE;

	if (!g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(b)")))
		return;

	g_variant_get (parameters, "(b)", &going_to_sleep);
	g_signal_emit (user_data, gtkterm_sleep_monitor_signals[SIGNAL_PREPARE_FOR_SLEEP], 0, going_to_sleep);
}

/**
 * @brief Drop the subscription and the bus
 *
 * @param object The monitor.
 */
static void gtkterm_sleep_monitor_dispose (GObject *object) {
	GtkTermSleepMonitor *self = GTKTERM_SLEEP_MONITOR (object);

	if (self->subscription != 0) {
		g_dbus_connection_signal_unsubscribe (self->bus, self->subscription);
		self->subscription = 0;
	}
	g_clear_object (&self->bus);

	G_OBJECT_CLASS (gtkterm_sleep_monitor_parent_class)->dispose (object);
}

/**
 * @brief Initializing the sleep_monitor class
 *
 * @param class The class.
 */
static void gtkterm_sleep_monitor_class_init (GtkTermSleepMonitorClass *class) {
	GObjectClass *object_class = G_OBJECT_CLASS (class);

	object_class->dispose = gtkterm_sleep_monitor_dispose;

	gtkterm_sleep_monitor_signals[SIGNAL_PREPARE_FOR_SLEEP] = g_signal_new ("prepare-for-sleep",
		GTKTERM_TYPE_SLEEP_MONITOR, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL,
		G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
}

/**
 * @brief Subscribe to logind. Without a system bus nothing is reported
 *
 * @param self The monitor.
 */
static void gtkterm_sleep_monitor_init (GtkTermSleepMonitor *self) {

	self->bus = g_bus_get_sync (G_BUS_TYPE_SYSTEM, NULL, NULL);
	if (self->bus == NULL)
		return;

	self->subscription = g_dbus_connection_signal_subscribe (self->bus,
		"org.freedesktop.login1", "org.freedesktop.login1.Manager",
		"PrepareForSleep", "/org/freedesktop/login1", NULL,
		G_DBUS_SIGNAL_FLAGS_NONE, gtkterm_sleep_monitor_on_signal, self, NULL);
}
