
#ifndef APP_H
#define APP_H

#include <gtk/gtk.h>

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

#endif
