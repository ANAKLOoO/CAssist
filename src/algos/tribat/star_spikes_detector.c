
#include "star_spikes_detector.h"

#include <math.h>
#include <string.h>
#include <stdint.h>

#define SPIKE_PI 3.14159265358979323846
#define SPIKE_ANGLE_STEP 0.5
#define SPIKE_MIN_RUN 2
#define SPIKE_RADIAL_HALF_WIDTH 2

/* =========================================================
 * OUTILS ANGULAIRES
 * ========================================================= */

static double deg_to_rad(double angle)
{
    return angle * SPIKE_PI / 180.0;
}

static double rad_to_deg(double angle)
{
    return angle * 180.0 / SPIKE_PI;
}

static double normalize_angle(double angle)
{
    while (angle < 0.0)
        angle += 360.0;

    while (angle >= 360.0)
        angle -= 360.0;

    return angle;
}

/* =========================================================
 * ACCÈS AUX PIXELS
 * ========================================================= */

static gboolean is_white(
    const StarROI *roi,
    int x,
    int y
)
{
    if (!roi || !roi->pixels)
        return FALSE;

    if (x < 0 || y < 0)
        return FALSE;

    if (x >= (int)roi->size ||
        y >= (int)roi->size)
        return FALSE;

    return roi->pixels[(gsize)y * roi->size + x] != 0;
}

/* =========================================================
 * VALIDATION D'UN PIXEL CENTRAL
 *
 * Le pixel central pilote le parcours.
 *
 * Les quatre pixels radiaux servent uniquement
 * à vérifier sa validité.
 *
 * Condition :
 * - pixel central blanc ;
 * - au moins deux voisins radiaux blancs.
 *
 * Les voisins ne sont jamais comptabilisés
 * dans la largeur de l'aigrette.
 * ========================================================= */

static gboolean validate_central_pixel(
    const StarROI *roi,
    double center_x,
    double center_y,
    double radius,
    double angle
)
{
    double cosine = cos(angle);
    double sine = sin(angle);

    int x = (int)lround(
        center_x + radius * cosine
    );

    int y = (int)lround(
        center_y - radius * sine
    );

    if (!is_white(roi, x, y))
        return FALSE;

    guint valid_neighbors = 0;

    for (int offset = -SPIKE_RADIAL_HALF_WIDTH;
         offset <= SPIKE_RADIAL_HALF_WIDTH;
         offset++) {

        if (offset == 0)
            continue;

        int nx = (int)lround(
            center_x + (radius + offset) * cosine
        );

        int ny = (int)lround(
            center_y - (radius + offset) * sine
        );

        if (is_white(roi, nx, ny))
            valid_neighbors++;
    }

    return valid_neighbors >= 2;
}

/* =========================================================
 * PAS ANGULAIRE
 *
 * Le déplacement entre deux échantillons est limité
 * à environ un demi-pixel sur la circonférence.
 * ========================================================= */

static double get_angular_step(double radius)
{
    if (radius <= 0.0)
        return deg_to_rad(SPIKE_ANGLE_STEP);

    double step = fmin(
        deg_to_rad(SPIKE_ANGLE_STEP),
        0.5 / radius
    );

    return fmax(step, 0.0001);
}

/* =========================================================
 * CONSTRUCTION D'UN SEGMENT LUMINEUX
 * ========================================================= */

static gboolean make_run(
    double center_x,
    double center_y,
    double radius,
    double first_angle,
    double angular_step,
    guint run_length,
    StarSpikesDetection *detection
)
{
    if (!detection || run_length < SPIKE_MIN_RUN)
        return FALSE;

    double middle_angle =
        first_angle +
        ((double)run_length - 1.0) * angular_step / 2.0;

    detection->angle = normalize_angle(
        rad_to_deg(middle_angle)
    );

    detection->x =
        center_x + radius * cos(middle_angle);

    detection->y =
        center_y - radius * sin(middle_angle);

    /* Largeur exprimée en pixels centraux. */
    detection->width =
        (double)run_length * radius * angular_step;

    return TRUE;
}

/* =========================================================
 * ENREGISTREMENT D'UN SEGMENT DANS UN ANNEAU
 * ========================================================= */

static void store_run(
    StarSpikesRing *ring,
    double center_x,
    double center_y,
    double first_angle,
    double angular_step,
    guint run_length
)
{
    if (!ring)
        return;

    if (ring->count >= STAR_SPIKES_MAX_DETECTIONS)
        return;

    StarSpikesDetection detection;

    if (!make_run(
        center_x,
        center_y,
        ring->radius,
        first_angle,
        angular_step,
        run_length,
        &detection
    )) {
        return;
    }

    ring->detections[ring->count++] = detection;
}

/* =========================================================
 * RECHERCHE DES SEGMENTS SUR UN ANNEAU
 *
 * Le parcours couvre un demi-tour.
 * Chaque segment lumineux consécutif constitue
 * une détection potentielle.
 *
 * Aucun segment opposé n'est recherché.
 * ========================================================= */

static void scan_ring(
    const StarROI *roi,
    double center_x,
    double center_y,
    double radius,
    StarSpikesRing *ring
)
{
    memset(ring, 0, sizeof(*ring));

    ring->radius = radius;

    if (!roi || !roi->pixels || radius <= 2.0)
        return;

    double angular_step = get_angular_step(radius);
    double half_turn = SPIKE_PI;

    guint sample_count =
        (guint)ceil(half_turn / angular_step) + 1;

    guint run_start = 0;
    guint run_length = 0;

    for (guint i = 0; i < sample_count; i++) {

        double angle = fmin(
            i * angular_step,
            half_turn
        );

        gboolean valid = validate_central_pixel(
            roi,
            center_x,
            center_y,
            radius,
            angle
        );

        if (valid) {

            if (run_length == 0)
                run_start = i;

            run_length++;

        } else {

            if (run_length >= SPIKE_MIN_RUN) {

                store_run(
                    ring,
                    center_x,
                    center_y,
                    run_start * angular_step,
                    angular_step,
                    run_length
                );
            }

            run_length = 0;
        }
    }

    /* Dernier segment éventuel. */
    if (run_length >= SPIKE_MIN_RUN) {

        store_run(
            ring,
            center_x,
            center_y,
            run_start * angular_step,
            angular_step,
            run_length
        );
    }
}

/* =========================================================
 * FONCTION PUBLIQUE
 * ========================================================= */

gboolean star_spikes_detector_run(
    const StarROI *roi,
    guint inner_radius,
    guint outer_radius,
    StarSpikesDetectorResult *result
)
{
    if (!roi || !roi->pixels || !result)
        return FALSE;

    memset(result, 0, sizeof(*result));

    if (roi->size < 3)
        return FALSE;

    if (inner_radius >= outer_radius)
        return FALSE;

    if (outer_radius > roi->size / 2)
        return FALSE;

    double center_x = (roi->size - 1) / 2.0;
    double center_y = (roi->size - 1) / 2.0;

    result->center_x = center_x;
    result->center_y = center_y;

    /*
     * Construction des six anneaux.
     *
     * Les rayons sont répartis entre les limites
     * intérieure et extérieure.
     */

    for (guint i = 0; i < STAR_SPIKES_RING_COUNT; i++) {

        double fraction =
            (double)i / (double)(STAR_SPIKES_RING_COUNT - 1);

        double radius =
            inner_radius +
            fraction * (outer_radius - inner_radius);

        scan_ring(
            roi,
            center_x,
            center_y,
            radius,
            &result->rings[i]
        );

        result->total_detections +=
            result->rings[i].count;
    }

    result->valid = result->total_detections > 0;

    return result->valid;
}
