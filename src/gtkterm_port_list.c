/************************************************************************/
/* gtkterm_port_list.c                                                  */
/* -------------------                                                  */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Finds the serial ports of the system                            */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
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

#include <glib.h>
#include <sys/stat.h>
#include <string.h>
#include <ctype.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>

#include "config.h"
#include <unistd.h>
#include "gtkterm_port_list.h"

#ifdef HAVE_SYS_SYSMACROS_H
#include <sys/sysmacros.h>
#endif

/* ------------------------------------------------------------------ */
/* Device path patterns                                                */
/* ------------------------------------------------------------------ */

/** @brief Device name pattern of a serial driver */
struct device_path {
	const char    *pat;	/**< Device name pattern */
	unsigned long  major;	/**< Major number of the driver */
	unsigned long  minor;	/**< First minor number */
	unsigned long  nminors;   /**< 0 = no device number matching */
};

static const struct device_path default_device_paths[] =
{
	{ "/dev/ttyS*",           0, 0, 0 },
	{ "/dev/tts/[0-9]*",      0, 0, 0 },
	{ "/dev/usb/tts/[0-9]*",  0, 0, 0 },
	{ NULL, 0, 0, 0 }
};

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

/**
 * @brief Skip to the next white space.
 *
 * @param p Position in a string.
 *
 * @return Position of the white space or the end.
 */
static inline char *skip_word(char *p)
{
	while (*p && !isspace((unsigned char)*p))
		p++;
	return p;
}

/**
 * @brief Skip white space.
 *
 * @param p Position in a string.
 *
 * @return Position of the next word or the end.
 */
static inline char *skip_space(char *p)
{
	while (isspace((unsigned char)*p))
		p++;
	return p;
}

/* ------------------------------------------------------------------ */
/* Enumerate device-path patterns from /proc/tty/drivers (Linux only) */
/* ------------------------------------------------------------------ */

/**
 * @brief Get the device name patterns of the serial drivers.
 *
 * @return List ending with an empty entry, freed with free_device_paths().
 */
static const struct device_path *get_device_paths(void)
{
#ifdef __linux__
	GArray *array;
	char    line[BUFSIZ];
	FILE   *f = fopen("/proc/tty/drivers", "r");
	if (!f)
		return default_device_paths;

	array = g_array_new(TRUE, FALSE, sizeof(struct device_path));
	while (fgets(line, sizeof line, f))
	{
		struct device_path devp;
		char *path, *p, *pat;
		struct stat st;

		p = line;
		p = skip_word(p);
		if (p == line || !*p)
			continue;

		*p++ = '\0';
		p = skip_space(p);
		if (*p != '/')
			continue;
		path = p;
		p = skip_word(p);
		if (p == path || !*p)
			continue;

		*p++ = '\0';
		devp.major = strtoul(p, &p, 10);
		if (!isspace((unsigned char)*p))
			continue;

		devp.minor = strtoul(p, &p, 10);
		devp.nminors = 1;
		if (*p == '-')
			devp.nminors = strtoul(++p, &p, 10) - devp.minor + 1;
		if (!isspace((unsigned char)*p))
			continue;

		p = skip_space(p);
		if (strncmp(p, "serial", 6))
			continue;

		/* This should be a serial driver */
		pat = "[0-9]*";
		if (!stat(path, &st))
		{
			if (S_ISDIR(st.st_mode))
				pat = "/[0-9]*";
			else if (devp.nminors == 1)
				pat = "";
		}
		devp.pat = g_strdup_printf("%s%s", path, pat);
		array = g_array_append_vals(array, &devp, 1);
	}

	fclose(f);

	if (array->len)
	{
		const struct device_path *dpp = (void *)array->data;
		g_array_free(array, FALSE);
		return dpp;
	}
	g_array_unref(array);
#endif
	return default_device_paths;
}

/**
 * @brief Free the list of get_device_paths().
 *
 * @param paths The list.
 */
static void free_device_paths(const struct device_path *paths)
{
	const struct device_path *dpp;

	if (paths == default_device_paths)
		return;

	for (dpp = paths; dpp->pat; dpp++)
		g_free((void *)dpp->pat);

	g_free((void *)paths);
}

/* ------------------------------------------------------------------ */
/* Port sorting                                                        */
/* ------------------------------------------------------------------ */

/**
 * @brief Rank a port, USB adapters come first.
 *
 * @param path Device name.
 *
 * @return Lower is listed earlier.
 */
static int port_priority(const char *path)
{
	if (strstr(path, "ttyACM")) return 0;
	if (strstr(path, "ttyUSB")) return 1;
	return 2;
}

/**
 * @brief Sort ports by rank, then by name with numbers in numeric order.
 *
 * @param a First device name.
 *
 * @param b Second device name.
 *
 * @return Negative, zero or positive.
 */
static int compare_seminum(const void *a, const void *b)
{
	const char    *sa = a, *sb = b;
	int            pa = port_priority(sa), pb = port_priority(sb);

	if (pa != pb)
		return pa - pb;

	while (*sa && *sb)
	{
		if (isdigit((unsigned char)*sa) && isdigit((unsigned char)*sb))
		{
			unsigned long na = strtoul(sa, (char **)&sa, 10);
			unsigned long nb = strtoul(sb, (char **)&sb, 10);
			if (na != nb)
				return na < nb ? -1 : 1;
		}
		else
		{
			if (*sa != *sb)
				return (unsigned char)*sa - (unsigned char)*sb;
			sa++; sb++;
		}
	}
	return (unsigned char)*sa - (unsigned char)*sb;
}

/* ------------------------------------------------------------------ */
/* Accessibility check                                                 */
/* ------------------------------------------------------------------ */

/**
 * @brief Check that a device can be used as serial port.
 *
 * @param path Device name.
 *
 * @param dp Driver the device should belong to.
 *
 * @return TRUE if it can.
 */
static int is_serial_port(const char *path, const struct device_path *dp G_GNUC_UNUSED)
{
	struct stat st;

	if (access(path, R_OK | W_OK))
		return FALSE;

	if (stat(path, &st) || !S_ISCHR(st.st_mode))
		return FALSE;

#if defined(major) && defined(minor)
	if (!dp->nminors)
		return TRUE;
	if (dp->major != major(st.st_rdev))
		return FALSE;
	if ((unsigned long)minor(st.st_rdev) - dp->minor >= dp->nminors)
		return FALSE;
#endif
	return TRUE;
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

/**
 * @brief Find the serial ports we can open.
 *
 * @return An array of device names, USB adapters first. Each name has to be
 *         freed with g_free().
 */
GPtrArray *gtkterm_port_list_find (void)
{
	const struct device_path *device_paths = get_device_paths();
	const struct device_path *devp;
	GPtrArray                *ports        = g_ptr_array_new();

	for (devp = device_paths; devp->pat; devp++)
	{
		glob_t   gl;
		char   **filep;

		memset(&gl, 0, sizeof gl);
		if (glob(devp->pat, GLOB_NOSORT, NULL, &gl))
			continue;

		for (filep = gl.gl_pathv; *filep; filep++)
		{
			if (is_serial_port(*filep, devp))
				g_ptr_array_add(ports, g_strdup(*filep));
		}
		globfree(&gl);
	}

	g_ptr_array_sort_values(ports, compare_seminum);

	/* Remove duplicates (sort guarantees identical paths are adjacent) */
	{
		guint i = 1;
		while (i < ports->len)
		{
			if (g_str_equal(ports->pdata[i - 1], ports->pdata[i]))
			{
				g_free(ports->pdata[i]);
				g_ptr_array_remove_index(ports, i);
			}
			else
				i++;
		}
	}

	free_device_paths(device_paths);
	return ports;
}
