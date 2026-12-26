#include "../app.h"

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
 * Affichage du ROI circulaire
 *
 * Coordonnées de l'image.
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

/* =========================================================
 * Extraction du ROI et binarisation
 *
 * TRI-BAHTINOV :
 * Analyse de la couronne comprise entre les deux diamètres.
 *
 * DÉFOCUS :
 * Analyse de l'intégralité du disque extérieur.
 *
 * Aucun binning.
 * Chaque pixel source est lu une seule fois.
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
     * GÉOMÉTRIE
     * ===================================================== */

    guint inner_size = MIN(
        a->star_roi_inner_size,
        roi_size
    );

    double radius = roi_size / 2.0;
    double radius_squared = radius * radius;

    double inner_radius = inner_size / 2.0;
    double inner_radius_squared =
        inner_radius * inner_radius;

    /* =====================================================
     * VÉRIFICATION DES DIMENSIONS ET LIMITES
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
     * ALLOCATION
     * ===================================================== */

    if ((size_t)roi_size > SIZE_MAX / roi_size)
        return FALSE;

    size_t output_count =
        (size_t)roi_size * roi_size;

    if (output_count > SIZE_MAX / sizeof(uint16_t))
        return FALSE;

    uint16_t *output = malloc(
        output_count * sizeof(uint16_t)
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
     * ACCÈS AUX PIXELS
     * ===================================================== */

    guchar *data = gdk_pixbuf_get_pixels(image);
    gint rowstride = gdk_pixbuf_get_rowstride(image);

    long double total_sum = 0.0L;
    long double total_sum_squared = 0.0L;
    uint64_t total_pixels = 0;

    /* =====================================================
     * ÉTAPE 1 : EXTRACTION ET SÉLECTION GÉOMÉTRIQUE
     * ===================================================== */

    for (guint y = 0; y < roi_size; y++) {

        for (guint x = 0; x < roi_size; x++) {

            size_t index =
                (size_t)y * roi_size + x;

            double dx = (x + 0.5) - radius;
            double dy = (y + 0.5) - radius;

            double distance_squared =
                dx * dx + dy * dy;

            gboolean inside_outer =
                distance_squared <= radius_squared;

            gboolean inside_inner =
                distance_squared <= inner_radius_squared;

            gboolean selected = FALSE;

            /* ---------------------------------------------
             * MODE TRI-BAHTINOV
             *
             * Conserve la couronne extérieure.
             * Exclut le disque central.
             * --------------------------------------------- */

            if (a->collimation_mode ==
                COLLIMATION_MODE_TRIBATHINOV) {

                selected =
                    inside_outer && !inside_inner;
            }

            /* ---------------------------------------------
             * MODE DÉFOCUS
             *
             * Conserve l'intégralité du disque extérieur.
             * Le diamètre intérieur n'est pas utilisé.
             * --------------------------------------------- */

            else if (a->collimation_mode ==
                     COLLIMATION_MODE_DEFOCUS) {

                selected = inside_outer;
            }

            if (!selected) {
                output[index] = 0;
                continue;
            }

            /* Lecture du pixel source */

            guint ix = roi_x + x;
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

            output[index] = value;
            mask[index] = 1;

            total_sum += value;
            total_sum_squared += (long double)value * value;
            total_pixels++;
        }
    }

    /* =====================================================
     * ÉTAPE 2 : CALCUL DE LA MOYENNE ET DE LA VARIANCE
     * ===================================================== */

    if (total_pixels == 0) {
        free(mask);
        free(output);
        return FALSE;
    }

    long double mean =
        total_sum / total_pixels;

    long double variance =
        (total_sum_squared / total_pixels) - (mean * mean);

    /* Protection contre les petites erreurs numériques */

    if (variance < 0.0L)
        variance = 0.0L;

    uint16_t threshold =
        (uint16_t)ceill(mean - (sqrt(variance)/mean));

    /* =====================================================
     * ÉTAPE 3 : BINARISATION
     * ===================================================== */

    for (size_t i = 0; i < output_count; i++) {

        if (mask[i]) {
            output[i] =
                output[i] > threshold ? 1 : 0;
        }
    }

    /* =====================================================
     * ÉTAPE 4 : FILTRAGE ANTI-BRUIT
     *
     * Deux passages successifs.
     * Le masque géométrique est conservé.
     * ===================================================== */

    star_select_finder_denoise(
        &(StarROI){
            .size = roi_size,
            .bin_size = 1,
            .pixels = output
        },
        mask
    );

    free(mask);

    /* =====================================================
     * ÉTAPE 5 : ENREGISTREMENT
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
 *
 * PASSAGE 1 : Filtre par voisinage
 * - Analyse des 8 voisins.
 * - Inversion si moins de 2 voisins possèdent
 *   la même valeur que le pixel central.
 *
 * PASSAGE 2 : Filtre médian 3 × 3
 * - Analyse des 9 positions.
 * - Blanc si au moins 5 pixels sont blancs.
 *
 * Les pixels extérieurs à la zone sélectionnée restent noirs.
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

    uint16_t *filtered = malloc(
        count * sizeof(uint16_t)
    );

    if (!filtered)
        return;

    /* =====================================================
     * PASSAGE 1 : FILTRE PAR VOISINAGE
     * ===================================================== */

    memcpy(
        filtered,
        roi->pixels,
        count * sizeof(uint16_t)
    );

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
                        nx >= (int)size ||
                        ny >= (int)size)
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

            if (same_neighbors < 2) {
                filtered[index] =
                    !roi->pixels[index];
            }
        }
    }

    /* Résultat du premier passage */

    memcpy(
        roi->pixels,
        filtered,
        count * sizeof(uint16_t)
    );

    /* =====================================================
     * PASSAGE 2 : FILTRE MÉDIAN 3 × 3
     * ===================================================== */

    memcpy(
        filtered,
        roi->pixels,
        count * sizeof(uint16_t)
    );

    for (guint y = 0; y < size; y++) {

        for (guint x = 0; x < size; x++) {

            size_t index = (size_t)y * size + x;

            if (!mask[index]) {
                filtered[index] = 0;
                continue;
            }

            guint white_count = 0;

            for (int dy = -1; dy <= 1; dy++) {

                for (int dx = -1; dx <= 1; dx++) {

                    int nx = (int)x + dx;
                    int ny = (int)y + dy;

                    if (nx < 0 || ny < 0 ||
                        nx >= (int)size ||
                        ny >= (int)size)
                        continue;

                    size_t neighbor_index =
                        (size_t)ny * size + nx;

                    if (mask[neighbor_index] &&
                        roi->pixels[neighbor_index] == 1) {

                        white_count++;
                    }
                }
            }

            filtered[index] =
                white_count >= 4 ? 1 : 0;
        }
    }

    /* Enregistrement du résultat final */

    memcpy(
        roi->pixels,
        filtered,
        count * sizeof(uint16_t)
    );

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

    if (g_mkdir_with_parents("build", 0755) != 0) {
        g_warning("Impossible de créer le dossier build.");
        return FALSE;
    }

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
                roi->pixels[(size_t)y * roi->size + x]
                ? 255 : 0;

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
