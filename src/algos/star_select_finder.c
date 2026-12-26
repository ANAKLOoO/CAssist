
#include "star_select_finder.h"

#include <math.h>

/* =========================================================
 * PROTOTYPES INTERNES
 * ========================================================= */

static void star_select_finder_update_inner_size(App *a);

/* =========================================================
 * Mise à jour du diamètre intérieur en mode défocus
 * ========================================================= */

static void star_select_finder_update_inner_size(App *a)
{
    if (!a || a->collimation_mode != COLLIMATION_MODE_DEFOCUS)
        return;

    guint outer_size = a->star_roi_actual_size > 0
        ? a->star_roi_actual_size
        : a->star_roi_size;

    a->star_roi_inner_size = (guint)lround(outer_size * 0.8);

    if (a->spin_roi_inner_size) {
        gtk_spin_button_set_value(
            GTK_SPIN_BUTTON(a->spin_roi_inner_size),
            a->star_roi_inner_size
        );
    }
}

/* =========================================================
 * Transformation écran -> image
 * ========================================================= */

static gboolean get_image_transform(
    App *a,
    GtkWidget *widget,
    double *scale,
    double *offset_x,
    double *offset_y
)
{
    if (!a || !widget || !a->collimation_image)
        return FALSE;

    int viewport_width =
        gtk_widget_get_allocated_width(widget);

    int viewport_height =
        gtk_widget_get_allocated_height(widget);

    int image_width =
        gdk_pixbuf_get_width(a->collimation_image);

    int image_height =
        gdk_pixbuf_get_height(a->collimation_image);

    if (viewport_width <= 0 || viewport_height <= 0 ||
        image_width <= 0 || image_height <= 0)
        return FALSE;

    double fit_x = (double)viewport_width / image_width;
    double fit_y = (double)viewport_height / image_height;

    double fit_scale = MIN(fit_x, fit_y);

    *scale = fit_scale * a->image_zoom;

    if (*scale <= 0.0)
        return FALSE;

    *offset_x =
        (viewport_width - image_width * *scale) / 2.0
        + a->image_pan_x;

    *offset_y =
        (viewport_height - image_height * *scale) / 2.0
        + a->image_pan_y;

    return TRUE;
}

/* =========================================================
 * Sélection d'une étoile
 * ========================================================= */

gboolean star_select_finder_select(
    App *a,
    GtkWidget *widget,
    double screen_x,
    double screen_y
)
{
    if (!a || !widget || !a->collimation_image)
        return FALSE;

    double scale;
    double offset_x;
    double offset_y;

    if (!get_image_transform(
        a,
        widget,
        &scale,
        &offset_x,
        &offset_y
    )) {
        return FALSE;
    }

    int image_width =
        gdk_pixbuf_get_width(a->collimation_image);

    int image_height =
        gdk_pixbuf_get_height(a->collimation_image);

    double image_x = (screen_x - offset_x) / scale;
    double image_y = (screen_y - offset_y) / scale;

    if (image_x < 0.0 || image_y < 0.0 ||
        image_x >= image_width || image_y >= image_height)
        return FALSE;

    guint roi_size = a->star_roi_size;

    if (roi_size == 0)
        roi_size = 1;

    roi_size = MIN(
        roi_size,
        (guint)MIN(image_width, image_height)
    );

    double half_size = roi_size / 2.0;

    double roi_x = image_x - half_size;
    double roi_y = image_y - half_size;

    roi_x = CLAMP(roi_x, 0.0, image_width - roi_size);
    roi_y = CLAMP(roi_y, 0.0, image_height - roi_size);

    a->star_roi_x = roi_x;
    a->star_roi_y = roi_y;
    a->star_roi_actual_size = roi_size;
    a->star_roi_visible = TRUE;

    star_select_finder_update_inner_size(a);

    gtk_widget_queue_draw(widget);

    return TRUE;
}

/* =========================================================
 * Modification de la taille du ROI
 * ========================================================= */

void star_select_finder_set_roi_size(
    App *a,
    guint size
)
{
    if (!a)
        return;

    a->star_roi_size = MAX(size, 1);

    if (a->star_roi_visible && a->collimation_image) {

        double center_x =
            a->star_roi_x + a->star_roi_actual_size / 2.0;

        double center_y =
            a->star_roi_y + a->star_roi_actual_size / 2.0;

        int image_width =
            gdk_pixbuf_get_width(a->collimation_image);

        int image_height =
            gdk_pixbuf_get_height(a->collimation_image);

        guint actual_size = MIN(
            a->star_roi_size,
            (guint)MIN(image_width, image_height)
        );

        a->star_roi_actual_size = actual_size;

        a->star_roi_x = CLAMP(
            center_x - actual_size / 2.0,
            0.0,
            image_width - actual_size
        );

        a->star_roi_y = CLAMP(
            center_y - actual_size / 2.0,
            0.0,
            image_height - actual_size
        );
    }

    star_select_finder_update_inner_size(a);

    if (a->collimation_preview)
        gtk_widget_queue_draw(a->collimation_preview);
}

/* =========================================================
 * Affichage du ROI circulaire
 * ========================================================= */

void star_select_finder_draw(
    App *a,
    cairo_t *cr,
    double scale
)
{
    if (!a || !cr || !a->star_roi_visible)
        return;

    if (a->star_roi_actual_size == 0 || scale <= 0.0)
        return;

    double radius = a->star_roi_actual_size / 2.0;

    cairo_save(cr);

    cairo_set_source_rgb(cr, 0.2, 1.0, 0.35);
    cairo_set_line_width(cr, 2.0 / scale);

    cairo_arc(
        cr,
        a->star_roi_x + radius,
        a->star_roi_y + radius,
        radius,
        0.0,
        2.0 * G_PI
    );

    cairo_stroke(cr);

    cairo_restore(cr);
}
