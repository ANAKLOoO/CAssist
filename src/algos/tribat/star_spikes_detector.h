
#ifndef STAR_SPIKES_DETECTOR_H
#define STAR_SPIKES_DETECTOR_H

#include "../star_select.h"

#define STAR_SPIKES_RING_COUNT 6
#define STAR_SPIKES_MAX_DETECTIONS 256

typedef struct {
    double angle;
    double x;
    double y;
    double width;
} StarSpikesDetection;

typedef struct {
    StarSpikesDetection detections[STAR_SPIKES_MAX_DETECTIONS];
    guint count;
    double radius;
} StarSpikesRing;

typedef struct {
    StarSpikesRing rings[STAR_SPIKES_RING_COUNT];

    double center_x;
    double center_y;

    guint total_detections;

    gboolean valid;
} StarSpikesDetectorResult;

gboolean star_spikes_detector_run(
    const StarROI *roi,
    guint inner_radius,
    guint outer_radius,
    StarSpikesDetectorResult *result
);

#endif
