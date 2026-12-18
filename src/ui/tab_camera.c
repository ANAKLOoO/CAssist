/*
 * Assistant de collimation — onglet « Caméra »
 * Choix de la caméra et réglages de prise de vue. Aperçu à gauche.
 */

#include "../app.h"

static void on_camera_refresh(GtkWidget *w, gpointer data)
{
    (void)w;
    set_status((App *)data, "Détection des caméras : pas encore implémentée.");
}

static void on_camera_connect(GtkWidget *w, gpointer data)
{
    (void)w;
    set_status((App *)data, "Connexion à la caméra : pas encore implémentée.");
}

GtkWidget *build_page_camera(App *a)
{
    GtkWidget *page  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *grid, *buttons, *btn;

    gtk_container_set_border_width(GTK_CONTAINER(page), 12);
    gtk_widget_set_size_request(right, 320, -1);

    /* Connexion */
    grid = make_grid();

    a->combo_camera = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(a->combo_camera), "Aucune caméra détectée");
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->combo_camera), 0);
    add_row(grid, 0, "Caméra :", a->combo_camera);

    buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_homogeneous(GTK_BOX(buttons), TRUE);

    btn = gtk_button_new_with_label("Actualiser");
    g_signal_connect(btn, "clicked", G_CALLBACK(on_camera_refresh), a);
    gtk_box_pack_start(GTK_BOX(buttons), btn, TRUE, TRUE, 0);

    btn = gtk_button_new_with_label("Connecter");
    g_signal_connect(btn, "clicked", G_CALLBACK(on_camera_connect), a);
    gtk_box_pack_start(GTK_BOX(buttons), btn, TRUE, TRUE, 0);

    gtk_grid_attach(GTK_GRID(grid), buttons, 0, 1, 2, 1);
    gtk_box_pack_start(GTK_BOX(right), make_frame("Connexion", grid), FALSE, FALSE, 0);

    /* Prise de vue */
    grid = make_grid();

    a->spin_exposure = gtk_spin_button_new_with_range(1, 10000, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->spin_exposure), 100);
    add_row(grid, 0, "Exposition (ms) :", a->spin_exposure);

    a->spin_gain = gtk_spin_button_new_with_range(0, 500, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->spin_gain), 100);
    add_row(grid, 1, "Gain :", a->spin_gain);

    a->combo_binning = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(a->combo_binning), "1×1");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(a->combo_binning), "2×2");
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->combo_binning), 0);
    add_row(grid, 2, "Binning :", a->combo_binning);

    gtk_box_pack_start(GTK_BOX(right), make_frame("Prise de vue", grid), FALSE, FALSE, 0);

    /* Aperçu à gauche, réglages à droite (comme l’onglet Collimation) */
    gtk_box_pack_start(GTK_BOX(page), make_preview("Aucune image"), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(page), right, FALSE, FALSE, 0);

    return page;
}
