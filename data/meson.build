gnome = import('gnome')
i18n = import('i18n')

# Glade UI files
about_config = configuration_data()
about_config.set('VERSION', meson.project_version())
about_config.set('RELEASE_DATE', release_date)

about_ui = configure_file(
	input: 'about_dialog.ui.in',
	output: 'about_dialog.ui',
	configuration: about_config,
)

gresources = gnome.compile_resources('resource', 'gresource.xml',
	source_dir: ['.', meson.current_build_dir()],
	dependencies: [about_ui],
)

# Desktop file
desktop_config = configuration_data()
desktop_config.set('VERSION', meson.project_version())

desktop_file_in = configure_file(
	input: 'gtkterm.desktop.in',
	output: 'gtkterm.desktop.translate.in',
	configuration: desktop_config,
)

desktop_file_configured = i18n.merge_file(
	type: 'desktop',
	input: desktop_file_in,
	output: 'com.github.jeija.gtkterm.desktop',
	po_dir: '../po',
	install: true,
	install_dir: datadir / 'applications',
)

desktop_file_validate = find_program('desktop-file-validate', required: false)
if desktop_file_validate.found()
	test(
		'desktop file test',
		desktop_file_validate,
		args: [
			desktop_file_configured
		]
	)
endif

schemas_dir = get_option('prefix') / get_option('datadir') / 'glib-2.0' / 'schemas'
settings_schemas = [ 'com.github.jeija.gtkterm.gschema.xml' ]

install_data(settings_schemas, install_dir: schemas_dir)

# Icon
install_data('gtkterm_256x256.png',
	install_dir: join_paths(datadir, 'icons', 'hicolor', '256x256', 'apps'),
	rename : 'gtkterm.png'
)

install_data('gtkterm_128x128.png',
	install_dir: join_paths(datadir, 'icons', 'hicolor', '128x128', 'apps'),
	rename : 'gtkterm.png'
)

install_data('gtkterm_64x64.png',
	install_dir: join_paths(datadir, 'icons', 'hicolor', '64x64', 'apps'),
	rename : 'gtkterm.png'
)

install_data('gtkterm_48x48.png',
	install_dir: join_paths(datadir, 'icons', 'hicolor', '48x48', 'apps'),
	rename : 'gtkterm.png'
)

install_data('gtkterm_48x48.png',
	install_dir: join_paths(datadir, 'icons', 'hicolor', '48x48', 'apps'),
	rename : 'gtkterm.png'
)

# Manpage
install_man('gtkterm.1')
