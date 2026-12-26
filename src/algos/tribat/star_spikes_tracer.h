
#ifndef STAR_SPIKES_TRACER_H
#define STAR_SPIKES_TRACER_H

#include "star_spikes_detector.h"
#include <cairo.h>

#define STAR_SPIKES_RAY_COUNT 9
#define STAR_SPIKES_LINE_POINTS STAR_SPIKES_RING_COUNT

typedef struct {
    double x;
    double y;
    double width;
    double confidence;
    guint ring_index;
    gboolean detected;
    gboolean valid;
} StarSpikePoint;

typedef struct {
    StarSpikePoint point;
    double angle;
    double width;
    double confidence;
    guint ring_index;
    gboolean detected;
    gboolean valid;
} StarSpikeMeasurement;

typedef struct {
    StarSpikeMeasurement measurements[STAR_SPIKES_RING_COUNT];
    double angle;
    guint detected_points;
    guint valid_points;
    gboolean valid;
} StarSpikeRay;

typedef struct {
    StarSpikePoint points[STAR_SPIKES_LINE_POINTS];

    double center_x;
    double center_y;

    double direction_x;
    double direction_y;

    double angle;
    double residual;

    guint detected_points;
    guint valid_points;
    guint rejected_points;

    gboolean valid;
} StarSpikeLine;

typedef struct _StarSpikesTracerResult {
    StarSpikeRay rays[STAR_SPIKES_RAY_COUNT];
    StarSpikeLine lines[STAR_SPIKES_RAY_COUNT];

    double center_x;
    double center_y;

    double orientation;

    guint valid_lines;

    gboolean valid;
} StarSpikesTracerResult;

gboolean star_spikes_tracer_run(
    const StarSpikesDetectorResult *detections,
    double sector_half_angle,
    StarSpikesTracerResult *result
);

void star_spikes_tracer_draw(
    const StarSpikesTracerResult *result,
    cairo_t *cr,
    double offset_x,
    double offset_y,
    double line_width
);

#endif
