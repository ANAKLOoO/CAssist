#include "app.h"

#include <math.h>

/* ---------------------------------------------------------
 * Résultat transmis par le thread d'analyse
 * --------------------------------------------------------- */

typedef struct {
    GArray *stars;
    double background;
    double threshold;
} AnalysisResult;

static void analysis_result_free(gpointer data)
{
    AnalysisResult *result = data;

    if (!result)
        return;

    if (result->stars)
        g_array_unref(result->stars);

    g_free(result);
}

/* ---------------------------------------------------------
 * Transformation image -> écran
 * --------------------------------------------------------- */

static void get_image_transform(
    App *a,
    GtkWidget *widget,
    double *scale,
    double *offset_x,
    double *offset_y
)
{
    int viewport_width = gtk_widget_get_allocated_width(widget);
    int viewport_height = gtk_widget_get_allocated_height(widget);

    int image_width = gdk_pixbuf_get_width(a->collimation_image);
    int image_height = gdk_pixbuf_get_height(a->collimation_image);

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

/* ---------------------------------------------------------
 * Zoom centré sur le milieu de la zone d'affichage
 * --------------------------------------------------------- */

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

    double center_x =
        gtk_widget_get_allocated_width(widget) / 2.0;

    double center_y =
        gtk_widget_get_allocated_height(widget) / 2.0;

    /* Coordonnées du point central dans l'image */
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

    /* Conserver le centre de l'image sous le centre de l'écran */
    a->image_pan_x =
        center_x - image_x * new_scale
        - (viewport_width - image_width * new_scale) / 2.0;

    a->image_pan_y =
        center_y - image_y * new_scale
        - (viewport_height - image_height * new_scale) / 2.0;

    gtk_widget_queue_draw(widget);
}

/* ---------------------------------------------------------
 * Commandes de zoom
 * --------------------------------------------------------- */

static void on_zoom_in_clicked(GtkButton *button, gpointer data)
{
    (void)button;
    zoom_preview(data, 1.25);
}

static void on_zoom_out_clicked(GtkButton *button, gpointer data)
{
    (void)button;
    zoom_preview(data, 1.0 / 1.25);
}

static void on_zoom_fit_clicked(GtkButton *button, gpointer data)
{
    (void)button;

    App *a = data;

    a->image_zoom = 1.0;
    a->image_pan_x = 0.0;
    a->image_pan_y = 0.0;

    gtk_widget_queue_draw(a->collimation_preview);
}

/* ---------------------------------------------------------
 * Affichage de l'image et des étoiles
 * --------------------------------------------------------- */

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

    /* Cercles autour des étoiles */

    if (a->star_detections) {

        cairo_set_source_rgb(cr, 0.2, 1.0, 0.35);
        cairo_set_line_width(cr, 1.5 / scale);

        for (guint i = 0; i < a->star_detections->len; i++) {

            StarDetection star = g_array_index(
                a->star_detections,
                StarDetection,
                i
            );

            double box_width = star.x_max - star.x_min + 1;
            double box_height = star.y_max - star.y_min + 1;

            double radius = 0.5 * sqrt(
                box_width * box_width +
                box_height * box_height
            );

            cairo_arc(
                cr,
                star.x,
                star.y,
                radius,
                0,
                2.0 * G_PI
            );

            cairo_stroke(cr);
        }
    }

    cairo_restore(cr);

    return FALSE;
}

/* ---------------------------------------------------------
 * Zoom avec Ctrl + molette
 * --------------------------------------------------------- */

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

    /* Position de la souris dans l'image */

    double image_x = (mouse_x - old_offset_x) / old_scale;
    double image_y = (mouse_y - old_offset_y) / old_scale;

    /* Nouveau zoom */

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

    /*
     * Correction du déplacement pour conserver
     * le point situé sous le curseur.
     */

    int image_width = gdk_pixbuf_get_width(a->collimation_image);
    int image_height = gdk_pixbuf_get_height(a->collimation_image);

    int viewport_width = gtk_widget_get_allocated_width(widget);
    int viewport_height = gtk_widget_get_allocated_height(widget);

    a->image_pan_x =
        mouse_x - image_x * new_scale
        - (viewport_width - image_width * new_scale) / 2.0;

    a->image_pan_y =
        mouse_y - image_y * new_scale
        - (viewport_height - image_height * new_scale) / 2.0;

    gtk_widget_queue_draw(widget);

    return TRUE;
}

/* ---------------------------------------------------------
 * Déplacement avec la souris
 * --------------------------------------------------------- */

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

/* ---------------------------------------------------------
 * Chargement d'une image
 * --------------------------------------------------------- */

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

    /*
     * Fermeture immédiate de la fenêtre de sélection.
     * Aucun traitement d'image n'a encore commencé.
     */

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

        set_status(a, error->message);

        gtk_label_set_text(
            GTK_LABEL(a->lbl_detection),
            "Impossible de charger cette image."
        );

        g_error_free(error);

        return;
    }

    /* Remplacement de l'image précédente */

    g_clear_object(&a->collimation_image);

    a->collimation_image = image;

    if (a->star_detections) {
        g_array_unref(a->star_detections);
        a->star_detections = NULL;
    }

    /* Réinitialisation de la navigation */

    a->image_zoom = 1.0;
    a->image_pan_x = 0.0;
    a->image_pan_y = 0.0;

    /* L'analyse est disponible mais non démarrée */

    gtk_widget_set_sensitive(a->btn_analyse, TRUE);

    gtk_label_set_text(
        GTK_LABEL(a->lbl_detection),
        "Image chargée.\n"
        "Lancez l'analyse pour détecter les étoiles.\n\n"
        "Ctrl + molette : zoom\n"
        "Clic gauche maintenu : déplacement"
    );

    set_status(a, "Image chargée. En attente de l'analyse.");

    gtk_widget_queue_draw(a->collimation_preview);
}

/* ---------------------------------------------------------
 * Travail d'analyse en arrière-plan
 * --------------------------------------------------------- */

static void analysis_worker(
    GTask *task,
    gpointer source_object,
    gpointer task_data,
    GCancellable *cancellable
)
{
    (void)source_object;
    (void)cancellable;

    GdkPixbuf *image = task_data;

    AnalysisResult *result = g_new0(AnalysisResult, 1);

    result->stars = star_detection_run(
        image,
        &result->background,
        &result->threshold
    );

    if (!result->stars) {

        g_free(result);

        g_task_return_new_error(
            task,
            G_IO_ERROR,
            G_IO_ERROR_FAILED,
            "La détection des étoiles a échoué."
        );

        return;
    }

    g_task_return_pointer(
        task,
        result,
        analysis_result_free
    );
}

/* ---------------------------------------------------------
 * Fin de l'analyse
 * --------------------------------------------------------- */

static void on_analysis_complete(
    GObject *source_object,
    GAsyncResult *async_result,
    gpointer data
)
{
    (void)source_object;

    App *a = data;

    GError *error = NULL;

    AnalysisResult *result = g_task_propagate_pointer(
        G_TASK(async_result),
        &error
    );

    gtk_widget_set_sensitive(a->btn_load_image, TRUE);
    gtk_widget_set_sensitive(a->btn_analyse, TRUE);

    gtk_button_set_label(
        GTK_BUTTON(a->btn_analyse),
        "Analyser l'image"
    );

    if (!result) {

        gtk_label_set_text(
            GTK_LABEL(a->lbl_detection),
            "Erreur pendant l'analyse."
        );

        set_status(a, error->message);

        g_error_free(error);

        return;
    }

    if (a->star_detections)
        g_array_unref(a->star_detections);

    /* Transfert de propriété du tableau */

    a->star_detections = result->stars;
    result->stars = NULL;

    guint count = a->star_detections->len;

    char *message = g_strdup_printf(
        "%u étoile(s) détectée(s)\n"
        "Fond : %.1f / 255\n"
        "Seuil : %.1f / 255",
        count,
        result->background,
        result->threshold
    );

    gtk_label_set_text(
        GTK_LABEL(a->lbl_detection),
        message
    );

    char *status = g_strdup_printf(
        "Analyse terminée : %u étoile(s) détectée(s).",
        count
    );

    set_status(a, status);

    g_free(message);
    g_free(status);

    analysis_result_free(result);

    gtk_widget_queue_draw(a->collimation_preview);
}

/* ---------------------------------------------------------
 * Démarrage de l'analyse
 * --------------------------------------------------------- */

static void on_analyse_clicked(
    GtkButton *button,
    gpointer data
)
{
    (void)button;

    App *a = data;

    if (!a->collimation_image) {

        set_status(a, "Chargez d'abord une image.");

        return;
    }

    /* Suppression des résultats précédents */

    if (a->star_detections) {
        g_array_unref(a->star_detections);
        a->star_detections = NULL;
    }

    gtk_widget_queue_draw(a->collimation_preview);

    gtk_widget_set_sensitive(a->btn_load_image, FALSE);
    gtk_widget_set_sensitive(a->btn_analyse, FALSE);

    gtk_button_set_label(
        GTK_BUTTON(a->btn_analyse),
        "Analyse en cours..."
    );

    gtk_label_set_text(
        GTK_LABEL(a->lbl_detection),
        "Analyse en cours..."
    );

    set_status(a, "Détection des étoiles en cours.");

    GTask *task = g_task_new(
        NULL,
        NULL,
        on_analysis_complete,
        a
    );

    g_task_set_task_data(
        task,
        g_object_ref(a->collimation_image),
        g_object_unref
    );

    g_task_run_in_thread(
        task,
        analysis_worker
    );

    g_object_unref(task);
}

/* ---------------------------------------------------------
 * Nettoyage
 * --------------------------------------------------------- */

static void on_collimation_destroy(
    GtkWidget *widget,
    gpointer data
)
{
    (void)widget;

    App *a = data;

    g_clear_object(&a->collimation_image);

    if (a->star_detections) {
        g_array_unref(a->star_detections);
        a->star_detections = NULL;
    }
}

/* ---------------------------------------------------------
 * Construction de l'onglet
 * --------------------------------------------------------- */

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
    a->star_detections = NULL;

    a->image_zoom = 1.0;
    a->image_pan_x = 0.0;
    a->image_pan_y = 0.0;
    a->image_dragging = FALSE;

    /* Bouton de chargement */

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

    /* ---------------------------------------------------------
    * Zone de prévisualisation avec commandes de zoom
    * --------------------------------------------------------- */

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

    gtk_widget_add_events(
        a->collimation_preview,
        GDK_SCROLL_MASK |
        GDK_BUTTON_PRESS_MASK |
        GDK_BUTTON_RELEASE_MASK |
        GDK_POINTER_MOTION_MASK
    );

    /* Événements de l'image */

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

    /* L'image devient le contenu principal de l'overlay */

    gtk_container_add(
        GTK_CONTAINER(overlay),
        a->collimation_preview
    );

    /* Barre de commandes */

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
    gtk_widget_set_tooltip_text(btn_zoom_fit, "Ajuster l'image à la fenêtre");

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

    /* Positionnement en haut à droite */

    gtk_widget_set_halign(zoom_controls, GTK_ALIGN_END);
    gtk_widget_set_valign(zoom_controls, GTK_ALIGN_START);

    gtk_widget_set_margin_top(zoom_controls, 10);
    gtk_widget_set_margin_end(zoom_controls, 10);

    gtk_overlay_add_overlay(
        GTK_OVERLAY(overlay),
        zoom_controls
    );

    /* Ajout au cadre */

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

    /* Informations de détection */

    a->lbl_detection = gtk_label_new(
        "Aucune image chargée."
    );

    gtk_label_set_xalign(
        GTK_LABEL(a->lbl_detection),
        0.0f
    );

    gtk_label_set_line_wrap(
        GTK_LABEL(a->lbl_detection),
        TRUE
    );

    GtkWidget *detection_box = gtk_box_new(
        GTK_ORIENTATION_VERTICAL,
        0
    );

    gtk_box_pack_start(
        GTK_BOX(detection_box),
        a->lbl_detection,
        FALSE,
        FALSE,
        0
    );

    gtk_box_pack_start(
        GTK_BOX(right),
        make_frame("Détection", detection_box),
        FALSE,
        FALSE,
        0
    );

    /* Mesures */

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

    /* Bouton d'analyse */

    a->btn_analyse = gtk_button_new_with_label(
        "Analyser l'image"
    );

    gtk_widget_set_sensitive(a->btn_analyse, FALSE);

    g_signal_connect(
        a->btn_analyse,
        "clicked",
        G_CALLBACK(on_analyse_clicked),
        a
    );

    gtk_box_pack_end(
        GTK_BOX(right),
        a->btn_analyse,
        FALSE,
        FALSE,
        0
    );

    gtk_box_pack_start(GTK_BOX(page), left, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(page), right, FALSE, FALSE, 0);

    g_signal_connect(
        page,
        "destroy",
        G_CALLBACK(on_collimation_destroy),
        a
    );

    return page;
}