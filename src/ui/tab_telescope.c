/*
 * Assistant de collimation — onglet « Télescope »
 * Nature de l’instrument : type, ouverture, focale.
 */

#include "../app.h"

/* Textes indicatifs, à affiner plus tard. */
static const char *TYPES[] = {
    "Newton",
    "Schmidt-Cassegrain",
    "Maksutov-Cassegrain",
    "Ritchey-Chrétien",
    NULL
};

static const char *HINTS[] = {
    "Newton : les réglages se font avec les vis du miroir primaire et celles du miroir secondaire.",
    "Schmidt-Cassegrain : les réglages se font avec les trois vis du miroir secondaire, à l’avant du tube.",
    "Maksutov-Cassegrain : selon le modèle, les réglages se font au miroir secondaire ou à la cellule du miroir primaire.",
    "Ritchey-Chrétien : les réglages se font avec les vis des miroirs primaire et secondaire."
};

static void update_summary(App *a)
{
    double d = gtk_spin_button_get_value(GTK_SPIN_BUTTON(a->spin_aperture));
    double f = gtk_spin_button_get_value(GTK_SPIN_BUTTON(a->spin_focal));
    int idx  = gtk_combo_box_get_active(GTK_COMBO_BOX(a->combo_type));
    char *txt;

    if (idx < 0)
        idx = 0;

    txt = g_strdup_printf("f/%.1f", f / d);
    gtk_label_set_text(GTK_LABEL(a->lbl_ratio), txt);
    g_free(txt);

    gtk_label_set_text(GTK_LABEL(a->lbl_hint), HINTS[idx]);
}

static void on_telescope_changed(GtkWidget *w, gpointer data)
{
    (void)w;
    update_summary((App *)data);
}

GtkWidget *build_page_telescope(App *a)
{
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *grid, *frame;
    int i;

    gtk_container_set_border_width(GTK_CONTAINER(page), 12);

    /* Instrument */
    grid = make_grid();

    a->combo_type = gtk_combo_box_text_new();
    for (i = 0; TYPES[i]; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(a->combo_type), TYPES[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->combo_type), 0);
    add_row(grid, 0, "Type de télescope :", a->combo_type);

    a->spin_aperture = gtk_spin_button_new_with_range(50, 1000, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->spin_aperture), 200);
    add_row(grid, 1, "Ouverture (mm) :", a->spin_aperture);

    a->spin_focal = gtk_spin_button_new_with_range(100, 5000, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->spin_focal), 1000);
    add_row(grid, 2, "Focale (mm) :", a->spin_focal);

    frame = make_frame("Instrument", grid);
    gtk_widget_set_valign(frame, GTK_ALIGN_START);
    gtk_widget_set_size_request(frame, 360, -1);
    gtk_box_pack_start(GTK_BOX(page), frame, FALSE, FALSE, 0);

    /* Résumé */
    grid = make_grid();

    a->lbl_ratio = make_readout("");
    add_row(grid, 0, "Rapport focal :", a->lbl_ratio);

    a->lbl_hint = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(a->lbl_hint), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(a->lbl_hint), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(a->lbl_hint), 48);
    gtk_grid_attach(GTK_GRID(grid), a->lbl_hint, 0, 1, 2, 1);

    frame = make_frame("Résumé", grid);
    gtk_widget_set_valign(frame, GTK_ALIGN_START);
    gtk_widget_set_hexpand(frame, TRUE);
    gtk_box_pack_start(GTK_BOX(page), frame, TRUE, TRUE, 0);

    g_signal_connect(a->combo_type,    "changed",       G_CALLBACK(on_telescope_changed), a);
    g_signal_connect(a->spin_aperture, "value-changed", G_CALLBACK(on_telescope_changed), a);
    g_signal_connect(a->spin_focal,    "value-changed", G_CALLBACK(on_telescope_changed), a);

    update_summary(a);
    return page;
}
