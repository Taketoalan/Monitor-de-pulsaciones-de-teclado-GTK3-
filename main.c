/*
 * pulsaciones-teclado — monitor de pulsaciones con GTK3
 *
 * Muestra en pantalla las teclas que se pulsan mientras la ventana de la
 * aplicación tiene el foco y las registra en un archivo de log.
 *
 * NO captura teclas de otras aplicaciones ni de forma global: los eventos
 * solo llegan cuando esta ventana está activa.
 */

#include <gtk/gtk.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define DEFAULT_LOG_FILE  "pulsaciones.log"
#define MAX_HISTORY_LINES 2000
#define TRIM_HISTORY_LINES 200

typedef struct {
    GtkWidget     *window;
    GtkWidget     *key_display;
    GtkWidget     *key_detail;
    GtkWidget     *entry;
    GtkWidget     *text_view;
    GtkTextBuffer *buffer;
    GtkWidget     *count_label;
    GtkWidget     *status_label;
    GtkWidget     *log_check;
    FILE          *log_file;
    gchar         *log_path;
    guint          count;
} App;

static App app;

/* ------------------------------------------------------------------ */
/* Utilidades                                                          */
/* ------------------------------------------------------------------ */

static void make_timestamp(gchar *buf, gsize size)
{
    gint64 now = g_get_real_time();
    time_t secs = (time_t) (now / G_USEC_PER_SEC);
    gint   ms   = (gint) ((now % G_USEC_PER_SEC) / 1000);
    struct tm tm;

    localtime_r(&secs, &tm);

    g_snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02d.%03d",
               tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
               tm.tm_hour, tm.tm_min, tm.tm_sec, ms);
}

static const gchar *friendly_key_name(guint keyval)
{
    switch (keyval) {
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:     return "Intro";
    case GDK_KEY_space:        return "Espacio";
    case GDK_KEY_Tab:
    case GDK_KEY_ISO_Left_Tab: return "Tab";
    case GDK_KEY_BackSpace:    return "Retroceso";
    case GDK_KEY_Escape:       return "Esc";
    case GDK_KEY_Delete:
    case GDK_KEY_KP_Delete:    return "Supr";
    case GDK_KEY_Insert:
    case GDK_KEY_KP_Insert:    return "Insert";
    case GDK_KEY_Home:
    case GDK_KEY_KP_Home:      return "Inicio";
    case GDK_KEY_End:
    case GDK_KEY_KP_End:       return "Fin";
    case GDK_KEY_Page_Up:
    case GDK_KEY_KP_Page_Up:   return "Re Pág";
    case GDK_KEY_Page_Down:
    case GDK_KEY_KP_Page_Down: return "Av Pág";
    case GDK_KEY_Up:           return "↑";
    case GDK_KEY_Down:         return "↓";
    case GDK_KEY_Left:         return "←";
    case GDK_KEY_Right:        return "→";
    case GDK_KEY_Shift_L:
    case GDK_KEY_Shift_R:      return "Mayús";
    case GDK_KEY_Control_L:
    case GDK_KEY_Control_R:    return "Ctrl";
    case GDK_KEY_Alt_L:
    case GDK_KEY_Alt_R:        return "Alt";
    case GDK_KEY_Super_L:
    case GDK_KEY_Super_R:      return "Super";
    case GDK_KEY_Caps_Lock:    return "Bloq Mayús";
    case GDK_KEY_Num_Lock:     return "Bloq Num";
    default:                   return NULL;
    }
}

static gchar *modifiers_to_string(GdkModifierType state)
{
    static const struct {
        GdkModifierType mask;
        const gchar    *name;
    } mods[] = {
        { GDK_SHIFT_MASK,   "Mayús" },
        { GDK_CONTROL_MASK, "Ctrl" },
        { GDK_MOD1_MASK,    "Alt" },
        { GDK_SUPER_MASK,   "Super" },
        { GDK_META_MASK,    "Meta" },
        { GDK_HYPER_MASK,   "Hyper" },
        { GDK_LOCK_MASK,    "BloqMayús" },
    };
    GString *s = g_string_new(NULL);
    guint i;

    for (i = 0; i < G_N_ELEMENTS(mods); i++) {
        if (state & mods[i].mask) {
            if (s->len > 0)
                g_string_append_c(s, '+');
            g_string_append(s, mods[i].name);
        }
    }

    if (s->len == 0)
        g_string_append(s, "—");

    return g_string_free(s, FALSE);
}

static gchar *escape_for_log(guint32 uc)
{
    if (uc == 0)
        return g_strdup("");

    switch (uc) {
    case '\n': return g_strdup("\\n");
    case '\r': return g_strdup("\\r");
    case '\t': return g_strdup("\\t");
    case '\\': return g_strdup("\\\\");
    case '"':  return g_strdup("\\\"");
    default:   break;
    }

    if (!g_unichar_isprint(uc)) {
        if (uc > 0xFFFF)
            return g_strdup_printf("\\U%08X", uc);
        return g_strdup_printf("\\u%04X", uc);
    }

    {
        gchar buf[8];
        gint  len = g_unichar_to_utf8(uc, buf);
        return g_strndup(buf, (gsize) len);
    }
}

/* ------------------------------------------------------------------ */
/* Interfaz                                                            */
/* ------------------------------------------------------------------ */

static void update_count(void)
{
    gchar *txt = g_strdup_printf("Pulsaciones: %u", app.count);
    gtk_label_set_text(GTK_LABEL(app.count_label), txt);
    g_free(txt);
}

static void update_status(void)
{
    gboolean save = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(app.log_check));
    gchar *txt;

    if (app.log_file == NULL) {
        txt = g_strdup_printf("Sin archivo de registro: %s", app.log_path);
    } else if (save) {
        txt = g_strdup_printf("Registro: %s (grabando)", app.log_path);
    } else {
        txt = g_strdup_printf("Registro: %s (pausado)", app.log_path);
    }

    gtk_label_set_text(GTK_LABEL(app.status_label), txt);
    g_free(txt);
}

static void reset_view(void)
{
    gtk_text_buffer_set_text(app.buffer, "", -1);
    app.count = 0;
    update_count();

    gtk_label_set_text(GTK_LABEL(app.key_display), "—");
    gtk_label_set_text(GTK_LABEL(app.key_detail),
                       "Pulsa cualquier tecla mientras esta ventana tenga el foco.");
}

static void trim_history(void)
{
    if (gtk_text_buffer_get_line_count(app.buffer) <= MAX_HISTORY_LINES)
        return;

    {
        GtkTextIter start, end;
        gtk_text_buffer_get_start_iter(app.buffer, &start);
        end = start;
        gtk_text_iter_forward_lines(&end, TRIM_HISTORY_LINES);
        gtk_text_buffer_delete(app.buffer, &start, &end);
    }
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
    GdkModifierType mask;
    guint32  uc;
    const gchar *name;
    const gchar *friendly;
    gchar *mods, *escaped, *display, *detail, *line, *unicode;
    gchar  stamp[64];
    GtkTextIter end;

    (void) widget;
    (void) data;

    mask     = event->state & (gtk_accelerator_get_default_mod_mask() | GDK_LOCK_MASK);
    uc       = gdk_keyval_to_unicode(event->keyval);
    name     = gdk_keyval_name(event->keyval);
    friendly = friendly_key_name(event->keyval);

    mods    = modifiers_to_string(mask);
    escaped = escape_for_log(uc);

    if (friendly != NULL) {
        display = g_strdup(friendly);
    } else if (uc != 0 && g_unichar_isprint(uc)) {
        gchar buf[8];
        gint  len = g_unichar_to_utf8(uc, buf);
        display = g_strndup(buf, (gsize) len);
    } else if (name != NULL) {
        display = g_strdup(name);
    } else {
        display = g_strdup_printf("0x%04X", event->keyval);
    }

    if (uc != 0)
        unicode = g_strdup_printf("U+%04X", uc);
    else
        unicode = g_strdup("—");

    detail = g_strdup_printf("keyval 0x%04X «%s»  ·  keycode %u  ·  %s  ·  mods: %s",
                             event->keyval,
                             name != NULL ? name : "?",
                             (guint) event->hardware_keycode,
                             unicode,
                             mods);

    make_timestamp(stamp, sizeof stamp);
    line = g_strdup_printf("%s  key=%-11s keyval=0x%04X code=%u mods=%s text=\"%s\"",
                           stamp,
                           name != NULL ? name : "?",
                           event->keyval,
                           (guint) event->hardware_keycode,
                           mods,
                           escaped);

    /* Mostrar la última tecla */
    gtk_label_set_text(GTK_LABEL(app.key_display), display);
    gtk_label_set_text(GTK_LABEL(app.key_detail), detail);

    /* Añadir al historial de la ventana */
    {
        gchar *line_nl = g_strconcat(line, "\n", NULL);
        gtk_text_buffer_get_end_iter(app.buffer, &end);
        gtk_text_buffer_insert(app.buffer, &end, line_nl, -1);
        g_free(line_nl);
    }

    trim_history();

    gtk_text_buffer_get_end_iter(app.buffer, &end);
    gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(app.text_view), &end, 0.0, FALSE, 0.0, 1.0);

    /* Escribir en el archivo de log si está habilitado */
    if (app.log_file != NULL &&
        gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(app.log_check))) {
        fprintf(app.log_file, "%s\n", line);
        fflush(app.log_file);
    }

    app.count++;
    update_count();

    g_free(mods);
    g_free(escaped);
    g_free(display);
    g_free(detail);
    g_free(line);
    g_free(unicode);

    /* FALSE: dejar que la tecla siga su curso normal (entry, botones, etc.) */
    return FALSE;
}

static void on_log_toggled(GtkToggleButton *button, gpointer data)
{
    (void) button;
    (void) data;
    update_status();
}

static void on_clear_clicked(GtkButton *button, gpointer data)
{
    (void) button;
    (void) data;
    reset_view();
}

static void on_destroy(GtkWidget *widget, gpointer data)
{
    (void) widget;
    (void) data;
    gtk_main_quit();
}

static void install_css(void)
{
    const gchar *css =
        "#key-display {"
        "  font-size: 46px;"
        "  font-weight: 800;"
        "  color: #1a5276;"
        "}"
        "#key-detail {"
        "  font-family: monospace;"
        "  color: #5d6d7e;"
        "}"
        "#historial {"
        "  font-family: monospace;"
        "  font-size: 12px;"
        "}"
        "#status {"
        "  color: #566573;"
        "  font-size: 11px;"
        "}";

    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static void build_ui(void)
{
    GtkWidget *vbox, *frame, *scrolled, *bottom, *clear_button;

    install_css();

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "Monitor de pulsaciones de teclado");
    gtk_window_set_default_size(GTK_WINDOW(app.window), 760, 580);
    gtk_window_set_position(GTK_WINDOW(app.window), GTK_WIN_POS_CENTER);
    g_signal_connect(app.window, "destroy", G_CALLBACK(on_destroy), NULL);
    g_signal_connect(app.window, "key-press-event", G_CALLBACK(on_key_press), NULL);

    vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 14);
    gtk_container_add(GTK_CONTAINER(app.window), vbox);

    app.key_display = gtk_label_new("—");
    gtk_widget_set_name(app.key_display, "key-display");
    gtk_label_set_xalign(GTK_LABEL(app.key_display), 0.5);
    gtk_box_pack_start(GTK_BOX(vbox), app.key_display, FALSE, FALSE, 0);

    app.key_detail = gtk_label_new("Pulsa cualquier tecla mientras esta ventana tenga el foco.");
    gtk_widget_set_name(app.key_detail, "key-detail");
    gtk_label_set_xalign(GTK_LABEL(app.key_detail), 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(app.key_detail), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_selectable(GTK_LABEL(app.key_detail), TRUE);
    gtk_box_pack_start(GTK_BOX(vbox), app.key_detail, FALSE, FALSE, 0);

    app.entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.entry),
                                   "Escribe aquí: las teclas se mostrarán arriba y se registrarán en el log");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(app.entry),
                                      GTK_ENTRY_ICON_PRIMARY, "input-keyboard");
    gtk_widget_set_tooltip_text(app.entry,
                                "Zona de prueba. Las pulsaciones también se capturan con el foco en otros controles de esta ventana.");
    gtk_box_pack_start(GTK_BOX(vbox), app.entry, FALSE, FALSE, 0);

    frame = gtk_frame_new("Historial de eventos");
    gtk_box_pack_start(GTK_BOX(vbox), frame, TRUE, TRUE, 0);

    scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(frame), scrolled);

    app.text_view = gtk_text_view_new();
    gtk_widget_set_name(app.text_view, "historial");
    app.buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(app.text_view));
    gtk_text_view_set_editable(GTK_TEXT_VIEW(app.text_view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(app.text_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(app.text_view), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(app.text_view), 8);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(app.text_view), 6);
    gtk_container_add(GTK_CONTAINER(scrolled), app.text_view);

    bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(vbox), bottom, FALSE, FALSE, 0);

    app.log_check = gtk_check_button_new_with_label("Guardar en archivo");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app.log_check), TRUE);
    g_signal_connect(app.log_check, "toggled", G_CALLBACK(on_log_toggled), NULL);
    gtk_box_pack_start(GTK_BOX(bottom), app.log_check, FALSE, FALSE, 0);

    app.count_label = gtk_label_new("Pulsaciones: 0");
    gtk_label_set_xalign(GTK_LABEL(app.count_label), 0.0);
    gtk_box_pack_start(GTK_BOX(bottom), app.count_label, TRUE, TRUE, 0);

    clear_button = gtk_button_new_with_label("Limpiar vista");
    g_signal_connect(clear_button, "clicked", G_CALLBACK(on_clear_clicked), NULL);
    gtk_box_pack_end(GTK_BOX(bottom), clear_button, FALSE, FALSE, 0);

    app.status_label = gtk_label_new(NULL);
    gtk_widget_set_name(app.status_label, "status");
    gtk_label_set_xalign(GTK_LABEL(app.status_label), 0.0);
    gtk_label_set_ellipsize(GTK_LABEL(app.status_label), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_selectable(GTK_LABEL(app.status_label), TRUE);
    gtk_box_pack_start(GTK_BOX(vbox), app.status_label, FALSE, FALSE, 0);
}

/* ------------------------------------------------------------------ */
/* Log                                                                 */
/* ------------------------------------------------------------------ */

static gboolean open_log(void)
{
    gchar stamp[64];

    app.log_file = fopen(app.log_path, "a");
    if (app.log_file == NULL) {
        g_printerr("No se pudo abrir el archivo de registro: %s\n", app.log_path);
        return FALSE;
    }

    make_timestamp(stamp, sizeof stamp);
    fprintf(app.log_file, "# ---- Sesión iniciada %s ----\n", stamp);
    fprintf(app.log_file,
            "# Formato: fecha hora.milisegundos  key=<nombre> keyval=<hex> code=<keycode> "
            "mods=<modificadores> text=\"<texto escapado>\"\n");
    fflush(app.log_file);

    return TRUE;
}

int main(int argc, char **argv)
{
    gtk_init(&argc, &argv);

    app.log_path = g_canonicalize_filename(
        argc > 1 ? argv[1] : DEFAULT_LOG_FILE, NULL);

    build_ui();

    if (!open_log()) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app.log_check), FALSE);
        gtk_widget_set_sensitive(app.log_check, FALSE);
    }

    update_count();
    update_status();

    gtk_widget_show_all(app.window);
    gtk_widget_grab_focus(app.entry);

    gtk_main();

    if (app.log_file != NULL)
        fclose(app.log_file);
    g_free(app.log_path);

    return 0;
}
