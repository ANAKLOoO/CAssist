
#ifndef STAR_SELECT_H
#define STAR_SELECT_H

#include "../app.h"

gboolean star_select_finder_extract(
    App *a,
    StarROI *roi,
    guint bin_size,
    uint16_t *threshold_out
);

gboolean star_select_finder_export_bmp(
    const StarROI *roi
);

void star_select_finder_free_roi(
    StarROI *roi
);

#endif
