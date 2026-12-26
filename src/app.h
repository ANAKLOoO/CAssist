#ifndef APP_H
#define APP_H

#include <gtk/gtk.h>
#include <stdint.h>

/* =========================================================
 * Modes de collimation
 * ========================================================= */

typedef enum {
    COLLIMATION_MODE_TRIBATHINOV,
    COLLIMATION_MODE_DEFOCUS
} CollimationMode;

/* =========================================================
 * Structure du ROI traité
 * ========================================================= */

typedef struct {
    guint size;
    guint bin_size;
    uint16_t *pixels;
} StarROI;

/* =========================================================
 * Structure principale de l'application
 * ========================================================= */

typedef struct {
    /* Fenêtre principale */

    GtkWidget *window;
    GtkWidget *notebook;
    GtkWidget *statusbar;
    GtkWidget *btn_night;

    guint status_ctx;
    GtkCssProvider *css;

    /* Paramètres du télescope */

    GtkWidget *combo_type;
    GtkWidget *spin_aperture;
    GtkWidget *spin_focal;
    GtkWidget *lbl_ratio;
    GtkWidget *lbl_hint;

    /* Paramètres de la caméra */

    GtkWidget *combo_camera;
    GtkWidget *spin_exposure;
    GtkWidget *spin_gain;
    GtkWidget *combo_binning;

    /* Collimation : mesures */

    GtkWidget *lbl_error;
    GtkWidget *lbl_direction;
    GtkWidget *lbl_focus;

    /* Prévisualisation de l'image */

    GtkWidget *collimation_preview;
    GtkWidget *btn_load_image;

    GdkPixbuf *collimation_image;

    /* Navigation dans l'image */

    double image_zoom;
    double image_pan_x;
    double image_pan_y;

    gboolean image_dragging;
    double drag_last_x;
    double drag_last_y;

    /* Sélection de l'étoile */

    gboolean star_roi_visible;

    guint star_roi_size;
    guint star_roi_actual_size;

    double star_roi_x;
    double star_roi_y;

    GtkWidget *spin_roi_size;

    /* =====================================================
     * Configuration de la méthode de collimation
     * ===================================================== */

    CollimationMode collimation_mode;

    /* Diamètre intérieur du ROI annulaire, en pixels */

    guint star_roi_inner_size;

    /* Contrôles de l'interface */

    GtkWidget *combo_collimation_mode;
    GtkWidget *spin_roi_inner_size;
    GtkWidget *row_roi_inner;

} App;

/* =========================================================
 * Fonctions communes
 * ========================================================= */

void set_status(App *a, const char *msg);

GtkWidget *make_frame(const char *title, GtkWidget *content);
GtkWidget *make_grid(void);
void add_row(GtkWidget *grid, int row, const char *label, GtkWidget *widget);
GtkWidget *make_readout(const char *text);
GtkWidget *make_preview(const char *message);

/* =========================================================
 * Thème
 * ========================================================= */

void theme_init(App *a);
void theme_set_night(App *a, gboolean night);

/* =========================================================
 * Construction des onglets
 * ========================================================= */

GtkWidget *build_page_telescope(App *a);
GtkWidget *build_page_camera(App *a);
GtkWidget *build_page_collimation(App *a);

/* =========================================================
 * Sélection et affichage du ROI
 * ========================================================= */

gboolean star_select_finder_select(
    App *a,
    GtkWidget *widget,
    double screen_x,
    double screen_y
);

void star_select_finder_set_roi_size(App *a, guint size);

void star_select_finder_draw(
    App *a,
    cairo_t *cr,
    double scale
);

/* =========================================================
 * Extraction et traitement du ROI
 * ========================================================= */

gboolean star_select_finder_extract(
    App *a,
    StarROI *roi,
    guint bin_size,
    uint16_t *threshold_out
);

gboolean star_select_finder_export_bmp(const StarROI *roi);

void star_select_finder_free_roi(StarROI *roi);

#endif
