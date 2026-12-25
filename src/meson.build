# SPDX-License-Identifier: GPL-3.0-or-later
baudrates_h = custom_target(
	'gtkterm_baudrates.h',
	output : 'gtkterm_baudrates.h',
	input : 'gtkterm_baudrates.sh',
	command : [find_program('sh'), '@INPUT@', '@OUTPUT@'])

gtkterm_sources = [
	'gtkterm_baud.c',
	'gtkterm_baudrates.c',
	baudrates_h,
	'gtkterm_tx_queue.c',
	'gtkterm_sleep_monitor.c',
	'gtkterm_modem_monitor.c',
	'gtkterm_rs485.c',
	'gtkterm_log.c',
	'gtkterm_cmdline.c',
	'gtkterm.c',
	'gtkterm_window.c',
	'macros.c',
	'gtkterm_configuration.c',
	'gtkterm_serial_port.c',
	'gtkterm_terminal.c',
	'gtkterm_terminal_dialog.c',
	'gtkterm_hex.c',
	'gtkterm_port_list.c',
	'gtkterm_search_bar.c',
	'gtkterm_port_dialog.c',
	'gtkterm_config_dialog.c',
	'gtkterm_file_transfer.c',
	'gtkterm_macros_dialog.c',
	'gtkterm_hex_entry.c',
	'gtkterm_actions.c',
	'gtkterm_buffer.c',
	gresources
]

# Hardening flags
gtkterm_c_args = cc.get_supported_arguments([
	'-Wall',
	'-Wextra',
	'-Werror',
	# The GActionEntry and settings tables leave trailing members out
	'-Wno-missing-field-initializers',
	'-D_FORTIFY_SOURCE=2',
	'-fstack-protector-strong',
	'-fstack-clash-protection',
	'-fcf-protection=full',
	'-Wformat=2',
	'-Wformat-security',
])
gtkterm_link_args = cc.get_supported_link_arguments([
	'-Wl,-z,relro',
	'-Wl,-z,now',
	'-Wl,-z,noexecstack',
])

if get_option('dev_sanitizers')
	gtkterm_c_args += ['-fsanitize=address,leak', '-fno-omit-frame-pointer', '-O1']
	gtkterm_link_args += ['-fsanitize=address,leak']
endif

executable(
	'gtkterm', 
	[gtkterm_sources],
	export_dynamic : true,
	c_args : gtkterm_c_args,
	link_args : gtkterm_link_args,
	dependencies : [
		gtk_deps,
		vte_deps,
		config,
		gudev_deps,
		dependency('libpcre2-8'),
		dependency('threads')
	],
	install : true
)
