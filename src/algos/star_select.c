
#include "star_select.h"

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* =========================================================
 * PROTOTYPES INTERNES
 * ========================================================= */

static void star_select_finder_denoise(
    StarROI *roi,
    const uint8_t *mask
);

/* =========================================================
 * EXTRACTION DU ROI ET BINARISATION
 * ========================================================= */

gboolean star_select_finder_extract(
    App *a,
    StarROI *roi,
    guint bin_size,
    uint16_t *threshold_out
)
{
    (void)bin_size;

    if (!a || !roi || !a->collimation_image ||
        !a->star_roi_visible)
        return FALSE;

    if (a->collimation_mode != COLLIMATION_MODE_TRIBATHINOV &&
        a->collimation_mode != COLLIMATION_MODE_DEFOCUS)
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

    /* =====================================================
     * ÉTAPE 1 : GÉOMÉTRIE
     * ===================================================== */

    double radius = roi_size / 2.0;
    double radius_squared = radius * radius;

    double inner_radius = 0.0;
    double inner_radius_squared = 0.0;

    if (a->collimation_mode == COLLIMATION_MODE_TRIBATHINOV) {

        guint inner_size = MIN(
            a->star_roi_inner_size,
            roi_size
        );

        inner_radius = inner_size / 2.0;
        inner_radius_squared = inner_radius * inner_radius;
    }

    /* =====================================================
     * ÉTAPE 2 : VÉRIFICATION DES LIMITES
     * ===================================================== */

    guint image_width = gdk_pixbuf_get_width(image);
    guint image_height = gdk_pixbuf_get_height(image);

    if (a->star_roi_x < 0.0 || a->star_roi_y < 0.0 ||
        a->star_roi_x >= image_width ||
        a->star_roi_y >= image_height)
        return FALSE;

    guint roi_x = (guint)a->star_roi_x;
    guint roi_y = (guint)a->star_roi_y;

    if (roi_size > image_width - roi_x ||
        roi_size > image_height - roi_y)
        return FALSE;

    /* =====================================================
     * ÉTAPE 3 : ALLOCATION
     * ===================================================== */

    if ((size_t)roi_size > SIZE_MAX / roi_size)
        return FALSE;

    size_t output_count = (size_t)roi_size * roi_size;

    if (output_count > SIZE_MAX / sizeof(uint16_t))
        return FALSE;

    uint16_t *output = calloc(
        output_count,
        sizeof(uint16_t)
    );

    if (!output)
        return FALSE;

    uint8_t *mask = calloc(
        output_count,
        sizeof(uint8_t)
    );

    if (!mask) {
        free(output);
        return FALSE;
    }

    /* =====================================================
     * ÉTAPE 4 : ACCÈS AUX PIXELS
     * ===================================================== */

    guchar *data = gdk_pixbuf_get_pixels(image);
    gint rowstride = gdk_pixbuf_get_rowstride(image);

    long double total_sum = 0.0L;
    long double total_sum_squared = 0.0L;

    uint64_t total_pixels = 0;


    /* =====================================================
     * ÉTAPE 5 : EXTRACTION ET SÉLECTION GÉOMÉTRIQUE
     * ===================================================== */

    for (guint y = 0; y < roi_size; y++) {

        for (guint x = 0; x < roi_size; x++) {

            size_t index = (size_t)y * roi_size + x;

            double dx = (x + 0.5) - radius;
            double dy = (y + 0.5) - radius;

            double distance_squared = dx * dx + dy * dy;

            gboolean inside_outer =
                distance_squared <= radius_squared;

            gboolean inside_inner =
                distance_squared <= inner_radius_squared;

            /*
             * La couronne reste la zone utile en Tri-Bahtinov.
             * Le disque entier est utilisé en défocalisé.
             */

            gboolean selected =
                a->collimation_mode == COLLIMATION_MODE_TRIBATHINOV
                    ? inside_outer && !inside_inner
                    : inside_outer;

            if (!inside_outer)
                continue;

            guint ix = roi_x + x;
            guint iy = roi_y + y;

            guchar *pixel =
                data + (size_t)iy * rowstride
                + (size_t)ix * channels;

            uint16_t value;

            if (channels >= 3) {
                value = pixel[0] + pixel[1] + pixel[2];
            } else {
                value = pixel[0];
            }

            /*
             * Moyenne et variance calculées sur le disque entier,
             * quel que soit le mode de collimation.
             */

            total_sum += value;
            total_sum_squared += (long double)value * value;
            total_pixels++;

            /*
             * Seuls les pixels de la zone sélectionnée sont
             * conservés pour la binarisation.
             */

            if (!selected)
                continue;

            output[index] = value;
            mask[index] = 1;
        }
    }

    /* =====================================================
     * ÉTAPE 6 : MOYENNE ET VARIANCE
     * ===================================================== */

    if (total_pixels == 0) {
        free(mask);
        free(output);
        return FALSE;
    }

    long double mean = total_sum / total_pixels;

    long double variance =
        (total_sum_squared / total_pixels) - (mean * mean);

    if (variance < 0.0L)
        variance = 0.0L;

    /* =====================================================
     * ÉTAPE 7 : CALCUL DU SEUIL
     * ===================================================== */

    long double threshold_value = 0.0L;

    if (mean > 0.0L) {
        threshold_value = ceill(
            mean - (sqrtl(variance) / mean)
        );
    }

    if (threshold_value < 0.0L)
        threshold_value = 0.0L;

    if (threshold_value > 765.0L)
        threshold_value = 765.0L;

    uint16_t threshold = (uint16_t)threshold_value;

    /* =====================================================
     * ÉTAPE 8 : BINARISATION
     * ===================================================== */

    for (size_t i = 0; i < output_count; i++) {

        if (mask[i]) {
            output[i] = output[i] > threshold ? 1 : 0;
        }
    }

    /* =====================================================
     * ÉTAPE 9 : FILTRAGE ANTI-BRUIT
     * ===================================================== */

    StarROI temporary_roi = {
        .size = roi_size,
        .bin_size = 1,
        .pixels = output
    };

    star_select_finder_denoise(&temporary_roi, mask);

    free(mask);

    /* =====================================================
     * ÉTAPE 10 : ENREGISTREMENT
     * ===================================================== */

    free(roi->pixels);

    roi->pixels = output;
    roi->size = roi_size;
    roi->bin_size = 1;

    if (threshold_out)
        *threshold_out = threshold;

    return TRUE;
}

/* =========================================================
 * FILTRAGE COMBINÉ
 * ========================================================= */

static void star_select_finder_denoise(
    StarROI *roi,
    const uint8_t *mask
)
{
    if (!roi || !roi->pixels || !mask || roi->size < 3)
        return;

    guint size = roi->size;

    size_t count = (size_t)size * size;

    uint16_t *filtered = malloc(count * sizeof(uint16_t));

    if (!filtered)
        return;

    /* =====================================================
     * PASSAGE 1 : FILTRE PAR VOISINAGE
     * ===================================================== */

    memcpy(filtered, roi->pixels, count * sizeof(uint16_t));

    for (guint y = 0; y < size; y++) {

        for (guint x = 0; x < size; x++) {

            size_t index = (size_t)y * size + x;

            if (!mask[index]) {
                filtered[index] = 0;
                continue;
            }

            guint same_neighbors = 0;

            for (int dy = -1; dy <= 1; dy++) {

                for (int dx = -1; dx <= 1; dx++) {

                    if (dx == 0 && dy == 0)
                        continue;

                    int nx = (int)x + dx;
                    int ny = (int)y + dy;

                    if (nx < 0 || ny < 0 ||
                        nx >= (int)size || ny >= (int)size)
                        continue;

                    size_t neighbor_index =
                        (size_t)ny * size + nx;

                    if (mask[neighbor_index] &&
                        roi->pixels[neighbor_index] ==
                        roi->pixels[index]) {

                        same_neighbors++;
                    }
                }
            }

            if (same_neighbors < 4) {
                filtered[index] =
                    roi->pixels[index] == 0 ? 1 : 0;
            }
        }
    }

    memcpy(roi->pixels, filtered, count * sizeof(uint16_t));

    /* =====================================================
     * PASSAGE 2 : FILTRE MAJORITAIRE 3 × 3
     * ===================================================== */

    memcpy(filtered, roi->pixels, count * sizeof(uint16_t));

    for (guint y = 0; y < size; y++) {

        for (guint x = 0; x < size; x++) {

            size_t index = (size_t)y * size + x;

            if (!mask[index]) {
                filtered[index] = 0;
                continue;
            }

            guint white_count = 0;
            guint valid_count = 0;

            for (int dy = -1; dy <= 1; dy++) {

                for (int dx = -1; dx <= 1; dx++) {

                    int nx = (int)x + dx;
                    int ny = (int)y + dy;

                    if (nx < 0 || ny < 0 ||
                        nx >= (int)size || ny >= (int)size)
                        continue;

                    size_t neighbor_index =
                        (size_t)ny * size + nx;

                    if (!mask[neighbor_index])
                        continue;

                    valid_count++;

                    if (roi->pixels[neighbor_index] == 1)
                        white_count++;
                }
            }

            filtered[index] =
                white_count > valid_count / 2 ? 1 : 0;
        }
    }

    memcpy(roi->pixels, filtered, count * sizeof(uint16_t));

    free(filtered);
}

/* =========================================================
 * EXPORT BMP DU ROI BINARISÉ
 * ========================================================= */

gboolean star_select_finder_export_bmp(const StarROI *roi)
{
    if (!roi || !roi->pixels || roi->size == 0) {
        g_warning("Export BMP : ROI invalide.");
        return FALSE;
    }

    GError *error = NULL;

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

        gchar *absolute_path =
            g_canonicalize_filename(filename, NULL);

        g_message("ROI exporté : %s", absolute_path);

        g_free(absolute_path);
    }

    g_object_unref(pixbuf);

    return success;
}

/* =========================================================
 * LIBÉRATION DU TABLEAU ROI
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
