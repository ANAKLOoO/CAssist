
#include "star_spikes_detector.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SPIKE_PI 3.14159265358979323846

/* 720 échantillons sur 360°, soit 0,5° par échantillon. */
#define SPIKE_ANGLE_SAMPLES 720
#define SPIKE_HALF_SAMPLES (SPIKE_ANGLE_SAMPLES / 2)

/* Rééchantillonnage radial. */
#define SPIKE_RADIAL_VALUES 30
#define SPIKE_RING_VALUES 5

/* Longueur minimale d'un segment lumineux. */
#define SPIKE_MIN_RUN 2

/* =========================================================
 * Échantillonnage bilinéaire
 * ========================================================= */

static double sample_bilinear(
    const uint16_t *src,
    guint width,
    guint height,
    double x,
    double y
)
{
    if (!src || width < 2 || height < 2)
        return 0.0;

    if (x < 0.0 || y < 0.0 ||
        x >= (double)(width - 1) ||
        y >= (double)(height - 1))
        return 0.0;

    guint x0 = (guint)floor(x);
    guint y0 = (guint)floor(y);

    double fx = x - x0;
    double fy = y - y0;

    /*
     * L'image est déjà binarisée :
     * toute valeur non nulle représente un pixel blanc.
     */
    double p00 = src[y0 * width + x0] != 0;
    double p10 = src[y0 * width + x0 + 1] != 0;
    double p01 = src[(y0 + 1) * width + x0] != 0;
    double p11 = src[(y0 + 1) * width + x0 + 1] != 0;

    double top = p00 * (1.0 - fx) + p10 * fx;
    double bottom = p01 * (1.0 - fx) + p11 * fx;

    return top * (1.0 - fy) + bottom * fy;
}

/* =========================================================
 * Coordonnées cartésiennes -> polaires
 * ========================================================= */

/*
 * Chaque ligne de sortie représente un rayon.
 * Chaque colonne représente un angle.
 *
 * Le centre du repère est le centre de la ROI.
 *
 * Les rayons sont prélevés directement à partir de
 * inner_radius, avec un pas radial de 1 pixel.
 */
static gboolean cartesian_to_polar(
    const StarROI *roi,
    guint inner_radius,
    guint radial_count,
    uint8_t *polar
)
{
    if (!roi || !roi->pixels || !polar ||
        roi->size < 2 || radial_count == 0)
        return FALSE;

    double center_x = ((double)roi->size - 1.0) * 0.5;
    double center_y = ((double)roi->size - 1.0) * 0.5;

    for (guint r_idx = 0; r_idx < radial_count; ++r_idx) {
        double radius = (double)inner_radius + (double)r_idx + 0.5;

        for (guint t_idx = 0;
             t_idx < SPIKE_ANGLE_SAMPLES;
             ++t_idx) {

            double theta =
                2.0 * SPIKE_PI *
                (double)t_idx / (double)SPIKE_ANGLE_SAMPLES;

            double x = center_x + radius * cos(theta);
            double y = center_y + radius * sin(theta);

            double value = sample_bilinear(
                roi->pixels,
                roi->size,
                roi->size,
                x,
                y
            );

            polar[
                r_idx * SPIKE_ANGLE_SAMPLES + t_idx
            ] = (value >= 0.5) ? 1 : 0;
        }
    }

    return TRUE;
}

/* =========================================================
 * Rééchantillonnage radial en 30 valeurs
 * ========================================================= */

/*
 * Le nombre de lignes radiales d'origine peut ne pas être
 * divisible par 30.
 *
 * Chaque valeur de sortie représente la moyenne des pixels
 * radiaux qui couvrent son intervalle.
 *
 * Les intervalles sont calculés proportionnellement :
 * les groupes peuvent donc avoir des tailles différentes.
 *
 * Le résultat est rebinarisé :
 * moyenne >= 0,5 : blanc
 * moyenne <  0,5 : noir
 */
static void resample_radial(
    const uint8_t *polar,
    guint radial_count,
    uint8_t *resampled
)
{
    for (guint out_r = 0;
         out_r < SPIKE_RADIAL_VALUES;
         ++out_r) {

        double start =
            (double)out_r * radial_count /
            (double)SPIKE_RADIAL_VALUES;

        double end =
            (double)(out_r + 1) * radial_count /
            (double)SPIKE_RADIAL_VALUES;

        guint first = (guint)floor(start);
        guint last = (guint)ceil(end);

        if (last > radial_count)
            last = radial_count;

        for (guint theta = 0;
             theta < SPIKE_ANGLE_SAMPLES;
             ++theta) {

            double sum = 0.0;
            double total_weight = 0.0;

            for (guint r = first; r < last; ++r) {
                double overlap_start =
                    fmax(start, (double)r);

                double overlap_end =
                    fmin(end, (double)(r + 1));

                double weight = overlap_end - overlap_start;

                if (weight <= 0.0)
                    continue;

                sum +=
                    polar[r * SPIKE_ANGLE_SAMPLES + theta]
                    * weight;

                total_weight += weight;
            }

            double mean = (total_weight > 0.0)
                ? sum / total_weight
                : 0.0;

            resampled[
                out_r * SPIKE_ANGLE_SAMPLES + theta
            ] = (mean >= 0.5) ? 1 : 0;
        }
    }
}

/* =========================================================
 * Profil angulaire d'un sous-anneau
 * ========================================================= */

/*
 * Les cinq lignes radiales d'un sous-anneau votent
 * pour chaque angle.
 *
 * Au moins trois valeurs blanches sur cinq :
 * l'angle est considéré comme lumineux.
 */
static void build_angular_profile(
    const uint8_t *resampled,
    guint ring_index,
    uint8_t *profile
)
{
    guint first_row = ring_index * SPIKE_RING_VALUES;

    for (guint theta = 0;
         theta < SPIKE_ANGLE_SAMPLES;
         ++theta) {

        guint white_count = 0;

        for (guint r = 0; r < SPIKE_RING_VALUES; ++r) {
            guint index =
                (first_row + r) * SPIKE_ANGLE_SAMPLES + theta;

            white_count += resampled[index] != 0;
        }

        profile[theta] = (white_count >= 3) ? 1 : 0;
    }
}

/* =========================================================
 * Enregistrement d'un segment
 * ========================================================= */

static void store_detection(
    StarSpikesRing *ring,
    guint start,
    guint length
)
{
    if (!ring || length < SPIKE_MIN_RUN)
        return;

    if (ring->count >= STAR_SPIKES_MAX_DETECTIONS)
        return;

    double middle =
        (double)start + ((double)length - 1.0) * 0.5;

    while (middle >= (double)SPIKE_HALF_SAMPLES)
        middle -= (double)SPIKE_HALF_SAMPLES;

    double angle =
        middle * SPIKE_PI / (double)SPIKE_HALF_SAMPLES;

    StarSpikesDetection *detection =
        &ring->detections[ring->count++];

    detection->angle = angle;

    detection->x =
        ring->radius * cos(angle);

    detection->y =
        ring->radius * sin(angle);

    detection->width =
        (double)length *
        ring->radius *
        SPIKE_PI /
        (double)SPIKE_HALF_SAMPLES;
}

/* =========================================================
 * Recherche des segments lumineux
 * ========================================================= */

/*
 * On travaille sur un demi-tour :
 * une droite possède une orientation comprise entre 0 et 180°.
 *
 * Le parcours est circulaire afin de ne pas perdre un segment
 * situé à cheval sur 0° et 180°.
 */
static void scan_ring(
    StarSpikesRing *ring,
    const uint8_t *profile
)
{
    if (!ring || !profile)
        return;

    guint first_dark = SPIKE_HALF_SAMPLES;

    for (guint i = 0; i < SPIKE_HALF_SAMPLES; ++i) {
        if (!profile[i]) {
            first_dark = i;
            break;
        }
    }

    /* Profil entièrement blanc : aucune direction isolable. */
    if (first_dark == SPIKE_HALF_SAMPLES)
        return;

    guint run_start = 0;
    guint run_length = 0;

    /*
     * Départ juste après un pixel sombre.
     * Cela permet de parcourir les segments circulaires
     * sans traitement particulier aux extrémités.
     */
    for (guint step = 1;
         step <= SPIKE_HALF_SAMPLES;
         ++step) {

        guint index =
            (first_dark + step) % SPIKE_HALF_SAMPLES;

        if (profile[index]) {
            if (run_length == 0)
                run_start = index;

            ++run_length;
        } else {
            if (run_length >= SPIKE_MIN_RUN) {
                store_detection(
                    ring,
                    run_start,
                    run_length
                );
            }

            run_length = 0;
        }
    }
}

/* =========================================================
 * Détecteur principal
 * ========================================================= */

gboolean star_spikes_detector_run(
    const StarROI *roi,
    guint inner_radius,
    guint outer_radius,
    StarSpikesDetectorResult *result
)
{
    if (!roi || !roi->pixels || !result ||
        roi->size < 2 ||
        outer_radius <= inner_radius)
        return FALSE;

    memset(result, 0, sizeof(*result));

    double center = ((double)roi->size - 1.0) * 0.5;

    result->center_x = center;
    result->center_y = center;

    /*
     * Vérification des limites de la ROI.
     */
    double max_radius = center;

    if ((double)outer_radius > max_radius)
        return FALSE;

    /*
     * Nombre de rayons prélevés à partir du rayon intérieur.
     * L'arrondi supérieur permet de couvrir toute l'épaisseur.
     */
    guint radial_count =
        (guint)ceil((double)(outer_radius - inner_radius));

    if (radial_count == 0)
        return FALSE;

    /*
     * Allocation de l'image polaire et de l'image
     * rééchantillonnée.
     */
    size_t polar_size =
        (size_t)radial_count * SPIKE_ANGLE_SAMPLES;

    size_t resampled_size =
        (size_t)SPIKE_RADIAL_VALUES * SPIKE_ANGLE_SAMPLES;

    uint8_t *polar = calloc(polar_size, sizeof(uint8_t));
    uint8_t *resampled = calloc(resampled_size, sizeof(uint8_t));

    if (!polar || !resampled) {
        free(polar);
        free(resampled);
        return FALSE;
    }

    /*
     * 1. Conversion cartésienne -> polaire.
     */
    if (!cartesian_to_polar(
        roi,
        inner_radius,
        radial_count,
        polar
    )) {
        free(polar);
        free(resampled);
        return FALSE;
    }

    /*
     * 2. Rééchantillonnage radial en 30 valeurs.
     */
    resample_radial(
        polar,
        radial_count,
        resampled
    );

    free(polar);

    /*
     * 3. Analyse des six sous-anneaux.
     */
    for (guint ring_index = 0;
         ring_index < STAR_SPIKES_RING_COUNT;
         ++ring_index) {

        StarSpikesRing *ring =
            &result->rings[ring_index];

        /*
         * Rayon représentatif : milieu des cinq lignes
         * du sous-anneau.
         */
        double radial_position =
            ((double)(ring_index * SPIKE_RING_VALUES) +
             (double)SPIKE_RING_VALUES * 0.5) /
            (double)SPIKE_RADIAL_VALUES;

        ring->radius =
            (double)inner_radius +
            radial_position *
            (double)(outer_radius - inner_radius);

        uint8_t profile[SPIKE_ANGLE_SAMPLES] = {0};

        build_angular_profile(
            resampled,
            ring_index,
            profile
        );

        scan_ring(ring, profile);

        result->total_detections += ring->count;
    }

    free(resampled);

    result->valid = (result->total_detections > 0);

    return result->valid;
}
