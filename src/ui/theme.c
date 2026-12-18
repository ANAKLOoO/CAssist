/*
 * Assistant de collimation — thème (clair / nuit)
 *
 * Toutes les couleurs, texte compris, sont définies ici : l’application ne
 * dépend donc pas du thème GTK du système (qui peut être sombre).
 * Le mode nuit ne change que la palette, pas la forme des widgets.
 */

#include "../app.h"

/* Palette claire : gris-beige façon années 2000 */
static const char *PALETTE_LIGHT =
    "@define-color bg              #e6e4dc;\n"
    "@define-color panel           #f7f6f2;\n"
    "@define-color field           #ffffff;\n"
    "@define-color fg              #1a1a1a;\n"
    "@define-color fg_dim          #75736a;\n"
    "@define-color line            #8a887f;\n"
    "@define-color line_soft       #a09d92;\n"
    "@define-color btn_top         #fdfcfa;\n"
    "@define-color btn_bot         #dad8cf;\n"
    "@define-color btn_hover_top   #ffffff;\n"
    "@define-color btn_hover_bot   #e3ecfa;\n"
    "@define-color btn_active_top  #cfccc1;\n"
    "@define-color btn_active_bot  #e6e4dc;\n"
    "@define-color tab_top         #f1f0ea;\n"
    "@define-color tab_bot         #d6d4ca;\n"
    "@define-color accent          #316ac5;\n"
    "@define-color accent_fg       #ffffff;\n"
    "@define-color bevel_dark      #808080;\n"
    "@define-color bevel_light     #ffffff;\n";

/* Palette nuit : gris anthracite, texte clair */
static const char *PALETTE_NIGHT =
    "@define-color bg              #2b2b2e;\n"
    "@define-color panel           #323236;\n"
    "@define-color field           #1e1e21;\n"
    "@define-color fg              #e8e8e8;\n"
    "@define-color fg_dim          #8d8d92;\n"
    "@define-color line            #5a5a60;\n"
    "@define-color line_soft       #4a4a50;\n"
    "@define-color btn_top         #4a4a50;\n"
    "@define-color btn_bot         #38383d;\n"
    "@define-color btn_hover_top   #56565d;\n"
    "@define-color btn_hover_bot   #42505f;\n"
    "@define-color btn_active_top  #2d2d31;\n"
    "@define-color btn_active_bot  #3a3a3f;\n"
    "@define-color tab_top         #3c3c41;\n"
    "@define-color tab_bot         #2f2f33;\n"
    "@define-color accent          #3d73c9;\n"
    "@define-color accent_fg       #ffffff;\n"
    "@define-color bevel_dark      #151517;\n"
    "@define-color bevel_light     #5a5a60;\n";

static const char *BASE_CSS =
    "* { border-radius: 0; box-shadow: none; text-shadow: none; }\n"
    "window { background-color: @bg; }\n"
    "window, label, cellview, text { color: @fg; }\n"
    "label:disabled { color: @fg_dim; }\n"
    "selection { background-color: @accent; color: @accent_fg; }\n"

    /* Boutons */
    "button { background-image: linear-gradient(to bottom, @btn_top, @btn_bot);"
    "         background-color: @bg; border: 1px solid @line;"
    "         padding: 3px 14px; min-height: 22px; color: @fg; }\n"
    "button:hover { background-image: linear-gradient(to bottom, @btn_hover_top, @btn_hover_bot);"
    "               border-color: @accent; }\n"
    "button:active, button:checked {"
    "    background-image: linear-gradient(to bottom, @btn_active_top, @btn_active_bot); }\n"
    "button:disabled, button:disabled label { color: @fg_dim; }\n"
    "button:focus { outline: 1px dotted @fg; outline-offset: -5px; }\n"

    /* Champs de saisie : fond et texte explicites */
    "entry, spinbutton, spinbutton entry, entry text, spinbutton text {"
    "    background-color: @field; background-image: none; color: @fg; }\n"
    "entry, spinbutton { border: 1px solid @line; min-height: 22px; }\n"
    "spinbutton entry { border: none; }\n"
    "entry:focus, spinbutton:focus-within { border-color: @accent; }\n"
    "spinbutton button { border: none; border-left: 1px solid @line_soft;"
    "                    padding: 0 6px; min-height: 0; color: @fg; }\n"

    /* Onglets */
    "notebook > header { background-color: @bg; border: none; }\n"
    "notebook > header.top > tabs > tab {"
    "    padding: 6px 20px; margin-right: 2px; min-width: 90px;"
    "    border: 1px solid @line; border-bottom: none;"
    "    background-image: linear-gradient(to bottom, @tab_top, @tab_bot); }\n"
    "notebook > header.top > tabs > tab:hover {"
    "    background-image: linear-gradient(to bottom, @btn_hover_top, @btn_hover_bot); }\n"
    "notebook > header.top > tabs > tab:checked {"
    "    background-image: none; background-color: @panel;"
    "    border-top: 3px solid @accent; }\n"
    "notebook > stack { background-color: @panel; border: 1px solid @line; }\n"

    /* Groupes */
    "frame > border { border: 1px solid @line_soft; }\n"
    "frame > label { font-weight: bold; padding: 0 0 4px 2px; }\n"
    "frame.preview > border { border-style: solid; border-width: 2px;"
    "                         border-color: @bevel_dark @bevel_light @bevel_light @bevel_dark; }\n"

    /* Valeurs affichées */
    ".readout { font-family: monospace; font-size: 11pt; }\n"

    /* Menus : barre, menus déroulants et listes déroulantes */
    "menubar { background-color: @bg; border-bottom: 1px solid @line_soft; }\n"
    "menubar > menuitem { padding: 4px 10px; }\n"
    "menu, .menu { background-color: @panel; border: 1px solid @line; padding: 2px; }\n"
    "menuitem { padding: 4px 8px; color: @fg; }\n"
    "menuitem label, menuitem cellview, menuitem accelerator { color: @fg; }\n"
    "menuitem:hover { background-color: @accent; color: @accent_fg; }\n"
    "menuitem:hover label, menuitem:hover cellview, menuitem:hover accelerator {"
    "    color: @accent_fg; }\n"

    /* Barre d’état */
    "statusbar { background-color: @bg; border-top: 1px solid @line_soft; padding: 2px 8px; }\n"
    "statusbar label { color: @fg; }\n";

void theme_set_night(App *a, gboolean night)
{
    GError *err = NULL;
    char *css = g_strconcat(night ? PALETTE_NIGHT : PALETTE_LIGHT, BASE_CSS, NULL);

    gtk_css_provider_load_from_data(a->css, css, -1, &err);
    if (err) {
        g_warning("CSS : %s", err->message);
        g_error_free(err);
    }
    g_free(css);

    /* Pour les éléments que notre feuille de style ne couvre pas
     * (boîtes de dialogue, barres de défilement...). */
    g_object_set(gtk_settings_get_default(),
                 "gtk-application-prefer-dark-theme", night, NULL);
}

void theme_init(App *a)
{
    a->css = gtk_css_provider_new();
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                              GTK_STYLE_PROVIDER(a->css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    theme_set_night(a, FALSE);
}
