#include "../app.h"

/* #include <cmath> */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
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

    double image_x = (screen_x - offset_x) / scale;
    double image_y = (screen_y - offset_y) / scale;

    if (image_x < 0.0 || image_y < 0.0 ||
        image_x >= image_width || image_y >= image_height) {
        return FALSE;
    }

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

/* =========================================================
 * Extraction, binning horizontal et vertical,
 * calcul de la variance et binarisation
 *
 * Chaque pixel source est lu une seule fois.
 * ========================================================= */

gboolean star_select_finder_extract(
    App *a,
    StarROI *roi,
    guint bin_size,
    uint16_t *threshold_out
)
{
    if (!a || !roi || !a->collimation_image ||
        !a->star_roi_visible || bin_size == 0)
        return FALSE;

    GdkPixbuf *image = a->collimation_image;

    guint channels = gdk_pixbuf_get_n_channels(image);
    guint bits_per_sample =
        gdk_pixbuf_get_bits_per_sample(image);

    if (bits_per_sample != 8 ||
        (channels != 1 && channels != 2 &&
         channels != 3 && channels != 4))
        return FALSE;

    guint roi_size = a->star_roi_actual_size;

    if (roi_size == 0)
        return FALSE;

    guint output_size = roi_size / bin_size;

    if (output_size == 0)
        return FALSE;

    guint used_size = output_size * bin_size;

    /* =====================================================
     * Vérification des dimensions et des limites du ROI
     * ===================================================== */

    guint image_width = gdk_pixbuf_get_width(image);
    guint image_height = gdk_pixbuf_get_height(image);

    if (a->star_roi_x < 0.0 || a->star_roi_y < 0.0)
        return FALSE;

    if (a->star_roi_x > image_width ||
        a->star_roi_y > image_height)
        return FALSE;

    guint roi_x = (guint)a->star_roi_x;
    guint roi_y = (guint)a->star_roi_y;

    if (roi_x > image_width ||
        roi_y > image_height ||
        roi_size > image_width - roi_x ||
        roi_size > image_height - roi_y)
        return FALSE;

    /* =====================================================
     * Calcul des dimensions mémoire
     * ===================================================== */

    if ((size_t)used_size > SIZE_MAX / output_size)
        return FALSE;

    if ((size_t)output_size > SIZE_MAX / output_size)
        return FALSE;

    size_t intermediate_count =
        (size_t)used_size * output_size;

    size_t output_count =
        (size_t)output_size * output_size;

    if (intermediate_count > SIZE_MAX / sizeof(uint64_t) ||
        output_count > SIZE_MAX / sizeof(uint16_t))
        return FALSE;

    uint64_t *horizontal_sums = malloc(
        intermediate_count * sizeof(uint64_t)
    );

    if (!horizontal_sums)
        return FALSE;

    uint16_t *output = malloc(
        output_count * sizeof(uint16_t)
    );

    if (!output) {
        free(horizontal_sums);
        return FALSE;
    }

    /* =====================================================
     * Accès aux données de l'image
     * ===================================================== */

    guchar *data = gdk_pixbuf_get_pixels(image);
    gint rowstride = gdk_pixbuf_get_rowstride(image);

    /*
     * Statistiques calculées sur les pixels originaux.
     *
     * total_sum       : somme des luminosités.
     * total_squared  : somme des luminosités au carré.
     * total_pixels   : nombre de pixels analysés.
     */

    long double total_sum = 0.0L;
    long double total_squared = 0.0L;
    uint64_t total_pixels = 0;

    /* =====================================================
     * ÉTAPE 1 : BINNING HORIZONTAL ET STATISTIQUES
     *
     * Lecture de chaque pixel source.
     * Calcul des sommes horizontales.
     * Calcul simultané de la moyenne et de la variance.
     * ===================================================== */

    for (guint y = 0; y < used_size; y++) {

        for (guint bx = 0; bx < output_size; bx++) {

            uint64_t horizontal_sum = 0;

            for (guint x = 0; x < bin_size; x++) {

                guint ix = roi_x + bx * bin_size + x;
                guint iy = roi_y + y;

                guchar *pixel =
                    data + (size_t)iy * rowstride
                    + (size_t)ix * channels;

                uint16_t value;

                if (channels >= 3) {
                    value =
                        pixel[0] +
                        pixel[1] +
                        pixel[2];
                } else {
                    value = pixel[0];
                }

                total_sum += value;
                total_squared +=
                    (long double)value * value;

                total_pixels++;

                horizontal_sum += value;
            }

            horizontal_sums[
                (size_t)y * output_size + bx
            ] = horizontal_sum;
        }
    }

    /* =====================================================
     * ÉTAPE 2 : CALCUL DU SEUIL STATISTIQUE
     *
     * Seuil = moyenne - 1 écart-type.
     *
     * Les statistiques sont calculées sur les pixels
     * originaux, avant le binning.
     * ===================================================== */

    if (total_pixels == 0) {
        free(horizontal_sums);
        free(output);
        return FALSE;
    }

    long double mean =
        total_sum / total_pixels;

    long double mean_squared =
        total_squared / total_pixels;

    long double variance =
        mean_squared - mean * mean;

    /*
     * Protection contre une éventuelle petite valeur
     * négative due aux imprécisions numériques.
     */

    if (variance < 0.0L)
        variance = 0.0L;

    long double threshold_value =
       mean - sqrtl(variance);

    /*
     * Arrondi supérieur pour conserver un seuil entier.
     */

    uint16_t threshold =
        (uint16_t)ceill(threshold_value);

    /* =====================================================
     * ÉTAPE 3 : BINNING VERTICAL
     *
     * Regroupement des sommes horizontales.
     * Calcul de la moyenne de chaque bloc bin_size × bin_size.
     * ===================================================== */

    uint64_t block_count =
        (uint64_t)bin_size * bin_size;

    for (guint by = 0; by < output_size; by++) {

        for (guint bx = 0; bx < output_size; bx++) {

            uint64_t vertical_sum = 0;

            for (guint y = 0; y < bin_size; y++) {

                guint iy = by * bin_size + y;

                vertical_sum += horizontal_sums[
                    (size_t)iy * output_size + bx
                ];
            }

            output[
                (size_t)by * output_size + bx
            ] = (uint16_t)(vertical_sum / block_count);
        }
    }

    free(horizontal_sums);

    /* =====================================================
     * ÉTAPE 4 : BINARISATION
     *
     * Application du seuil aux moyennes binées.
     *
     * 0 = fond
     * 1 = objet lumineux
     * ===================================================== */

    for (size_t i = 0; i < output_count; i++) {
        output[i] = output[i] > threshold ? 1 : 0;
    }

    /* =====================================================
     * ÉTAPE 5 : ENREGISTREMENT DU RÉSULTAT
     * ===================================================== */

    /*
     * roi doit être initialisé à {0} ou contenir
     * un pointeur précédemment alloué par ce module.
     */

    free(roi->pixels);

    roi->pixels = output;
    roi->size = output_size;
    roi->bin_size = bin_size;

    if (threshold_out)
        *threshold_out = threshold;

    return TRUE;
}

/* =========================================================
 * Export BMP du ROI binarisé
 * ========================================================= */

gboolean star_select_finder_export_bmp(const StarROI *roi)
{
    if (!roi || !roi->pixels || roi->size == 0) {
        g_warning("Export BMP : ROI invalide.");
        return FALSE;
    }

    /* Création du dossier de destination */

    GError *error = NULL;

    if (g_mkdir_with_parents("build", 0755) != 0) {
        g_warning("Impossible de créer le dossier build.");
        return FALSE;
    }

    /* Création de l'image RGB */

    GdkPixbuf *pixbuf = gdk_pixbuf_new(
        GDK_COLORSPACE_RGB,
        FALSE,
        8,
        roi->size,
        roi->size
    );

    if (!pixbuf) {
        g_warning("Impossible de créer le GdkPixbuf.");
        return FALSE;
    }

    guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
    gint rowstride = gdk_pixbuf_get_rowstride(pixbuf);

    for (guint y = 0; y < roi->size; y++) {
        for (guint x = 0; x < roi->size; x++) {

            guchar value =
                roi->pixels[(size_t)y * roi->size + x] ? 255 : 0;

            guchar *pixel =
                pixels + (size_t)y * rowstride + (size_t)x * 3;

            pixel[0] = value;
            pixel[1] = value;
            pixel[2] = value;
        }
    }

    /* Enregistrement du BMP */

    const char *filename = "roi_debug.bmp";

    gboolean success = gdk_pixbuf_save(
        pixbuf,
        filename,
        "bmp",
        &error,
        NULL
    );

    if (!success) {
        g_warning(
            "Export BMP impossible : %s",
            error ? error->message : "Erreur inconnue"
        );

        g_clear_error(&error);
    } else {
        gchar *absolute_path = g_canonicalize_filename(
            filename,
            NULL
        );

        g_message("ROI exporté : %s", absolute_path);

        g_free(absolute_path);
    }

    g_object_unref(pixbuf);

    return success;
}

/* =========================================================
 * Libération du tableau ROI
 * ========================================================= */

void star_select_finder_free_roi(StarROI *roi)
{
    if (!roi)
        return;

    free(roi->pixels);

    roi->pixels = NULL;
    roi->size = 0;
    roi->bin_size = 0;
}
