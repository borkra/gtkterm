# SPDX-License-Identifier: GPL-3.0-or-later
project(
	'gtkterm',
	'c',
	version: '2.0.0',
	meson_version : '>= 1.0.0',
	default_options : ['b_lto=true']
)

# Find dependencies
gtk_deps = dependency('gtk4', version : '>= 4.10.0')
vte_deps = dependency('vte-2.91-gtk4', version : '>= 0.70.0')
gudev_deps = dependency('gudev-1.0', version: '>= 230')

# Find install paths
prefix = get_option('prefix')
datadir = join_paths(prefix, get_option('datadir'))
localedir = join_paths(prefix, get_option('localedir'))

# Configure GTKTerm
conf = configuration_data()
conf.set_quoted('PACKAGE_VERSION', meson.project_version())
conf.set_quoted('PACKAGE', meson.project_name())
release_date = 'April 2026'
conf.set_quoted('RELEASE_DATE', release_date)
conf.set_quoted('BUILD_DIR',  meson.project_build_root())
conf.set_quoted('LOCALEDIR', localedir)

# Needed for cfsetobaud() and CRTSCTS
add_project_arguments('-D_GNU_SOURCE=1', language : 'c')

cc = meson.get_compiler('c')
have_serial_h = cc.has_header('linux/serial.h')
if have_serial_h
  conf.set('HAVE_LINUX_SERIAL_H', '1')
endif

doxygen = find_program('doxygen', required : false)
if doxygen.found()
  message('Doxygen found')
else
  warning('Documentation disabled without doxygen')
endif

# Arbitrary baud rates: prefer the C library (glibc >= 2.42), else termios2
if cc.has_function('cfsetobaud', prefix : ['#define _GNU_SOURCE 1', '#include <termios.h>'])
  conf.set('HAVE_CFSETOBAUD', '1')
elif cc.has_type('struct termios2', prefix : '#include <linux/termios.h>') \
     and cc.has_header_symbol('linux/termios.h', 'TCGETS2') \
     and cc.has_header_symbol('linux/termios.h', 'TCSETS2') \
     and (cc.has_header_symbol('linux/termios.h', 'BOTHER') \
          or cc.has_header_symbol('linux/termios.h', '__BOTHER'))
  conf.set('HAVE_LINUX_TERMIOS2', '1')
endif

configure_file(output : 'config.h', configuration : conf)
config = declare_dependency(include_directories : include_directories('.', 'src'))

subdir('data')
subdir('src')
subdir('convert')
subdir('po')
subdir('doc')

install_man('data/gtkterm.1')

meson.add_install_script('meson_post_install.py')

# Package targets, each needs the tools of its format
foreach format : ['deb', 'snap', 'flatpak', 'appimage', 'rpm']
	run_target(format,
		command : [meson.project_source_root() / 'packaging' / 'scripts' / 'build-' + format + '.sh']
	)
endforeach
