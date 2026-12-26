
#include "../app.h"
#include "../algos/star_select_finder.h"
#include "../algos/star_select.h"
#include "../algos/tribat/star_spikes_detector.h"
#include "../algos/tribat/star_spikes_tracer.h"
#include <math.h>

/* =========================================================
 * PROTOTYPES INTERNES
 * ========================================================= */

static void on_export_roi_clicked(
    GtkButton *button,
    gpointer user_data
);

static void on_collimation_destroy(
    GtkWidget *widget,
    gpointer data
);

static void on_collimation_mode_changed(
    GtkComboBox *combo,
    gpointer data
);

static void update_defocus_inner_size(App *a);

static void update_star_spike_analysis(App *a);

/* =========================================================
 * Transformation image -> écran
 * ========================================================= */

static void get_image_transform(
    App *a,
    GtkWidget *widget,
    double *scale,
    double *offset_x,
    double *offset_y
)
{
    int viewport_width =
        gtk_widget_get_allocated_width(widget);

    int viewport_height =
        gtk_widget_get_allocated_height(widget);

    int image_width =
        gdk_pixbuf_get_width(a->collimation_image);

    int image_height =
        gdk_pixbuf_get_height(a->collimation_image);

    double fit_x = (double)viewport_width / image_width;
    double fit_y = (double)viewport_height / image_height;

    double fit_scale = MIN(fit_x, fit_y);

    *scale = fit_scale * a->image_zoom;

    *offset_x =
        (viewport_width - image_width * *scale) / 2.0
        + a->image_pan_x;

    *offset_y =
        (viewport_height - image_height * *scale) / 2.0
        + a->image_pan_y;
}

/* =========================================================
 * Synchronisation du diamètre intérieur en mode défocus
 * ========================================================= */

static void update_defocus_inner_size(App *a)
{
    if (!a)
        return;

    guint outer_size = a->star_roi_actual_size > 0
        ? a->star_roi_actual_size
        : a->star_roi_size;

    a->star_roi_inner_size =
        (guint)lround(outer_size * 0.8);

    if (a->spin_roi_inner_size) {
        gtk_spin_button_set_value(
            GTK_SPIN_BUTTON(a->spin_roi_inner_size),
            a->star_roi_inner_size
        );
    }

    if (a->collimation_preview)
        gtk_widget_queue_draw(a->collimation_preview);
}

/* =========================================================
 * Analyse automatique des aigrettes Tri-Bahtinov
 * ========================================================= */


static void update_star_spike_analysis(App *a)
{
    if (!a)
        return;

    g_clear_pointer(&a->star_spike_result, g_free);

    if (a->collimation_preview)
        gtk_widget_queue_draw(a->collimation_preview);

    if (a->collimation_mode != COLLIMATION_MODE_TRIBATHINOV)
        return;

    if (!a->collimation_image || !a->star_roi_visible)
        return;

    if (a->star_roi_actual_size == 0)
        return;

    /* Extraction du ROI binarisé. */

    StarROI roi = {0};
    uint16_t threshold = 0;

    if (!star_select_finder_extract(
        a,
        &roi,
        1,
        &threshold
    )) {
        set_status(a, "Impossible d'extraire le ROI.");
        return;
    }

    (void)threshold;

    if (!roi.pixels || roi.size == 0) {
        star_select_finder_free_roi(&roi);
        set_status(a, "ROI vide ou invalide.");
        return;
    }

    /* Détermination des rayons d'analyse. */

    guint inner_radius = a->star_roi_inner_size / 2;
    guint outer_radius = roi.size / 2;

    if (inner_radius >= outer_radius) {
        star_select_finder_free_roi(&roi);
        set_status(a, "Rayon intérieur invalide.");
        return;
    }

    /* Étape 1 : détection des segments lumineux. */

    StarSpikesDetectorResult detections = {0};

    gboolean detection_success = star_spikes_detector_run(
        &roi,
        inner_radius,
        outer_radius,
        &detections
    );

    if (!detection_success) {
        star_select_finder_free_roi(&roi);
        set_status(a, "Aucun segment lumineux détecté.");
        return;
    }

    /* Étape 2 : reconstruction et ajustement des neuf aigrettes. */

    StarSpikesTracerResult *result = g_new0(
        StarSpikesTracerResult,
        1
    );

    gboolean tracing_success = star_spikes_tracer_run(
        &detections,
        20.0,
        result
    );

    star_select_finder_free_roi(&roi);

    if (!tracing_success) {
        g_free(result);
        set_status(a, "Détection des aigrettes insuffisante.");
        return;
    }

    /* Conservation du résultat. */

    a->star_spike_result = result;

    gchar *message = g_strdup_printf(
        "Analyse terminée : %u/9 aigrettes ajustées.",
        result->valid_lines
    );

    set_status(a, message);
    g_free(message);

    if (a->collimation_preview)
        gtk_widget_queue_draw(a->collimation_preview);
}


/* =========================================================
 * Zoom
 * ========================================================= */

static void zoom_preview(App *a, double factor)
{
    if (!a->collimation_image || !a->collimation_preview)
        return;

    GtkWidget *widget = a->collimation_preview;

    double old_scale;
    double old_offset_x;
    double old_offset_y;

    get_image_transform(
        a,
        widget,
        &old_scale,
        &old_offset_x,
        &old_offset_y
    );

    if (old_scale <= 0.0)
        return;

    double center_x =
        gtk_widget_get_allocated_width(widget) / 2.0;

    double center_y =
        gtk_widget_get_allocated_height(widget) / 2.0;

    double image_x = (center_x - old_offset_x) / old_scale;
    double image_y = (center_y - old_offset_y) / old_scale;

    a->image_zoom = CLAMP(
        a->image_zoom * factor,
        0.2,
        20.0
    );

    double new_scale;
    double new_offset_x;
    double new_offset_y;

    get_image_transform(
        a,
        widget,
        &new_scale,
        &new_offset_x,
        &new_offset_y
    );

    int image_width =
        gdk_pixbuf_get_width(a->collimation_image);

    int image_height =
        gdk_pixbuf_get_height(a->collimation_image);

    int viewport_width =
        gtk_widget_get_allocated_width(widget);

    int viewport_height =
        gtk_widget_get_allocated_height(widget);

    a->image_pan_x =
        center_x - image_x * new_scale
        - (viewport_width - image_width * new_scale) / 2.0;

    a->image_pan_y =
        center_y - image_y * new_scale
        - (viewport_height - image_height * new_scale) / 2.0;

    gtk_widget_queue_draw(widget);
}

static void on_zoom_in_clicked(
    GtkButton *button,
    gpointer data
)
{
    (void)button;
    zoom_preview(data, 1.25);
}

static void on_zoom_out_clicked(
    GtkButton *button,
    gpointer data
)
{
    (void)button;
    zoom_preview(data, 1.0 / 1.25);
}

static void on_zoom_fit_clicked(
    GtkButton *button,
    gpointer data
)
{
    (void)button;

    App *a = data;

    if (!a->collimation_preview)
        return;

    a->image_zoom = 1.0;
    a->image_pan_x = 0.0;
    a->image_pan_y = 0.0;

    gtk_widget_queue_draw(a->collimation_preview);
}

/* =========================================================
 * Affichage de l'image
 * ========================================================= */

static gboolean on_preview_draw(
    GtkWidget *widget,
    cairo_t *cr,
    gpointer data
)
{
    App *a = data;

    int width = gtk_widget_get_allocated_width(widget);
    int height = gtk_widget_get_allocated_height(widget);

    cairo_set_source_rgb(cr, 0.035, 0.035, 0.035);
    cairo_paint(cr);

    if (!a->collimation_image) {

        const char *message = "Aucune image chargée";

        cairo_set_source_rgb(cr, 0.7, 0.7, 0.7);

        cairo_select_font_face(
            cr,
            "Sans",
            CAIRO_FONT_SLANT_NORMAL,
            CAIRO_FONT_WEIGHT_NORMAL
        );

        cairo_set_font_size(cr, 14);

        cairo_text_extents_t extents;
        cairo_text_extents(cr, message, &extents);

        cairo_move_to(
            cr,
            (width - extents.width) / 2.0 - extents.x_bearing,
            (height - extents.height) / 2.0 - extents.y_bearing
        );

        cairo_show_text(cr, message);

        return FALSE;
    }

    double scale;
    double offset_x;
    double offset_y;

    get_image_transform(
        a,
        widget,
        &scale,
        &offset_x,
        &offset_y
    );

    cairo_save(cr);

    cairo_translate(cr, offset_x, offset_y);
    cairo_scale(cr, scale, scale);

    gdk_cairo_set_source_pixbuf(
        cr,
        a->collimation_image,
        0,
        0
    );

    cairo_paint(cr);

    /* Affichage du ROI extérieur. */

    star_select_finder_draw(a, cr, scale);

    /* Cercle intérieur du ROI. */

    if (a->star_roi_visible &&
        a->star_roi_actual_size > 0 &&
        a->star_roi_inner_size > 0) {

        double outer_radius =
            a->star_roi_actual_size / 2.0;

        double inner_radius =
            MIN(
                a->star_roi_inner_size / 2.0,
                outer_radius
            );

        cairo_save(cr);

        cairo_set_source_rgb(cr, 1.0, 0.65, 0.2);
        cairo_set_line_width(cr, 2.0 / scale);

        cairo_arc(
            cr,
            a->star_roi_x + outer_radius,
            a->star_roi_y + outer_radius,
            inner_radius,
            0.0,
            2.0 * G_PI
        );

        cairo_stroke(cr);

        cairo_restore(cr);
    }

    /* Affichage des trois droites détectées. */

    if (a->collimation_mode == COLLIMATION_MODE_TRIBATHINOV &&
        a->star_spike_result != NULL) {

            star_spikes_tracer_draw(
                a->star_spike_result,
                cr,
                a->star_roi_x,
                a->star_roi_y,
                2.0 / scale
            );
    }

    cairo_restore(cr);

    return FALSE;
}

/* =========================================================
 * Zoom avec Ctrl + molette
 * ========================================================= */

static gboolean on_preview_scroll(
    GtkWidget *widget,
    GdkEventScroll *event,
    gpointer data
)
{
    App *a = data;

    if (!a->collimation_image)
        return FALSE;

    if (!(event->state & GDK_CONTROL_MASK))
        return FALSE;

    double mouse_x;
    double mouse_y;

    if (!gdk_event_get_coords(
        (GdkEvent *)event,
        &mouse_x,
        &mouse_y
    )) {
        return FALSE;
    }

    double delta_y = 0.0;
    double delta_x = 0.0;

    if (event->direction == GDK_SCROLL_UP) {
        delta_y = -1.0;
    } else if (event->direction == GDK_SCROLL_DOWN) {
        delta_y = 1.0;
    } else if (event->direction == GDK_SCROLL_SMOOTH) {

        gdk_event_get_scroll_deltas(
            (GdkEvent *)event,
            &delta_x,
            &delta_y
        );
    }

    if (delta_y == 0.0)
        return TRUE;

    double old_scale;
    double old_offset_x;
    double old_offset_y;

    get_image_transform(
        a,
        widget,
        &old_scale,
        &old_offset_x,
        &old_offset_y
    );

    if (old_scale <= 0.0)
        return TRUE;

    double image_x = (mouse_x - old_offset_x) / old_scale;
    double image_y = (mouse_y - old_offset_y) / old_scale;

    double factor = pow(1.15, -delta_y);

    a->image_zoom = CLAMP(
        a->image_zoom * factor,
        0.2,
        20.0
    );

    double new_scale;
    double new_offset_x;
    double new_offset_y;

    get_image_transform(
        a,
        widget,
        &new_scale,
        &new_offset_x,
        &new_offset_y
    );

    int image_width =
        gdk_pixbuf_get_width(a->collimation_image);

    int image_height =
        gdk_pixbuf_get_height(a->collimation_image);

    int viewport_width =
        gtk_widget_get_allocated_width(widget);

    int viewport_height =
        gtk_widget_get_allocated_height(widget);

    a->image_pan_x =
        mouse_x - image_x * new_scale
        - (viewport_width - image_width * new_scale) / 2.0;

    a->image_pan_y =
        mouse_y - image_y * new_scale
        - (viewport_height - image_height * new_scale) / 2.0;

    gtk_widget_queue_draw(widget);

    return TRUE;
}

/* =========================================================
 * Déplacement de l'image
 * ========================================================= */

static gboolean on_preview_button_press(
    GtkWidget *widget,
    GdkEventButton *event,
    gpointer data
)
{
    App *a = data;

    if (event->button != GDK_BUTTON_PRIMARY)
        return FALSE;

    if (!a->collimation_image)
        return FALSE;

    /* Sélection du ROI et lancement de l'analyse. */

    if (star_select_finder_select(
        a,
        widget,
        event->x,
        event->y
    )) {
        update_star_spike_analysis(a);
    }

    a->image_dragging = TRUE;

    a->drag_last_x = event->x;
    a->drag_last_y = event->y;

    gtk_widget_grab_focus(widget);

    return TRUE;
}

static gboolean on_preview_motion(
    GtkWidget *widget,
    GdkEventMotion *event,
    gpointer data
)
{
    App *a = data;

    if (!a->image_dragging)
        return FALSE;

    double dx = event->x - a->drag_last_x;
    double dy = event->y - a->drag_last_y;

    a->image_pan_x += dx;
    a->image_pan_y += dy;

    a->drag_last_x = event->x;
    a->drag_last_y = event->y;

    gtk_widget_queue_draw(widget);

    return TRUE;
}

static gboolean on_preview_button_release(
    GtkWidget *widget,
    GdkEventButton *event,
    gpointer data
)
{
    (void)widget;

    App *a = data;

    if (event->button == GDK_BUTTON_PRIMARY)
        a->image_dragging = FALSE;

    return FALSE;
}

/* =========================================================
 * Chargement d'une image
 * ========================================================= */

static void on_load_image_clicked(
    GtkButton *button,
    gpointer data
)
{
    (void)button;

    App *a = data;

    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Choisir une image",
        GTK_WINDOW(a->window),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Annuler", GTK_RESPONSE_CANCEL,
        "_Ouvrir", GTK_RESPONSE_ACCEPT,
        NULL
    );

    GtkFileFilter *filter = gtk_file_filter_new();

    gtk_file_filter_set_name(filter, "Images");
    gtk_file_filter_add_pixbuf_formats(filter);

    gtk_file_chooser_add_filter(
        GTK_FILE_CHOOSER(dialog),
        filter
    );

    char *filename = NULL;

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        filename = gtk_file_chooser_get_filename(
            GTK_FILE_CHOOSER(dialog)
        );
    }

    gtk_widget_destroy(dialog);

    if (!filename)
        return;

    GError *error = NULL;

    GdkPixbuf *image = gdk_pixbuf_new_from_file(
        filename,
        &error
    );

    g_free(filename);

    if (!image) {

        set_status(
            a,
            error ? error->message : "Impossible de charger l'image."
        );

        if (error)
            g_error_free(error);

        return;
    }

    g_clear_object(&a->collimation_image);

    /* Suppression de l'ancien résultat d'analyse. */

    g_clear_pointer(&a->star_spike_result, g_free);

    a->collimation_image = image;
    a->star_roi_visible = FALSE;
    a->star_roi_actual_size = 0;

    a->image_zoom = 1.0;
    a->image_pan_x = 0.0;
    a->image_pan_y = 0.0;
    a->image_dragging = FALSE;

    if (a->collimation_mode == COLLIMATION_MODE_DEFOCUS)
        update_defocus_inner_size(a);

    int image_width = gdk_pixbuf_get_width(image);
    int image_height = gdk_pixbuf_get_height(image);

    char *message = g_strdup_printf(
        "Image chargée : %d × %d pixels.",
        image_width,
        image_height
    );

    set_status(a, message);

    g_free(message);

    if (a->collimation_preview)
        gtk_widget_queue_draw(a->collimation_preview);
}

/* =========================================================
 * Nettoyage
 * ========================================================= */

static void on_collimation_destroy(
    GtkWidget *widget,
    gpointer data
)
{
    (void)widget;

    App *a = data;

    if (!a)
        return;

    g_clear_object(&a->collimation_image);

    g_clear_pointer(&a->star_spike_result, g_free);

    a->collimation_preview = NULL;
    a->btn_load_image = NULL;
    a->spin_roi_size = NULL;
    a->spin_roi_inner_size = NULL;
    a->combo_collimation_mode = NULL;
    a->row_roi_inner = NULL;
}

/* =========================================================
 * Modification de la taille du ROI
 * ========================================================= */

static void on_roi_size_changed(
    GtkSpinButton *spin,
    gpointer data
)
{
    App *a = data;

    guint size =
        (guint)gtk_spin_button_get_value_as_int(spin);

    star_select_finder_set_roi_size(a, size);

    if (a->collimation_mode == COLLIMATION_MODE_DEFOCUS)
        update_defocus_inner_size(a);

    update_star_spike_analysis(a);
}

/* =========================================================
 * Modification du mode de collimation
 * ========================================================= */

static void on_collimation_mode_changed(
    GtkComboBox *combo,
    gpointer data
)
{
    App *a = data;

    if (!a || !a->row_roi_inner)
        return;

    a->collimation_mode =
        gtk_combo_box_get_active(combo) == COLLIMATION_MODE_DEFOCUS
        ? COLLIMATION_MODE_DEFOCUS
        : COLLIMATION_MODE_TRIBATHINOV;

    if (a->collimation_mode == COLLIMATION_MODE_DEFOCUS) {

        update_defocus_inner_size(a);
        gtk_widget_hide(a->row_roi_inner);

    } else {

        gtk_widget_show_all(a->row_roi_inner);
    }

    /* Relance l'analyse si le mode Tri-Bahtinov est sélectionné. */

    update_star_spike_analysis(a);
}

/* =========================================================
 * Modification du diamètre intérieur du ROI
 * ========================================================= */

static void on_roi_inner_size_changed(
    GtkSpinButton *spin,
    gpointer data
)
{
    App *a = data;

    if (a->collimation_mode == COLLIMATION_MODE_DEFOCUS)
        return;

    a->star_roi_inner_size =
        (guint)gtk_spin_button_get_value_as_int(spin);

    update_star_spike_analysis(a);

    if (a->collimation_preview)
        gtk_widget_queue_draw(a->collimation_preview);
}

/* =========================================================
 * Construction de l'onglet
 * ========================================================= */

GtkWidget *build_page_collimation(App *a)
{
    GtkWidget *page = gtk_box_new(
        GTK_ORIENTATION_HORIZONTAL,
        12
    );

    GtkWidget *left = gtk_box_new(
        GTK_ORIENTATION_VERTICAL,
        8
    );

    GtkWidget *right = gtk_box_new(
        GTK_ORIENTATION_VERTICAL,
        12
    );

    gtk_container_set_border_width(
        GTK_CONTAINER(page),
        12
    );

    gtk_widget_set_size_request(right, 280, -1);

    a->collimation_image = NULL;
    a->star_spike_result = NULL;

    a->image_zoom = 1.0;
    a->image_pan_x = 0.0;
    a->image_pan_y = 0.0;
    a->image_dragging = FALSE;

    a->star_roi_visible = FALSE;
    a->star_roi_size = 100;
    a->star_roi_actual_size = 0;
    a->star_roi_inner_size = 30;

    a->collimation_mode = COLLIMATION_MODE_TRIBATHINOV;

    a->star_roi_x = 0.0;
    a->star_roi_y = 0.0;

    a->row_roi_inner = NULL;

    /* -----------------------------------------------------
     * Bouton de chargement
     * ----------------------------------------------------- */

    a->btn_load_image = gtk_button_new_with_label(
        "Charger une image"
    );

    g_signal_connect(
        a->btn_load_image,
        "clicked",
        G_CALLBACK(on_load_image_clicked),
        a
    );

    gtk_box_pack_start(
        GTK_BOX(left),
        a->btn_load_image,
        FALSE,
        FALSE,
        0
    );

    /* -----------------------------------------------------
     * Bouton temporaire d'export du ROI
     * ----------------------------------------------------- */

    GtkWidget *btn_export_roi =
        gtk_button_new_with_label("Exporter le ROI");

    g_signal_connect(
        btn_export_roi,
        "clicked",
        G_CALLBACK(on_export_roi_clicked),
        a
    );

    gtk_box_pack_start(
        GTK_BOX(left),
        btn_export_roi,
        FALSE,
        FALSE,
        0
    );

    /* -----------------------------------------------------
     * Prévisualisation
     * ----------------------------------------------------- */

    GtkWidget *frame_preview = gtk_frame_new(NULL);
    GtkWidget *overlay = gtk_overlay_new();

    a->collimation_preview = gtk_drawing_area_new();

    gtk_widget_set_size_request(
        a->collimation_preview,
        480,
        360
    );

    gtk_widget_set_hexpand(a->collimation_preview, TRUE);
    gtk_widget_set_vexpand(a->collimation_preview, TRUE);

    gtk_widget_set_can_focus(a->collimation_preview, TRUE);

    gtk_widget_add_events(
        a->collimation_preview,
        GDK_SCROLL_MASK |
        GDK_BUTTON_PRESS_MASK |
        GDK_BUTTON_RELEASE_MASK |
        GDK_POINTER_MOTION_MASK
    );

    g_signal_connect(
        a->collimation_preview,
        "draw",
        G_CALLBACK(on_preview_draw),
        a
    );

    g_signal_connect(
        a->collimation_preview,
        "scroll-event",
        G_CALLBACK(on_preview_scroll),
        a
    );

    g_signal_connect(
        a->collimation_preview,
        "button-press-event",
        G_CALLBACK(on_preview_button_press),
        a
    );

    g_signal_connect(
        a->collimation_preview,
        "motion-notify-event",
        G_CALLBACK(on_preview_motion),
        a
    );

    g_signal_connect(
        a->collimation_preview,
        "button-release-event",
        G_CALLBACK(on_preview_button_release),
        a
    );

    gtk_container_add(
        GTK_CONTAINER(overlay),
        a->collimation_preview
    );

    /* -----------------------------------------------------
     * Commandes de zoom
     * ----------------------------------------------------- */

    GtkWidget *zoom_controls = gtk_box_new(
        GTK_ORIENTATION_HORIZONTAL,
        4
    );

    GtkWidget *btn_zoom_in = gtk_button_new_with_label("+");
    GtkWidget *btn_zoom_out = gtk_button_new_with_label("−");
    GtkWidget *btn_zoom_fit = gtk_button_new_with_label("Ajuster");

    gtk_widget_set_size_request(btn_zoom_in, 36, 34);
    gtk_widget_set_size_request(btn_zoom_out, 36, 34);
    gtk_widget_set_size_request(btn_zoom_fit, 75, 34);

    gtk_widget_set_tooltip_text(btn_zoom_in, "Zoomer");
    gtk_widget_set_tooltip_text(btn_zoom_out, "Dézoomer");

    gtk_widget_set_tooltip_text(
        btn_zoom_fit,
        "Ajuster l'image à la fenêtre"
    );

    g_signal_connect(
        btn_zoom_in,
        "clicked",
        G_CALLBACK(on_zoom_in_clicked),
        a
    );

    g_signal_connect(
        btn_zoom_out,
        "clicked",
        G_CALLBACK(on_zoom_out_clicked),
        a
    );

    g_signal_connect(
        btn_zoom_fit,
        "clicked",
        G_CALLBACK(on_zoom_fit_clicked),
        a
    );

    gtk_box_pack_start(
        GTK_BOX(zoom_controls),
        btn_zoom_in,
        FALSE,
        FALSE,
        0
    );

    gtk_box_pack_start(
        GTK_BOX(zoom_controls),
        btn_zoom_out,
        FALSE,
        FALSE,
        0
    );

    gtk_box_pack_start(
        GTK_BOX(zoom_controls),
        btn_zoom_fit,
        FALSE,
        FALSE,
        0
    );

    gtk_widget_set_halign(zoom_controls, GTK_ALIGN_END);
    gtk_widget_set_valign(zoom_controls, GTK_ALIGN_START);

    gtk_widget_set_margin_top(zoom_controls, 10);
    gtk_widget_set_margin_end(zoom_controls, 10);

    gtk_overlay_add_overlay(
        GTK_OVERLAY(overlay),
        zoom_controls
    );

    gtk_container_add(
        GTK_CONTAINER(frame_preview),
        overlay
    );

    gtk_widget_set_hexpand(frame_preview, TRUE);
    gtk_widget_set_vexpand(frame_preview, TRUE);

    gtk_box_pack_start(
        GTK_BOX(left),
        frame_preview,
        TRUE,
        TRUE,
        0
    );

    /* -----------------------------------------------------
     * Panneau des mesures
     * ----------------------------------------------------- */

    GtkWidget *grid = make_grid();

    a->lbl_error = make_readout("—");
    add_row(grid, 0, "Erreur :", a->lbl_error);

    a->lbl_direction = make_readout("—");
    add_row(grid, 1, "Direction :", a->lbl_direction);

    a->lbl_focus = make_readout("—");
    add_row(grid, 2, "Mise au point :", a->lbl_focus);

    gtk_box_pack_start(
        GTK_BOX(right),
        make_frame("Mesures", grid),
        FALSE,
        FALSE,
        0
    );

    /* -----------------------------------------------------
     * Réglages de la sélection et de la méthode
     * ----------------------------------------------------- */

    GtkWidget *roi_grid = make_grid();

    /* Méthode de collimation */

    a->combo_collimation_mode = gtk_combo_box_text_new();

    gtk_combo_box_text_append_text(
        GTK_COMBO_BOX_TEXT(a->combo_collimation_mode),
        "Tri-Bahtinov"
    );

    gtk_combo_box_text_append_text(
        GTK_COMBO_BOX_TEXT(a->combo_collimation_mode),
        "Défocus"
    );

    gtk_combo_box_set_active(
        GTK_COMBO_BOX(a->combo_collimation_mode),
        0
    );

    g_signal_connect(
        a->combo_collimation_mode,
        "changed",
        G_CALLBACK(on_collimation_mode_changed),
        a
    );

    add_row(
        roi_grid,
        0,
        "Méthode :",
        a->combo_collimation_mode
    );

    /* Diamètre extérieur */

    a->spin_roi_size = gtk_spin_button_new_with_range(
        16,
        2048,
        16
    );

    gtk_spin_button_set_value(
        GTK_SPIN_BUTTON(a->spin_roi_size),
        a->star_roi_size
    );

    gtk_spin_button_set_numeric(
        GTK_SPIN_BUTTON(a->spin_roi_size),
        TRUE
    );

    gtk_spin_button_set_digits(
        GTK_SPIN_BUTTON(a->spin_roi_size),
        0
    );

    gtk_widget_set_tooltip_text(
        a->spin_roi_size,
        "Diamètre extérieur du ROI en pixels"
    );

    g_signal_connect(
        a->spin_roi_size,
        "value-changed",
        G_CALLBACK(on_roi_size_changed),
        a
    );

    add_row(
        roi_grid,
        1,
        "Diamètre extérieur (px) :",
        a->spin_roi_size
    );

    /* Diamètre intérieur */

    a->spin_roi_inner_size = gtk_spin_button_new_with_range(
        0,
        2048,
        2
    );

    gtk_spin_button_set_value(
        GTK_SPIN_BUTTON(a->spin_roi_inner_size),
        a->star_roi_inner_size
    );

    gtk_spin_button_set_numeric(
        GTK_SPIN_BUTTON(a->spin_roi_inner_size),
        TRUE
    );

    gtk_spin_button_set_digits(
        GTK_SPIN_BUTTON(a->spin_roi_inner_size),
        0
    );

    gtk_widget_set_tooltip_text(
        a->spin_roi_inner_size,
        "Diamètre intérieur de la zone analysée"
    );

    g_signal_connect(
        a->spin_roi_inner_size,
        "value-changed",
        G_CALLBACK(on_roi_inner_size_changed),
        a
    );

    /* Ligne complète : libellé + réglage */

    a->row_roi_inner = gtk_box_new(
        GTK_ORIENTATION_HORIZONTAL,
        8
    );

    GtkWidget *lbl_roi_inner = gtk_label_new(
        "Diamètre intérieur (px) :"
    );

    gtk_widget_set_halign(
        lbl_roi_inner,
        GTK_ALIGN_START
    );

    gtk_box_pack_start(
        GTK_BOX(a->row_roi_inner),
        lbl_roi_inner,
        TRUE,
        TRUE,
        0
    );

    gtk_box_pack_start(
        GTK_BOX(a->row_roi_inner),
        a->spin_roi_inner_size,
        FALSE,
        FALSE,
        0
    );

    gtk_grid_attach(
        GTK_GRID(roi_grid),
        a->row_roi_inner,
        0,
        2,
        2,
        1
    );

    /* La ligne est visible initialement en Tri-Bahtinov. */

    gtk_widget_show_all(a->row_roi_inner);

    /* -----------------------------------------------------
     * Assemblage
     * ----------------------------------------------------- */

    gtk_box_pack_start(
        GTK_BOX(right),
        make_frame("Sélection", roi_grid),
        FALSE,
        FALSE,
        0
    );

    gtk_box_pack_start(
        GTK_BOX(page),
        left,
        TRUE,
        TRUE,
        0
    );

    gtk_box_pack_start(
        GTK_BOX(page),
        right,
        FALSE,
        FALSE,
        0
    );

    g_signal_connect(
        page,
        "destroy",
        G_CALLBACK(on_collimation_destroy),
        a
    );

    return page;
}

/* =========================================================
 * Export temporaire du ROI en BMP
 * ========================================================= */

static void on_export_roi_clicked(
    GtkButton *button,
    gpointer user_data
)
{
    (void)button;

    App *a = user_data;

    StarROI roi = {0};
    uint16_t threshold = 0;

    if (!star_select_finder_extract(a, &roi, 2, &threshold)) {
        set_status(a, "Échec de l'extraction du ROI.");
        return;
    }

    if (star_select_finder_export_bmp(&roi)) {

        gchar *message = g_strdup_printf(
            "ROI exporté : roi_debug.bmp (seuil Otsu : %u)",
            threshold
        );

        set_status(a, message);
        g_free(message);

    } else {

        set_status(a, "Échec de l'export BMP.");
    }

    star_select_finder_free_roi(&roi);
}
