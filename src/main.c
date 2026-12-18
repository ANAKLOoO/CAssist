/*
 * Assistant de collimation — page principale
 * Fenêtre, menus, onglets, bouton « Mode nuit », barre d’état.
 * Le contenu de chaque onglet est dans tab_*.c.
 */

#include "app.h"

/* ------------------------------------------------------------------ */
/* Menus                                                              */
/* ------------------------------------------------------------------ */

static void on_quit(GtkMenuItem *item, gpointer win)
{
    (void)item;
    gtk_widget_destroy(GTK_WIDGET(win));
}

static void on_about(GtkMenuItem *item, gpointer win)
{
    (void)item;
    gtk_show_about_dialog(GTK_WINDOW(win),
                          "program-name", "Assistant de collimation",
                          "version", "0.1",
                          "comments", "Aide à la collimation d’un télescope à partir d’une étoile.",
                          NULL);
}

static void on_goto_tab(GtkMenuItem *item, gpointer data)
{
    App *a = data;
    gint page = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "page"));

    gtk_notebook_set_current_page(GTK_NOTEBOOK(a->notebook), page);
}

static GtkWidget *add_item(GtkWidget *menu, const char *label, GtkAccelGroup *accel,
                           guint key, GCallback cb, gpointer data)
{
    GtkWidget *item = gtk_menu_item_new_with_mnemonic(label);

    if (key)
        gtk_widget_add_accelerator(item, "activate", accel, key,
                                   GDK_CONTROL_MASK, GTK_ACCEL_VISIBLE);
    g_signal_connect(item, "activate", cb, data);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}

static GtkWidget *add_menu(GtkWidget *bar, const char *label)
{
    GtkWidget *top  = gtk_menu_item_new_with_mnemonic(label);
    GtkWidget *menu = gtk_menu_new();

    gtk_menu_item_set_submenu(GTK_MENU_ITEM(top), menu);
    gtk_menu_shell_append(GTK_MENU_SHELL(bar), top);
    return menu;
}

static GtkWidget *build_menubar(App *a, GtkAccelGroup *accel)
{
    GtkWidget *bar = gtk_menu_bar_new();
    GtkWidget *menu, *item;

    menu = add_menu(bar, "_Fichier");
    add_item(menu, "_Quitter", accel, GDK_KEY_q, G_CALLBACK(on_quit), a->window);

    menu = add_menu(bar, "_Affichage");
    item = add_item(menu, "_Télescope", accel, GDK_KEY_1, G_CALLBACK(on_goto_tab), a);
    g_object_set_data(G_OBJECT(item), "page", GINT_TO_POINTER(0));
    item = add_item(menu, "_Caméra", accel, GDK_KEY_2, G_CALLBACK(on_goto_tab), a);
    g_object_set_data(G_OBJECT(item), "page", GINT_TO_POINTER(1));
    item = add_item(menu, "C_ollimation", accel, GDK_KEY_3, G_CALLBACK(on_goto_tab), a);
    g_object_set_data(G_OBJECT(item), "page", GINT_TO_POINTER(2));

    menu = add_menu(bar, "_Aide");
    add_item(menu, "À _propos", accel, 0, G_CALLBACK(on_about), a->window);

    return bar;
}

/* ------------------------------------------------------------------ */
/* Mode nuit                                                          */
/* ------------------------------------------------------------------ */

static void on_night_toggled(GtkToggleButton *b, gpointer data)
{
    App *a = data;
    gboolean night = gtk_toggle_button_get_active(b);

    theme_set_night(a, night);
    set_status(a, night ? "Mode nuit activé." : "Mode nuit désactivé.");
}

/* ------------------------------------------------------------------ */
/* Fenêtre principale                                                 */
/* ------------------------------------------------------------------ */

static void build_window(App *a)
{
    GtkAccelGroup *accel = gtk_accel_group_new();
    GtkWidget *vbox;

    a->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(a->window), "Assistant de collimation");
    gtk_window_set_default_size(GTK_WINDOW(a->window), 960, 640);
    gtk_window_set_position(GTK_WINDOW(a->window), GTK_WIN_POS_CENTER);
    gtk_window_add_accel_group(GTK_WINDOW(a->window), accel);
    g_signal_connect(a->window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(a->window), vbox);

    gtk_box_pack_start(GTK_BOX(vbox), build_menubar(a, accel), FALSE, FALSE, 0);

    /* Onglets */
    a->notebook = gtk_notebook_new();
    gtk_container_set_border_width(GTK_CONTAINER(a->notebook), 8);
    gtk_notebook_append_page(GTK_NOTEBOOK(a->notebook), build_page_telescope(a),
                             gtk_label_new("Télescope"));
    gtk_notebook_append_page(GTK_NOTEBOOK(a->notebook), build_page_camera(a),
                             gtk_label_new("Caméra"));
    gtk_notebook_append_page(GTK_NOTEBOOK(a->notebook), build_page_collimation(a),
                             gtk_label_new("Collimation"));

    /* Bouton « Mode nuit » : en haut à droite, au niveau des onglets */
    a->btn_night = gtk_toggle_button_new_with_label("Mode nuit");
    gtk_widget_set_tooltip_text(a->btn_night, "Basculer entre l’affichage clair et l’affichage nuit");
    gtk_widget_set_margin_bottom(a->btn_night, 2);
    g_signal_connect(a->btn_night, "toggled", G_CALLBACK(on_night_toggled), a);
    gtk_widget_show(a->btn_night);
    gtk_notebook_set_action_widget(GTK_NOTEBOOK(a->notebook), a->btn_night, GTK_PACK_END);

    gtk_box_pack_start(GTK_BOX(vbox), a->notebook, TRUE, TRUE, 0);

    /* Barre d’état */
    a->statusbar = gtk_statusbar_new();
    a->status_ctx = gtk_statusbar_get_context_id(GTK_STATUSBAR(a->statusbar), "main");
    gtk_box_pack_start(GTK_BOX(vbox), a->statusbar, FALSE, FALSE, 0);

    set_status(a, "Prêt. Ctrl+1, Ctrl+2, Ctrl+3 pour changer d’onglet.");
}

int main(int argc, char **argv)
{
    App app = {0};

    gtk_init(&argc, &argv);
    theme_init(&app);
    build_window(&app);
    gtk_widget_show_all(app.window);
    gtk_main();
    return 0;
}
