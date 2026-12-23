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
	'gtkterm_log.c',
	'gtkterm_config_compat.c',
	'gtkterm_cmdline.c',
	'gtkterm.c',
	'gtkterm_window.c',
	'macros.c',
	'gtkterm_configuration.c',
	'gtkterm_serial_port.c',
	'gtkterm_terminal.c',
	'gtkterm_terminal_dialog.c',
	'gtkterm_buffer.c',
	gresources
]

executable(
	'gtkterm', 
	[gtkterm_sources],
	export_dynamic : true,
	dependencies : [
		gtk_deps,
		vte_deps,
		config,
		gudev_deps
	],
	install : true
)
