
#include "../app.h"

#include <math.h>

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
    if (!a->collimation_image)
        return FALSE;

    int viewport_width = gtk_widget_get_allocated_width(widget);
    int viewport_height = gtk_widget_get_allocated_height(widget);

    int image_width = gdk_pixbuf_get_width(a->collimation_image);
    int image_height = gdk_pixbuf_get_height(a->collimation_image);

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
    if (!a || !a->collimation_image)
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

    /* Conversion des coordonnées écran en coordonnées image */

    double image_x = (screen_x - offset_x) / scale;
    double image_y = (screen_y - offset_y) / scale;

    /* Refuser les clics en dehors de l'image */

    if (image_x < 0.0 || image_y < 0.0 ||
        image_x >= image_width || image_y >= image_height) {
        return FALSE;
    }

    /* Taille effective du ROI */

    guint roi_size = a->star_roi_size;

    if (roi_size == 0)
        roi_size = 1;

    /*
     * Le ROI doit pouvoir tenir entièrement dans l'image.
     * Sur une image plus petite que la taille demandée,
     * on réduit automatiquement sa dimension.
     */

    roi_size = MIN(
        roi_size,
        (guint)MIN(image_width, image_height)
    );

    double half_size = roi_size / 2.0;

    /* Position initiale : centrée sur le clic */

    double roi_x = image_x - half_size;
    double roi_y = image_y - half_size;

    /*
     * Correction des limites :
     * le ROI est décalé sans modifier sa taille.
     */

    roi_x = CLAMP(
        roi_x,
        0.0,
        image_width - roi_size
    );

    roi_y = CLAMP(
        roi_y,
        0.0,
        image_height - roi_size
    );

    /* Enregistrement de la sélection */

    a->star_roi_x = roi_x;
    a->star_roi_y = roi_y;
    a->star_roi_actual_size = roi_size;
    a->star_roi_visible = TRUE;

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

    /*
     * Si un ROI est déjà affiché, on le recalcule
     * à partir de son centre actuel.
     */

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

    if (a->collimation_preview)
        gtk_widget_queue_draw(a->collimation_preview);
}

/* =========================================================
 * Affichage du ROI
 *
 * Cette fonction est appelée dans le contexte Cairo
 * des coordonnées de l'image.
 * ========================================================= */

void star_select_finder_draw(
    App *a,
    cairo_t *cr,
    double scale
)
{
    if (!a || !a->star_roi_visible)
        return;

    if (a->star_roi_actual_size == 0 || scale <= 0.0)
        return;

    double line_width = 2.0 / scale;

    double inset = line_width / 2.0;

    cairo_save(cr);

    cairo_set_source_rgb(cr, 0.2, 1.0, 0.35);
    cairo_set_line_width(cr, line_width);

    cairo_rectangle(
        cr,
        a->star_roi_x + inset,
        a->star_roi_y + inset,
        a->star_roi_actual_size - line_width,
        a->star_roi_actual_size - line_width
    );

    cairo_stroke(cr);

    cairo_restore(cr);
}
