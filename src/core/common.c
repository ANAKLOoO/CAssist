/*
 * Assistant de collimation — outils d’interface partagés
 */

#include "../app.h"

void set_status(App *a, const char *msg)
{
    gtk_statusbar_pop(GTK_STATUSBAR(a->statusbar), a->status_ctx);
    gtk_statusbar_push(GTK_STATUSBAR(a->statusbar), a->status_ctx, msg);
}

GtkWidget *make_frame(const char *title, GtkWidget *content)
{
    GtkWidget *frame = gtk_frame_new(title);

    gtk_container_set_border_width(GTK_CONTAINER(content), 12);
    gtk_container_add(GTK_CONTAINER(frame), content);
    return frame;
}

GtkWidget *make_grid(void)
{
    GtkWidget *grid = gtk_grid_new();

    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    return grid;
}

void add_row(GtkWidget *grid, int row, const char *label, GtkWidget *widget)
{
    GtkWidget *lbl = gtk_label_new(label);

    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_widget_set_hexpand(widget, TRUE);
    gtk_grid_attach(GTK_GRID(grid), lbl, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), widget, 1, row, 1, 1);
}

GtkWidget *make_readout(const char *text)
{
    GtkWidget *lbl = gtk_label_new(text);

    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "readout");
    return lbl;
}

static gboolean on_draw_preview(GtkWidget *w, cairo_t *cr, gpointer data)
{
    const char *msg = data;
    int width  = gtk_widget_get_allocated_width(w);
    int height = gtk_widget_get_allocated_height(w);
    cairo_text_extents_t e;

    cairo_set_source_rgb(cr, 0.07, 0.07, 0.07);
    cairo_paint(cr);

    cairo_set_source_rgb(cr, 0.62, 0.62, 0.62);
    cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 14.0);
    cairo_text_extents(cr, msg, &e);
    cairo_move_to(cr, (width - e.width) / 2.0 - e.x_bearing,
                      (height - e.height) / 2.0 - e.y_bearing);
    cairo_show_text(cr, msg);
    return FALSE;
}

/* Zone d’aperçu (fond sombre, bordure « enfoncée »). `message` doit rester
 * valide tant que la zone existe (une chaîne littérale convient). */
GtkWidget *make_preview(const char *message)
{
    GtkWidget *area  = gtk_drawing_area_new();
    GtkWidget *frame = gtk_frame_new(NULL);

    gtk_widget_set_size_request(area, 480, 360);
    g_signal_connect(area, "draw", G_CALLBACK(on_draw_preview), (gpointer)message);

    gtk_style_context_add_class(gtk_widget_get_style_context(frame), "preview");
    gtk_container_add(GTK_CONTAINER(frame), area);
    gtk_widget_set_hexpand(frame, TRUE);
    gtk_widget_set_vexpand(frame, TRUE);
    return frame;
}
