
#ifndef STAR_SELECT_FINDER_H
#define STAR_SELECT_FINDER_H

#include "../app.h"

gboolean star_select_finder_select(
    App *a,
    GtkWidget *widget,
    double screen_x,
    double screen_y
);

void star_select_finder_set_roi_size(
    App *a,
    guint size
);

void star_select_finder_draw(
    App *a,
    cairo_t *cr,
    double scale
);

#endif
