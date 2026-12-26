
#include "star_spikes_tracer.h"

#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <float.h>

#define SPIKE_PI 3.14159265358979323846

#define SPIKE_MIN_RING_SUPPORT 3
#define SPIKE_MIN_LINE_POINTS 3

#define SPIKE_MAX_CANDIDATES \
    (STAR_SPIKES_RING_COUNT * STAR_SPIKES_MAX_DETECTIONS)

#define SPIKE_MAD_FACTOR 3.0
#define SPIKE_OUTLIER_MIN 1.5

/* =========================================================
 * STRUCTURES INTERNES
 * ========================================================= */

typedef struct {
    double angle;
    guint support;
    double total_width;
} SpikeCandidate;

/* =========================================================
 * OUTILS ANGULAIRES
 * ========================================================= */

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

/*
 * Distance entre deux orientations de droite.
 * Une orientation de droite est définie modulo 180°.
 */

static double angle_distance_180(double a, double b)
{
    double difference = fabs(
        normalize_angle(a) - normalize_angle(b)
    );

    if (difference > 180.0)
        difference = 360.0 - difference;

    if (difference > 90.0)
        difference = 180.0 - difference;

    return difference;
}

/* =========================================================
 * RECHERCHE DE LA MEILLEURE DÉTECTION SUR UN ANNEAU
 *
 * Une seule détection est retenue par aigrette et par
 * anneau. La détection la plus proche angulairement
 * de la direction candidate est choisie.
 * ========================================================= */

static gint find_matching_detection(
    const StarSpikesRing *ring,
    gboolean *used,
    double reference_angle,
    double tolerance
)
{
    gint best_index = -1;
    double best_distance = INFINITY;

    for (guint i = 0; i < ring->count; i++) {

        if (used && used[i])
            continue;

        double distance = angle_distance_180(
            ring->detections[i].angle,
            reference_angle
        );

        if (distance > tolerance)
            continue;

        if (distance < best_distance) {
            best_distance = distance;
            best_index = (gint)i;
        }
    }

    return best_index;
}

/* =========================================================
 * ÉVALUATION D'UNE DIRECTION CANDIDATE
 *
 * Une candidate est confirmée si elle est détectée
 * sur au moins trois anneaux.
 * ========================================================= */

static gboolean evaluate_candidate(
    const StarSpikesDetectorResult *detections,
    double angle,
    double tolerance,
    SpikeCandidate *candidate
)
{
    guint support = 0;
    double total_width = 0.0;

    for (guint r = 0; r < STAR_SPIKES_RING_COUNT; r++) {

        const StarSpikesRing *ring =
            &detections->rings[r];

        gint index = find_matching_detection(
            ring,
            NULL,
            angle,
            tolerance
        );

        if (index < 0)
            continue;

        support++;
        total_width += ring->detections[index].width;
    }

    if (support < SPIKE_MIN_RING_SUPPORT)
        return FALSE;

    candidate->angle = normalize_angle(angle);
    candidate->support = support;
    candidate->total_width = total_width;

    return TRUE;
}

/* =========================================================
 * COMPARAISON DES CANDIDATES
 *
 * Priorité :
 * 1. Nombre d'anneaux sur lesquels la candidate existe.
 * 2. Somme des largeurs des segments détectés.
 * ========================================================= */

static int compare_candidates(
    const void *a,
    const void *b
)
{
    const SpikeCandidate *ca = a;
    const SpikeCandidate *cb = b;

    if (ca->support != cb->support)
        return ca->support > cb->support ? -1 : 1;

    if (ca->total_width > cb->total_width)
        return -1;

    if (ca->total_width < cb->total_width)
        return 1;

    return 0;
}

/* =========================================================
 * CONSTRUCTION DES NEUF DIRECTIONS
 *
 * Toutes les détections de tous les anneaux peuvent
 * servir de candidates.
 *
 * Une candidate est évaluée sur les six anneaux.
 *
 * Les candidates proches d'une candidate déjà retenue
 * sont considérées comme des doublons.
 * ========================================================= */

static guint select_candidates(
    const StarSpikesDetectorResult *detections,
    double tolerance,
    SpikeCandidate selected[STAR_SPIKES_RAY_COUNT]
)
{
    SpikeCandidate *candidates = calloc(
        SPIKE_MAX_CANDIDATES,
        sizeof(SpikeCandidate)
    );

    if (!candidates)
        return 0;

    guint candidate_count = 0;

    for (guint r = 0; r < STAR_SPIKES_RING_COUNT; r++) {

        const StarSpikesRing *ring =
            &detections->rings[r];

        for (guint d = 0; d < ring->count; d++) {

            if (candidate_count >= SPIKE_MAX_CANDIDATES)
                break;

            SpikeCandidate candidate;

            if (!evaluate_candidate(
                detections,
                ring->detections[d].angle,
                tolerance,
                &candidate
            )) {
                continue;
            }

            candidates[candidate_count++] = candidate;
        }
    }

    if (candidate_count == 0) {
        free(candidates);
        return 0;
    }

    qsort(
        candidates,
        candidate_count,
        sizeof(SpikeCandidate),
        compare_candidates
    );

    guint selected_count = 0;

    for (guint i = 0; i < candidate_count; i++) {

        gboolean duplicate = FALSE;

        for (guint j = 0; j < selected_count; j++) {

            if (angle_distance_180(
                candidates[i].angle,
                selected[j].angle
            ) <= tolerance) {

                duplicate = TRUE;
                break;
            }
        }

        if (duplicate)
            continue;

        selected[selected_count++] = candidates[i];

        if (selected_count >= STAR_SPIKES_RAY_COUNT)
            break;
    }

    free(candidates);

    /* Tri des candidates par angle croissant. */

    for (guint i = 0; i < selected_count; i++) {

        for (guint j = i + 1; j < selected_count; j++) {

            if (selected[j].angle < selected[i].angle) {

                SpikeCandidate temporary = selected[i];
                selected[i] = selected[j];
                selected[j] = temporary;
            }
        }
    }

    return selected_count;
}

/* =========================================================
 * CONSTRUCTION DES MESURES
 *
 * Chaque mesure contient un seul point :
 * le milieu du segment détecté sur l'anneau.
 *
 * Une détection ne peut être attribuée qu'à une seule
 * aigrette.
 * ========================================================= */

static void build_measurements(
    const StarSpikesDetectorResult *detections,
    const SpikeCandidate candidates[STAR_SPIKES_RAY_COUNT],
    guint candidate_count,
    double tolerance,
    StarSpikesTracerResult *result
)
{
    gboolean used[STAR_SPIKES_RING_COUNT]
                [STAR_SPIKES_MAX_DETECTIONS] = {{FALSE}};

    for (guint ray_index = 0;
         ray_index < candidate_count;
         ray_index++) {

        StarSpikeRay *ray = &result->rays[ray_index];

        ray->angle = candidates[ray_index].angle;

        for (guint ring_index = 0;
             ring_index < STAR_SPIKES_RING_COUNT;
             ring_index++) {

            const StarSpikesRing *ring =
                &detections->rings[ring_index];

            gint detection_index = find_matching_detection(
                ring,
                used[ring_index],
                ray->angle,
                tolerance
            );

            if (detection_index < 0)
                continue;

            used[ring_index][detection_index] = TRUE;

            const StarSpikesDetection *detection =
                &ring->detections[detection_index];

            StarSpikeMeasurement *measurement =
                &ray->measurements[ring_index];

            measurement->angle = detection->angle;
            measurement->width = detection->width;
            measurement->ring_index = ring_index;

            measurement->point.x = detection->x;
            measurement->point.y = detection->y;
            measurement->point.width = detection->width;
            measurement->point.confidence = 1.0;
            measurement->point.ring_index = ring_index;
            measurement->point.detected = TRUE;
            measurement->point.valid = TRUE;

            measurement->detected = TRUE;
            measurement->valid = TRUE;

            ray->detected_points++;
        }

        ray->valid_points = ray->detected_points;

        ray->valid =
            ray->detected_points >= SPIKE_MIN_RING_SUPPORT;
    }
}

/* =========================================================
 * OUTILS STATISTIQUES
 * ========================================================= */

static int compare_double(const void *a, const void *b)
{
    double da = *(const double *)a;
    double db = *(const double *)b;

    return (da > db) - (da < db);
}

static double median(double *values, guint count)
{
    if (count == 0)
        return 0.0;

    qsort(
        values,
        count,
        sizeof(double),
        compare_double
    );

    if (count % 2)
        return values[count / 2];

    return 0.5 * (
        values[count / 2 - 1] +
        values[count / 2]
    );
}

/* =========================================================
 * CALCUL DE LA CONFIANCE DES LARGEURS
 *
 * La médiane et le MAD mesurent la cohérence des largeurs
 * sur les anneaux.
 *
 * La confiance pondère l'ajustement.
 * ========================================================= */

static void calculate_width_confidence(
    StarSpikeRay *ray
)
{
    double widths[STAR_SPIKES_RING_COUNT];
    guint count = 0;

    for (guint i = 0; i < STAR_SPIKES_RING_COUNT; i++) {

        StarSpikeMeasurement *measurement =
            &ray->measurements[i];

        if (!measurement->detected)
            continue;

        widths[count++] = measurement->width;
    }

    if (count == 0)
        return;

    double width_copy[STAR_SPIKES_RING_COUNT];

    memcpy(
        width_copy,
        widths,
        count * sizeof(double)
    );

    double median_width = median(width_copy, count);

    double deviations[STAR_SPIKES_RING_COUNT];

    for (guint i = 0; i < count; i++) {
        deviations[i] =
            fabs(widths[i] - median_width);
    }

    double mad = median(deviations, count);

    double robust_sigma = fmax(
        1.4826 * mad,
        DBL_EPSILON * fmax(1.0, median_width)
    );

    for (guint i = 0; i < STAR_SPIKES_RING_COUNT; i++) {

        StarSpikeMeasurement *measurement =
            &ray->measurements[i];

        if (!measurement->detected)
            continue;

        double deviation =
            fabs(measurement->width - median_width);

        double ratio = deviation / robust_sigma;

        measurement->confidence =
            1.0 / (1.0 + ratio * ratio);

        measurement->point.confidence =
            measurement->confidence;
    }
}

/* =========================================================
 * DISTANCE ORTHOGONALE À UNE DROITE
 * ========================================================= */

static double line_distance(
    const StarSpikePoint *point,
    double center_x,
    double center_y,
    double direction_x,
    double direction_y
)
{
    double dx = point->x - center_x;
    double dy = point->y - center_y;

    return fabs(
        dx * direction_y -
        dy * direction_x
    );
}

/* =========================================================
 * AJUSTEMENT TLS PONDÉRÉ
 *
 * Le barycentre n'est pas contraint au centre du ROI.
 * Chaque aigrette possède son propre ajustement.
 * ========================================================= */

static gboolean fit_tls(
    const StarSpikePoint *points,
    guint count,
    double *center_x,
    double *center_y,
    double *direction_x,
    double *direction_y
)
{
    double mean_x = 0.0;
    double mean_y = 0.0;
    double total_weight = 0.0;

    for (guint i = 0; i < count; i++) {

        if (!points[i].valid)
            continue;

        double weight = points[i].confidence;

        if (weight <= 0.0)
            continue;

        mean_x += points[i].x * weight;
        mean_y += points[i].y * weight;

        total_weight += weight;
    }

    if (total_weight <= 0.0)
        return FALSE;

    mean_x /= total_weight;
    mean_y /= total_weight;

    double sxx = 0.0;
    double syy = 0.0;
    double sxy = 0.0;

    for (guint i = 0; i < count; i++) {

        if (!points[i].valid)
            continue;

        double weight = points[i].confidence;

        if (weight <= 0.0)
            continue;

        double dx = points[i].x - mean_x;
        double dy = points[i].y - mean_y;

        sxx += weight * dx * dx;
        syy += weight * dy * dy;
        sxy += weight * dx * dy;
    }

    if (sxx + syy < 1e-12)
        return FALSE;

    double angle = 0.5 * atan2(
        2.0 * sxy,
        sxx - syy
    );

    *center_x = mean_x;
    *center_y = mean_y;

    *direction_x = cos(angle);
    *direction_y = sin(angle);

    return TRUE;
}

/* =========================================================
 * AJUSTEMENT ROBUSTE D'UNE AIGRETTE
 *
 * Six points maximum : un par anneau.
 *
 * Étapes :
 * 1. Collecte des points détectés.
 * 2. TLS pondéré initial.
 * 3. Calcul des distances orthogonales.
 * 4. Rejet robuste par médiane + MAD.
 * 5. TLS pondéré final.
 * 6. Calcul du résidu RMS.
 * ========================================================= */

static gboolean fit_ray(
    StarSpikeRay *ray,
    StarSpikeLine *line
)
{
    memset(line, 0, sizeof(*line));

    if (!ray || !ray->valid)
        return FALSE;

    guint count = 0;

    for (guint i = 0; i < STAR_SPIKES_RING_COUNT; i++) {

        StarSpikeMeasurement *measurement =
            &ray->measurements[i];

        if (!measurement->detected ||
            !measurement->valid)
            continue;

        line->points[count++] = measurement->point;
    }

    line->detected_points = count;

    if (count < SPIKE_MIN_LINE_POINTS)
        return FALSE;

    double center_x;
    double center_y;
    double direction_x;
    double direction_y;

    /* Première régression. */

    if (!fit_tls(
        line->points,
        count,
        &center_x,
        &center_y,
        &direction_x,
        &direction_y
    )) {
        return FALSE;
    }

    /* Calcul des résidus. */

    double residuals[STAR_SPIKES_LINE_POINTS];
    double residual_copy[STAR_SPIKES_LINE_POINTS];

    for (guint i = 0; i < count; i++) {

        residuals[i] = line_distance(
            &line->points[i],
            center_x,
            center_y,
            direction_x,
            direction_y
        );

        residual_copy[i] = residuals[i];
    }

    double median_residual = median(
        residual_copy,
        count
    );

    double deviations[STAR_SPIKES_LINE_POINTS];

    for (guint i = 0; i < count; i++) {
        deviations[i] =
            fabs(residuals[i] - median_residual);
    }

    double mad = median(deviations, count);

    double rejection_limit = fmax(
        SPIKE_OUTLIER_MIN,
        median_residual +
        SPIKE_MAD_FACTOR * 1.4826 * mad
    );

    /* Classification des points. */

    guint inlier_count = 0;
    guint rejected_count = 0;

    for (guint i = 0; i < count; i++) {

        gboolean accepted =
            residuals[i] <= rejection_limit;

        line->points[i].valid = accepted;

        if (accepted)
            inlier_count++;
        else
            rejected_count++;
    }

    line->valid_points = inlier_count;
    line->rejected_points = rejected_count;

    if (inlier_count < SPIKE_MIN_LINE_POINTS)
        return FALSE;

    /* Régression finale. */

    if (!fit_tls(
        line->points,
        count,
        &center_x,
        &center_y,
        &direction_x,
        &direction_y
    )) {
        return FALSE;
    }

    line->center_x = center_x;
    line->center_y = center_y;

    line->direction_x = direction_x;
    line->direction_y = direction_y;

    line->angle = normalize_angle(
        rad_to_deg(atan2(direction_y, direction_x))
    );

    if (line->angle >= 180.0)
        line->angle -= 180.0;

    /* Résidu RMS pondéré. */

    double residual_sum = 0.0;
    double total_weight = 0.0;

    for (guint i = 0; i < count; i++) {

        const StarSpikePoint *point = &line->points[i];

        if (!point->valid)
            continue;

        double weight = point->confidence;

        if (weight <= 0.0)
            continue;

        double distance = line_distance(
            point,
            center_x,
            center_y,
            direction_x,
            direction_y
        );

        residual_sum += weight * distance * distance;
        total_weight += weight;
    }

    if (total_weight <= 0.0)
        return FALSE;

    line->residual = sqrt(
        residual_sum / total_weight
    );

    line->valid = TRUE;

    return TRUE;
}

/* =========================================================
 * FONCTION PUBLIQUE
 * ========================================================= */

gboolean star_spikes_tracer_run(
    const StarSpikesDetectorResult *detections,
    double sector_half_angle,
    StarSpikesTracerResult *result
)
{
    if (!detections || !result)
        return FALSE;

    memset(result, 0, sizeof(*result));

    if (!detections->valid)
        return FALSE;

    if (!isfinite(sector_half_angle) ||
        sector_half_angle <= 0.0 ||
        sector_half_angle >= 30.0)
        return FALSE;

    result->center_x = detections->center_x;
    result->center_y = detections->center_y;

    /* 1. Recherche des neuf candidates. */

    SpikeCandidate candidates[STAR_SPIKES_RAY_COUNT] = {0};

    guint candidate_count = select_candidates(
        detections,
        sector_half_angle,
        candidates
    );

    if (candidate_count == 0)
        return FALSE;

    /* 2. Association des mesures. */

    build_measurements(
        detections,
        candidates,
        candidate_count,
        sector_half_angle,
        result
    );

    /* 3. Calcul des confiances de largeur. */

    for (guint i = 0; i < candidate_count; i++) {

        StarSpikeRay *ray = &result->rays[i];

        calculate_width_confidence(ray);

        ray->valid_points = 0;

        for (guint j = 0; j < STAR_SPIKES_RING_COUNT; j++) {

            StarSpikeMeasurement *measurement =
                &ray->measurements[j];

            if (!measurement->detected)
                continue;

            measurement->valid = TRUE;
            measurement->point.valid = TRUE;

            ray->valid_points++;
        }

        ray->valid =
            ray->valid_points >= SPIKE_MIN_RING_SUPPORT;
    }

    /* 4. Ajustement indépendant des droites. */

    for (guint i = 0; i < candidate_count; i++) {

        if (!fit_ray(
            &result->rays[i],
            &result->lines[i]
        )) {
            continue;
        }

        result->valid_lines++;
    }

    /* Orientation de référence conservée pour compatibilité. */

    result->orientation = result->rays[0].angle;

    /*
     * Le résultat global est complet uniquement lorsque
     * les neuf droites sont exploitables.
     *
     * La fonction retourne TRUE dès qu'au moins une droite
     * est exploitable : l'affichage partiel reste possible.
     */

    result->valid =
        result->valid_lines == STAR_SPIKES_RAY_COUNT;

    return result->valid_lines > 0;
}

/* =========================================================
 * AFFICHAGE
 *
 * Chaque aigrette possède sa propre droite.
 * Les points rejetés sont affichés en orange.
 *
 * L'affichage ne dépend pas de la validité globale :
 * chaque droite valide est dessinée individuellement.
 * ========================================================= */

void star_spikes_tracer_draw(
    const StarSpikesTracerResult *result,
    cairo_t *cr,
    double offset_x,
    double offset_y,
    double line_width
)
{
    if (!result || !cr)
        return;

    static const double colors[STAR_SPIKES_RAY_COUNT][3] = {
        {1.0, 0.2, 0.2},
        {0.2, 0.85, 0.2},
        {0.2, 0.5, 1.0},
        {1.0, 0.65, 0.1},
        {0.8, 0.3, 0.9},
        {0.1, 0.8, 0.8},
        {0.9, 0.9, 0.2},
        {0.95, 0.4, 0.65},
        {0.65, 0.75, 1.0}
    };

    cairo_save(cr);

    cairo_set_line_width(cr, line_width);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);

    for (guint g = 0; g < STAR_SPIKES_RAY_COUNT; g++) {

        const StarSpikeLine *line = &result->lines[g];

        if (!line->valid)
            continue;

        double min_projection = INFINITY;
        double max_projection = -INFINITY;

        /* Recherche des projections extrêmes. */

        for (guint i = 0; i < line->detected_points; i++) {

            const StarSpikePoint *point = &line->points[i];

            if (!point->valid)
                continue;

            double projection =
                (point->x - line->center_x) * line->direction_x +
                (point->y - line->center_y) * line->direction_y;

            min_projection = fmin(min_projection, projection);
            max_projection = fmax(max_projection, projection);
        }

        if (!isfinite(min_projection) ||
            !isfinite(max_projection))
            continue;

        cairo_set_source_rgb(
            cr,
            colors[g][0],
            colors[g][1],
            colors[g][2]
        );

        /* Dessin de la droite ajustée. */

        double x1 =
            line->center_x +
            min_projection * line->direction_x +
            offset_x;

        double y1 =
            line->center_y +
            min_projection * line->direction_y +
            offset_y;

        double x2 =
            line->center_x +
            max_projection * line->direction_x +
            offset_x;

        double y2 =
            line->center_y +
            max_projection * line->direction_y +
            offset_y;

        cairo_move_to(cr, x1, y1);
        cairo_line_to(cr, x2, y2);
        cairo_stroke(cr);

        /* Affichage des points détectés. */

        for (guint i = 0; i < line->detected_points; i++) {

            const StarSpikePoint *point = &line->points[i];

            if (!point->detected)
                continue;

            if (point->valid) {

                cairo_set_source_rgb(
                    cr,
                    colors[g][0],
                    colors[g][1],
                    colors[g][2]
                );

            } else {

                cairo_set_source_rgb(
                    cr,
                    1.0,
                    0.55,
                    0.0
                );
            }

            cairo_arc(
                cr,
                point->x + offset_x,
                point->y + offset_y,
                line_width * 2.0,
                0.0,
                2.0 * SPIKE_PI
            );

            cairo_fill(cr);
        }
    }

    cairo_restore(cr);
}
