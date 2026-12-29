/* SPDX-License-Identifier: GPL-3.0-or-later */
/************************************************************************/
/* gtkterm_terminal_dialog.c                                            */
/* -------------------------                                            */
/*           GTKTerm Software                                           */
/*                      (c) Julien Schmitt                              */
/*                                                                      */
/* -------------------------------------------------------------------  */
/*                                                                      */
/*   Purpose                                                            */
/*      Terminal settings dialog (font, colors, cursor, scrollback,     */
/*      theme)                                                          */
/*                                                                      */
/*   ChangeLog                                                          */
/*      - 2.0 : Ported from the gtk4-port branch                        */
/************************************************************************/

#include <gtk/gtk.h>
#include <vte/vte.h>

#include "gtkterm_terminal_dialog.h"

#define DIALOG_RESOURCE "/com/github/wvdakker/gtkterm/config_terminal_dialog.ui"

/**
 * @brief Applies a newly selected font.
 *
 * @param button The font button.
 *
 * @param pspec Not used.
 *
 * @param terminal The terminal being configured.
 */
static void read_font_button (GtkFontDialogButton *button, GParamSpec *pspec G_GNUC_UNUSED, GtkTermTerminal *terminal) {
	term_config_t *conf = gtkterm_terminal_get_config (terminal);
	const PangoFontDescription *desc = gtk_font_dialog_button_get_font_desc (button);

	if (desc == NULL)
		return;

	g_clear_pointer (&conf->font, pango_font_description_free);
	conf->font = pango_font_description_copy (desc);
	vte_terminal_set_font (VTE_TERMINAL (terminal), conf->font);
}

/**
 * @brief Switches between block and I-beam cursor
 *
 * @param widget The switch.
 *
 * @param state TRUE for a block cursor.
 *
 * @param terminal The terminal.
 *
 * @return FALSE, so the switch updates its state.
 */
static gboolean cursor_block (GtkSwitch *widget G_GNUC_UNUSED, gboolean state, GtkTermTerminal *terminal) {
	gtkterm_terminal_get_config (terminal)->block_cursor = state;
	vte_terminal_set_cursor_shape (VTE_TERMINAL (terminal),
								   state ? VTE_CURSOR_SHAPE_BLOCK : VTE_CURSOR_SHAPE_IBEAM);

	return FALSE;
}

/**
 * @brief Applies the text color
 *
 * @param button The color button.
 *
 * @param pspec Not used.
 *
 * @param terminal The terminal.
 */
static void config_fg_color (GtkColorDialogButton *button, GParamSpec *pspec G_GNUC_UNUSED, GtkTermTerminal *terminal) {
	term_config_t *conf = gtkterm_terminal_get_config (terminal);

	conf->foreground_color = *gtk_color_dialog_button_get_rgba (button);
	vte_terminal_set_color_foreground (VTE_TERMINAL (terminal), &conf->foreground_color);
}

/**
 * @brief Applies the background color
 *
 * @param button The color button.
 *
 * @param pspec Not used.
 *
 * @param terminal The terminal.
 */
static void config_bg_color (GtkColorDialogButton *button, GParamSpec *pspec G_GNUC_UNUSED, GtkTermTerminal *terminal) {
	term_config_t *conf = gtkterm_terminal_get_config (terminal);

	conf->background_color = *gtk_color_dialog_button_get_rgba (button);
	vte_terminal_set_color_background (VTE_TERMINAL (terminal), &conf->background_color);
}

/**
 * @brief Applies the number of scrollback lines
 *
 * @param adjustment Value of the spin button.
 *
 * @param terminal The terminal.
 */
static void scrollback_set (GtkAdjustment *adjustment, GtkTermTerminal *terminal) {
	term_config_t *conf = gtkterm_terminal_get_config (terminal);

	conf->scrollback = (int) gtk_adjustment_get_value (adjustment);
	vte_terminal_set_scrollback_lines (VTE_TERMINAL (terminal), conf->scrollback);
}

/**
 * @brief Make the windows light or dark, or leave that to the desktop.
 *
 * @param theme The choice.
 */
void gtkterm_apply_theme (GtkTermTheme theme) {
	GtkSettings *settings = gtk_settings_get_default ();

#if GTK_CHECK_VERSION (4, 20, 0)
	if (theme == GTKTERM_THEME_SYSTEM)
		gtk_settings_reset_property (settings, "gtk-interface-color-scheme");
	else
		g_object_set (settings, "gtk-interface-color-scheme",
					  theme == GTKTERM_THEME_DARK ? GTK_INTERFACE_COLOR_SCHEME_DARK
												  : GTK_INTERFACE_COLOR_SCHEME_LIGHT, NULL);
#else
	if (theme == GTKTERM_THEME_SYSTEM)
		gtk_settings_reset_property (settings, "gtk-application-prefer-dark-theme");
	else
		g_object_set (settings, "gtk-application-prefer-dark-theme", theme == GTKTERM_THEME_DARK, NULL);
#endif
}

/**
 * @brief Applies the chosen theme
 *
 * @param dropdown The theme choice.
 *
 * @param pspec Not used.
 *
 * @param terminal The terminal.
 */
static void theme_selected (GtkDropDown *dropdown, GParamSpec *pspec G_GNUC_UNUSED, GtkTermTerminal *terminal) {
	term_config_t *conf = gtkterm_terminal_get_config (terminal);

	conf->theme = gtk_drop_down_get_selected (dropdown);
	gtkterm_apply_theme (conf->theme);
}

/**
 * @brief Shows the terminal settings dialog.
 *
 * Changes are applied to the terminal immediately.
 *
 * @param parent The window the dialog belongs to.
 *
 * @param terminal The terminal to configure.
 */
void gtkterm_terminal_dialog_show (GtkWindow *parent, GtkTermTerminal *terminal) {
	g_autoptr (GtkBuilder) builder = gtk_builder_new ();
	g_autoptr (GtkBuilderScope) scope = gtk_builder_cscope_new ();
	g_autoptr (GError) error = NULL;
	term_config_t *conf = gtkterm_terminal_get_config (terminal);
	GtkWindow *dialog;

	gtk_builder_cscope_add_callback_symbols (GTK_BUILDER_CSCOPE (scope),
		"read_font_button",   G_CALLBACK (read_font_button),
		"scrollback_set",     G_CALLBACK (scrollback_set),
		"cursor_block",       G_CALLBACK (cursor_block),
		"config_fg_color",    G_CALLBACK (config_fg_color),
		"config_bg_color",    G_CALLBACK (config_bg_color),
		"theme_selected",     G_CALLBACK (theme_selected),
		"gtk_window_destroy", G_CALLBACK (gtk_window_destroy),
		NULL);
	gtk_builder_set_scope (builder, scope);

	/** The handlers get the terminal as user data */
	gtk_builder_set_current_object (builder, G_OBJECT (terminal));

	if (!gtk_builder_add_from_resource (builder, DIALOG_RESOURCE, &error)) {
		g_warning ("%s", error->message);
		return;
	}

	dialog = GTK_WINDOW (gtk_builder_get_object (builder, "dialog"));
	gtk_window_set_transient_for (dialog, parent);

	if (conf->font != NULL)
		gtk_font_dialog_button_set_font_desc (
			GTK_FONT_DIALOG_BUTTON (gtk_builder_get_object (builder, "cfg_terminal_font")), conf->font);

	gtk_color_dialog_button_set_rgba (
		GTK_COLOR_DIALOG_BUTTON (gtk_builder_get_object (builder, "cfg_text_color")), &conf->foreground_color);
	gtk_color_dialog_button_set_rgba (
		GTK_COLOR_DIALOG_BUTTON (gtk_builder_get_object (builder, "cfg_background_color")), &conf->background_color);
	gtk_switch_set_active (
		GTK_SWITCH (gtk_builder_get_object (builder, "cfg_block_cursor")), conf->block_cursor);
	gtk_adjustment_set_value (
		GTK_ADJUSTMENT (gtk_builder_get_object (builder, "cfg_scrollback_lines")), conf->scrollback);

	gtk_drop_down_set_selected (
		GTK_DROP_DOWN (gtk_builder_get_object (builder, "cfg_theme")), conf->theme);

	gtk_window_present (dialog);
}
