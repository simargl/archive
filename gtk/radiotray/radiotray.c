#define _POSIX_C_SOURCE 200809L
#include <gtk/gtk.h>
#include <libappindicator/app-indicator.h>
#include <libnotify/notify.h>
#include <cairo.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    AppIndicator *indicator;
    GtkWidget *menu;

    GPid mpv_pid;
    guint child_watch_id;
    guint stdout_watch_id;
    guint stderr_watch_id;
    GIOChannel *mpv_stdout_channel;
    GIOChannel *mpv_stderr_channel;

    gchar *current_station;
    gchar *current_song;
    gchar *last_notified_song;

    gchar *icon_dir;
    gchar *active_icon_path;
    gchar *stopped_icon_path;
} RadioTray;

static const char *station_names[] = {
    "BBC World Service",
    "Radio Paradise (Main Mix)",
    "KEXP 90.3 FM (Seattle)",
    "FIP (Radio France)",
    "NTS Radio 1 (London)",
    "Radio Swiss Jazz",
    "Radio Swiss Classic",
    "SomaFM Beat Blender",
    "SomaFM Deep Space One",
    "SomaFM DEF CON Radio"
};

static const char *station_urls[] = {
    "https://stream.live.vc.bbcmedia.co.uk/bbc_world_service",
    "https://stream.radioparadise.com/mp3-128",
    "https://kexp-mp3-128.streamguys1.com/kexp128.mp3",
    "https://icecast.radiofrance.fr/fip-midfi.mp3",
    "https://stream-relay-geo.ntslive.net/stream",
    "https://stream.srg-ssr.ch/srgssr/rsj/mp3/128",
    "https://stream.srg-ssr.ch/srgssr/rsc_de/mp3/128",
    "https://ice1.somafm.com/beatblender-128-mp3",
    "https://ice1.somafm.com/deepspaceone-128-mp3",
    "https://ice1.somafm.com/defcon-128-mp3"
};

#define STATION_COUNT (sizeof(station_names) / sizeof(station_names[0]))

typedef struct {
    RadioTray *app;
    int index;
} StationCallbackData;

static void build_menu(RadioTray *app);
static void play_station(RadioTray *app, const char *name, const char *url);

static void render_radio_icon(const char *file_path, gboolean active) {
    int size = 64;
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(surface);

    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    /* Antenna extending up-right from top of radio body */
    cairo_set_source_rgba(cr, 0.75, 0.78, 0.82, active ? 1.0 : 0.55);
    cairo_set_line_width(cr, 3.0);
    cairo_move_to(cr, 24.0, 22.0);
    cairo_line_to(cr, 48.0, 6.0);
    cairo_stroke(cr);

    /* Antenna tip */
    cairo_arc(cr, 48.0, 6.0, 2.5, 0.0, 2.0 * M_PI);
    cairo_fill(cr);

    /* Broadcast waves when playing */
    if (active) {
        cairo_set_source_rgba(cr, 0.18, 0.76, 0.45, 0.95);
        cairo_set_line_width(cr, 2.5);

        cairo_arc(cr, 48.0, 12.0, 7.0, -0.6, 1.1);
        cairo_stroke(cr);

        cairo_arc(cr, 48.0, 12.0, 12.0, -0.6, 1.1);
        cairo_stroke(cr);
    }

    /* Radio cabinet (tray body) */
    double bx = 8.0;
    double by = 22.0;
    double bw = 48.0;
    double bh = 30.0;
    double r = 6.0;

    cairo_new_sub_path(cr);
    cairo_arc(cr, bx + bw - r, by + r, r, -M_PI / 2.0, 0.0);
    cairo_arc(cr, bx + bw - r, by + bh - r, r, 0.0, M_PI / 2.0);
    cairo_arc(cr, bx + r, by + bh - r, r, M_PI / 2.0, M_PI);
    cairo_arc(cr, bx + r, by + r, r, M_PI, 3.0 * M_PI / 2.0);
    cairo_close_path(cr);

    if (active) {
        cairo_set_source_rgba(cr, 0.16, 0.22, 0.30, 1.0);
    } else {
        cairo_set_source_rgba(cr, 0.28, 0.31, 0.36, 0.85);
    }
    cairo_fill_preserve(cr);

    cairo_set_source_rgba(cr, 0.85, 0.88, 0.92, active ? 1.0 : 0.6);
    cairo_set_line_width(cr, 2.5);
    cairo_stroke(cr);

    /* Bottom tray lip / stand */
    cairo_set_line_width(cr, 3.0);
    cairo_move_to(cr, 13.0, 55.0);
    cairo_line_to(cr, 51.0, 55.0);
    cairo_stroke(cr);

    /* Speaker grille (left side) */
    cairo_set_source_rgba(cr, 0.85, 0.88, 0.92, active ? 0.9 : 0.5);
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            double dx = 16.0 + col * 5.0;
            double dy = 31.0 + row * 6.0;
            cairo_arc(cr, dx, dy, 1.5, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
        }
    }

    /* Frequency dial + tuning knob (right side) */
    cairo_set_source_rgba(
        cr,
        active ? 0.20 : 0.65,
        active ? 0.82 : 0.68,
        active ? 0.50 : 0.72,
        1.0
    );
    cairo_rectangle(cr, 34.0, 28.0, 15.0, 6.0);
    cairo_fill(cr);

    cairo_set_source_rgba(cr, 0.92, 0.94, 0.96, active ? 1.0 : 0.6);
    cairo_set_line_width(cr, 2.0);
    cairo_arc(cr, 41.5, 43.0, 5.5, 0.0, 2.0 * M_PI);
    cairo_stroke(cr);

    cairo_surface_write_to_png(surface, file_path);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
}

static void create_tray_icons(RadioTray *app) {
    app->icon_dir = g_build_filename(
        g_get_tmp_dir(),
        "radiotray-c-icons",
        NULL
    );

    g_mkdir_with_parents(app->icon_dir, 0755);

    app->active_icon_path = g_build_filename(
        app->icon_dir,
        "radiotray-active.png",
        NULL
    );

    app->stopped_icon_path = g_build_filename(
        app->icon_dir,
        "radiotray-stopped.png",
        NULL
    );

    render_radio_icon(app->active_icon_path, TRUE);
    render_radio_icon(app->stopped_icon_path, FALSE);
}

static void cleanup_tray_icons(RadioTray *app) {
    if (app->active_icon_path != NULL && g_file_test(app->active_icon_path, G_FILE_TEST_EXISTS)) {
        g_unlink(app->active_icon_path);
    }
    if (app->stopped_icon_path != NULL && g_file_test(app->stopped_icon_path, G_FILE_TEST_EXISTS)) {
        g_unlink(app->stopped_icon_path);
    }
    if (app->icon_dir != NULL && g_file_test(app->icon_dir, G_FILE_TEST_EXISTS)) {
        g_rmdir(app->icon_dir);
    }
}

static void send_notification(RadioTray *app, const char *summary, const char *body) {
    GError *error = NULL;
    NotifyNotification *notification = notify_notification_new(
        summary,
        body,
        app->active_icon_path
    );
    notify_notification_set_urgency(notification, NOTIFY_URGENCY_NORMAL);

    if (!notify_notification_show(notification, &error)) {
        g_printerr("Notification error: %s\n", error->message);
        g_clear_error(&error);
    }

    g_object_unref(notification);
}

static void cleanup_pipe_watches(RadioTray *app) {
    if (app->stdout_watch_id != 0) {
        g_source_remove(app->stdout_watch_id);
        app->stdout_watch_id = 0;
    }

    if (app->stderr_watch_id != 0) {
        g_source_remove(app->stderr_watch_id);
        app->stderr_watch_id = 0;
    }

    if (app->mpv_stdout_channel != NULL) {
        g_io_channel_shutdown(app->mpv_stdout_channel, FALSE, NULL);
        g_io_channel_unref(app->mpv_stdout_channel);
        app->mpv_stdout_channel = NULL;
    }

    if (app->mpv_stderr_channel != NULL) {
        g_io_channel_shutdown(app->mpv_stderr_channel, FALSE, NULL);
        g_io_channel_unref(app->mpv_stderr_channel);
        app->mpv_stderr_channel = NULL;
    }
}

static void stop_player(RadioTray *app) {
    cleanup_pipe_watches(app);

    if (app->child_watch_id != 0) {
        g_source_remove(app->child_watch_id);
        app->child_watch_id = 0;
    }

    if (app->mpv_pid != 0) {
        kill((pid_t)app->mpv_pid, SIGTERM);
        waitpid((pid_t)app->mpv_pid, NULL, WNOHANG);
        g_spawn_close_pid(app->mpv_pid);
        app->mpv_pid = 0;
    }

    g_free(app->current_song);
    app->current_song = g_strdup("");

    g_free(app->last_notified_song);
    app->last_notified_song = g_strdup("");
}

static void handle_mpv_line(RadioTray *app, const char *raw_line) {
    if (raw_line == NULL) {
        return;
    }

    gchar **parts = g_strsplit(raw_line, "\r", -1);
    const char *prefix = "ICY_TITLE:";
    size_t prefix_len = strlen(prefix);

    for (int i = 0; parts[i] != NULL; i++) {
        gchar *line = g_strstrip(g_strdup(parts[i]));
        char *found = strstr(line, prefix);

        if (found != NULL) {
            gchar *title = g_strstrip(g_strdup(found + prefix_len));

            gboolean invalid =
                (title[0] == '\0') ||
                g_str_has_prefix(title, "http://") ||
                g_str_has_prefix(title, "https://") ||
                g_str_has_suffix(title, ".mp3") ||
                g_str_has_suffix(title, ".aac");

            if (!invalid && g_strcmp0(title, app->last_notified_song) != 0) {
                g_free(app->last_notified_song);
                app->last_notified_song = g_strdup(title);

                g_free(app->current_song);
                app->current_song = g_strdup(title);

                gchar *label = g_strdup_printf("%s - %s", app->current_station, title);
                app_indicator_set_label(app->indicator, label, "");
                g_free(label);

                build_menu(app);
                send_notification(app, app->current_station, title);
            }

            g_free(title);
        }

        g_free(line);
    }

    g_strfreev(parts);
}

static gboolean on_pipe_data(GIOChannel *source, GIOCondition condition, gpointer user_data) {
    RadioTray *app = (RadioTray *)user_data;

    if ((condition & G_IO_IN) != 0) {
        gchar *line = NULL;
        gsize length = 0;
        GError *error = NULL;

        while (g_io_channel_read_line(source, &line, &length, NULL, &error) == G_IO_STATUS_NORMAL) {
            if (line != NULL) {
                handle_mpv_line(app, line);
                g_free(line);
                line = NULL;
            }
        }

        if (error != NULL) {
            g_clear_error(&error);
        }
    }

    if ((condition & (G_IO_HUP | G_IO_ERR)) != 0) {
        if (source == app->mpv_stdout_channel) {
            app->stdout_watch_id = 0;
        } else if (source == app->mpv_stderr_channel) {
            app->stderr_watch_id = 0;
        }
        return FALSE;
    }

    return TRUE;
}

static guint attach_pipe_watch(RadioTray *app, int fd, GIOChannel **out_channel) {
    GIOChannel *channel = g_io_channel_unix_new(fd);
    g_io_channel_set_flags(channel, G_IO_FLAG_NONBLOCK, NULL);
    g_io_channel_set_close_on_unref(channel, TRUE);

    *out_channel = channel;

    return g_io_add_watch(
        channel,
        G_IO_IN | G_IO_HUP | G_IO_ERR,
        on_pipe_data,
        app
    );
}

static void on_mpv_exit(GPid pid, gint status, gpointer user_data) {
    (void)status;
    RadioTray *app = (RadioTray *)user_data;

    g_spawn_close_pid(pid);

    if (app->mpv_pid == pid) {
        cleanup_pipe_watches(app);

        app->mpv_pid = 0;
        app->child_watch_id = 0;

        g_free(app->current_station);
        app->current_station = g_strdup("");

        g_free(app->current_song);
        app->current_song = g_strdup("");

        g_free(app->last_notified_song);
        app->last_notified_song = g_strdup("");

        app_indicator_set_label(app->indicator, "", "");
        app_indicator_set_icon_full(app->indicator, app->stopped_icon_path, "RadioTray");

        build_menu(app);
    }
}

static void play_station(RadioTray *app, const char *name, const char *url) {
    stop_player(app);

    char *argv[] = {
        "/usr/bin/mpv",
        "--no-video",
        "--force-window=no",
        "--msg-level=all=no,statusline=status",
        "--term-status-msg=ICY_TITLE:${media-title}",
        (char *)url,
        NULL
    };

    GError *error = NULL;
    int stdout_fd = -1;
    int stderr_fd = -1;

    gboolean spawned = g_spawn_async_with_pipes(
        NULL,
        argv,
        NULL,
        G_SPAWN_DO_NOT_REAP_CHILD,
        NULL,
        NULL,
        &app->mpv_pid,
        NULL,
        &stdout_fd,
        &stderr_fd,
        &error
    );

    if (!spawned) {
        g_printerr("MPV error: %s\n", error->message);
        g_clear_error(&error);
        app->mpv_pid = 0;
        return;
    }

    app->stdout_watch_id = attach_pipe_watch(app, stdout_fd, &app->mpv_stdout_channel);
    app->stderr_watch_id = attach_pipe_watch(app, stderr_fd, &app->mpv_stderr_channel);
    app->child_watch_id = g_child_watch_add(app->mpv_pid, on_mpv_exit, app);

    g_free(app->current_station);
    app->current_station = g_strdup(name);

    g_free(app->current_song);
    app->current_song = g_strdup("");

    g_free(app->last_notified_song);
    app->last_notified_song = g_strdup("");

    app_indicator_set_icon_full(app->indicator, app->active_icon_path, "RadioTray");
    app_indicator_set_label(app->indicator, name, "");

    build_menu(app);

    gchar *body = g_strdup_printf("Playing %s", name);
    send_notification(app, "RadioTray", body);
    g_free(body);
}

static void on_station_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    StationCallbackData *data = (StationCallbackData *)user_data;
    RadioTray *app = data->app;
    int idx = data->index;

    if (g_strcmp0(app->current_station, station_names[idx]) != 0) {
        play_station(app, station_names[idx], station_urls[idx]);
    }
}

static void on_stop_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    RadioTray *app = (RadioTray *)user_data;

    stop_player(app);

    g_free(app->current_station);
    app->current_station = g_strdup("");

    app_indicator_set_label(app->indicator, "", "");
    app_indicator_set_icon_full(app->indicator, app->stopped_icon_path, "RadioTray");

    build_menu(app);
}

static void on_quit_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    RadioTray *app = (RadioTray *)user_data;

    stop_player(app);
    cleanup_tray_icons(app);
    notify_uninit();
    gtk_main_quit();
}

static void build_menu(RadioTray *app) {
    GtkWidget *menu = gtk_menu_new();

    gchar *status_text = NULL;
    if (app->current_station[0] == '\0') {
        status_text = g_strdup("RadioTray - Stopped");
    } else if (app->current_song[0] != '\0') {
        status_text = g_strdup_printf("%s: %s", app->current_station, app->current_song);
    } else {
        status_text = g_strdup_printf("Playing: %s", app->current_station);
    }

    GtkWidget *title = gtk_menu_item_new_with_label(status_text);
    g_free(status_text);
    gtk_widget_set_sensitive(title, FALSE);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), title);

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

    for (size_t i = 0; i < STATION_COUNT; i++) {
        gboolean is_playing = (g_strcmp0(app->current_station, station_names[i]) == 0);
        GtkWidget *item = gtk_check_menu_item_new_with_label(station_names[i]);
        gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(item), is_playing);

        StationCallbackData *cb_data = g_new0(StationCallbackData, 1);
        cb_data->app = app;
        cb_data->index = (int)i;

        g_signal_connect_data(
            item,
            "activate",
            G_CALLBACK(on_station_activate),
            cb_data,
            (GClosureNotify)g_free,
            0
        );

        gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    }

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

    GtkWidget *stop = gtk_menu_item_new_with_label("Stop");
    gtk_widget_set_sensitive(stop, app->current_station[0] != '\0');
    g_signal_connect(stop, "activate", G_CALLBACK(on_stop_activate), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), stop);

    GtkWidget *quit = gtk_menu_item_new_with_label("Quit");
    g_signal_connect(quit, "activate", G_CALLBACK(on_quit_activate), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), quit);

    gtk_widget_show_all(menu);

    app->menu = menu;
    app_indicator_set_menu(app->indicator, GTK_MENU(menu));
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    notify_init("RadioTray");

    RadioTray app;
    memset(&app, 0, sizeof(RadioTray));
    app.current_station = g_strdup("");
    app.current_song = g_strdup("");
    app.last_notified_song = g_strdup("");

    create_tray_icons(&app);

    app.indicator = app_indicator_new(
        "radiotray-c",
        app.stopped_icon_path,
        APP_INDICATOR_CATEGORY_APPLICATION_STATUS
    );

    app_indicator_set_status(app.indicator, APP_INDICATOR_STATUS_ACTIVE);
    app_indicator_set_title(app.indicator, "RadioTray");
    app_indicator_set_icon_full(app.indicator, app.stopped_icon_path, "RadioTray");

    build_menu(&app);

    gtk_main();

    g_free(app.current_station);
    g_free(app.current_song);
    g_free(app.last_notified_song);
    g_free(app.icon_dir);
    g_free(app.active_icon_path);
    g_free(app.stopped_icon_path);

    return 0;
}
