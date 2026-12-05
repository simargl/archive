//gcc dlauncher.c -o dlauncher `pkg-config --cflags --libs gtk+-3.0`

#include <gtk/gtk.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>

GtkWidget *window;
GtkIconView *icon_view;
GtkWidget *search_entry;

GtkListStore *liststore;
GtkTreeModelFilter *filter;

GPtrArray *command_cache = NULL;
GPtrArray *completion_list = NULL;

gint completion_index = -1;
gchar *last_completion_prefix = NULL;


/* icon lookup */

GdkPixbuf *resolve_icon_pixbuf(const char *icon_name) {
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    GtkIconInfo *info = gtk_icon_theme_lookup_icon(theme, icon_name, 48, GTK_ICON_LOOKUP_USE_BUILTIN);
    if (!info) return NULL;
    const char *path = gtk_icon_info_get_filename(info);
    if (!path) {
        g_object_unref(info);
        return NULL;
    }
    GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(path, 48, 48, TRUE, NULL);
    g_object_unref(info);
    return pix;
}


/* load commands for autocomplete */

void load_command_cache() {
    const char *dir_path = "/usr/bin";
    GDir *dir = g_dir_open(dir_path, 0, NULL);
    if (!dir) return;
    command_cache = g_ptr_array_new_with_free_func(g_free);
    const char *filename;
    while ((filename = g_dir_read_name(dir)) != NULL) {
        char *fullpath = g_build_filename(dir_path, filename, NULL);
        if (g_file_test(fullpath, G_FILE_TEST_IS_EXECUTABLE))
            g_ptr_array_add(command_cache, g_strdup(filename));
        g_free(fullpath);
    }
    g_dir_close(dir);
}


/* load desktop files */

void add_launchers() {
    const char *dir_path = "/usr/share/applications/";
    GDir *dir = g_dir_open(dir_path, 0, NULL);
    if (!dir) return;
    const char *filename;
    while ((filename = g_dir_read_name(dir)) != NULL) {
        if (!g_str_has_suffix(filename, ".desktop")) continue;
        char *filepath = g_build_filename(dir_path, filename, NULL);
        GKeyFile *kf = g_key_file_new();
        if (g_key_file_load_from_file(kf, filepath, G_KEY_FILE_NONE, NULL)) {
            if (g_key_file_get_boolean(kf, "Desktop Entry", "Hidden", NULL) ||
                    g_key_file_get_boolean(kf, "Desktop Entry", "NoDisplay", NULL))
                goto next;
            char *icon = g_key_file_get_string(kf, "Desktop Entry", "Icon", NULL);
            char *name = g_key_file_get_string(kf, "Desktop Entry", "Name", NULL);
            char *desc = g_key_file_get_string(kf, "Desktop Entry", "Comment", NULL);
            char *exec = g_key_file_get_string(kf, "Desktop Entry", "Exec", NULL);
            if (name && exec) {
                GdkPixbuf *pix = resolve_icon_pixbuf(icon ? icon : "application-x-executable");
                GtkTreeIter iter;
                gtk_list_store_append(liststore, &iter);
                gtk_list_store_set(liststore, &iter,
                                   0, pix,
                                   1, name,
                                   2, desc ? desc : "",
                                   3, exec,
                                   -1);
                if (pix) g_object_unref(pix);
            }
            g_free(icon);
            g_free(name);
            g_free(desc);
            g_free(exec);
        }
next:
        g_key_file_free(kf);
        g_free(filepath);
    }
    g_dir_close(dir);
}


/* autocomplete */

void rebuild_completion_list(const char *text) {
    if (completion_list)
        g_ptr_array_free(completion_list, TRUE);
    completion_list = g_ptr_array_new_with_free_func(g_free);
    completion_index = -1;
    if (!text || !*text || !command_cache) return;
    for (guint i = 0; i < command_cache->len; i++) {
        char *cmd = g_ptr_array_index(command_cache, i);
        if (g_ascii_strncasecmp(cmd, text, strlen(text)) == 0)
            g_ptr_array_add(completion_list, g_strdup(cmd));
    }
    g_free(last_completion_prefix);
    last_completion_prefix = g_strdup(text);
}


/* filter desktop entries */

gboolean filter_visible_func(GtkTreeModel *model, GtkTreeIter *iter, gpointer data) {
    const char *text = gtk_entry_get_text(GTK_ENTRY(search_entry));
    if (!text || !*text) return TRUE;
    char *name = NULL;
    gtk_tree_model_get(model, iter, 1, &name, -1);
    gboolean visible = g_strrstr(g_ascii_strdown(name, -1), g_ascii_strdown(text, -1)) != NULL;
    g_free(name);
    return visible;
}


/* remove %U %F etc */

char *clean_exec(const char *cmd) {
    char *clean = g_strdup(cmd);
    char *p = clean;
    char *q = clean;
    while (*p) {
        if (*p == '%' && g_ascii_isalpha(*(p + 1))) {
            p += 2;
            continue;
        }
        *q++ = *p++;
    }
    *q = 0;
    return clean;
}


/* launch */

void launch_command(const char *cmd) {
    if (!cmd || !*cmd) return;
    char *clean = clean_exec(cmd);
    gboolean ok = g_spawn_command_line_async(clean, NULL);
    if (!ok)
        g_print("launcher: spawn failed\n");
    g_free(clean);
}


/* search change */

void on_search_changed(GtkEntry *entry, gpointer data) {
    gtk_tree_model_filter_refilter(filter);
    completion_index = -1;
}


/* keyboard */

gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer data) {
    const char *text = gtk_entry_get_text(GTK_ENTRY(search_entry));
    if (event->keyval == GDK_KEY_Escape) {
        gtk_main_quit();
        return TRUE;
    }
    if (event->keyval == GDK_KEY_Tab) {
        if (!last_completion_prefix || g_strcmp0(last_completion_prefix, text) != 0)
            rebuild_completion_list(text);
        if (completion_list && completion_list->len > 0) {
            completion_index++;
            if (completion_index >= completion_list->len)
                completion_index = 0;
            const char *suggestion = g_ptr_array_index(completion_list, completion_index);
            gtk_entry_set_text(GTK_ENTRY(search_entry), suggestion);
            gtk_editable_set_position(GTK_EDITABLE(search_entry), -1);
        }
        return TRUE;
    }
    if (event->keyval == GDK_KEY_Return || event->keyval == GDK_KEY_KP_Enter) {
        GtkTreeModel *model = GTK_TREE_MODEL(filter);
        GtkTreeIter iter;
        gboolean launched = FALSE;
        GList *items = gtk_icon_view_get_selected_items(icon_view);
        if (items) { // something is selected
            GtkTreePath *path = items->data;
            if (gtk_tree_model_get_iter(model, &iter, path)) {
                char *exec = NULL;
                gtk_tree_model_get(model, &iter, 3, &exec, -1);
                if (exec) {
                    launch_command(exec);
                    g_free(exec);
                    launched = TRUE;
                }
            }
            g_list_free_full(items, (GDestroyNotify)gtk_tree_path_free);
        } else { // nothing selected -> use first visible item
            GtkTreeIter iter;
            gboolean valid = gtk_tree_model_get_iter_first(model, &iter);
            if (valid) {
                char *exec = NULL;
                gtk_tree_model_get(model, &iter, 3, &exec, -1);
                if (exec) {
                    launch_command(exec);
                    g_free(exec);
                    launched = TRUE;
                }
            }
        }
        // fallback: if still nothing launched, run text from entry
        if (!launched) {
            const char *text = gtk_entry_get_text(GTK_ENTRY(search_entry));
            if (text && *text) {
                launch_command(text);
            }
        }
        gtk_main_quit();
        return TRUE;
    }
    return FALSE;
}

/* -------- FIX: mouse activation ------------------- */

void on_item_activated(GtkIconView *view,
                       GtkTreePath *path,
                       gpointer data) {
    GtkTreeIter iter;
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(filter), &iter, path)) {
        char *cmd = NULL;
        gtk_tree_model_get(GTK_TREE_MODEL(filter), &iter, 3, &cmd, -1);
        if (cmd) {
            launch_command(cmd);
            g_free(cmd);
        }
    }
    gtk_main_quit();
}

gboolean on_focus_out(GtkWidget *widget, GdkEvent *event, gpointer data) {
    gtk_main_quit();
    return FALSE;
}


static void on_logout_clicked(GtkWidget *button, gpointer data) {
    g_spawn_command_line_async("wmlogout", NULL);
    gtk_main_quit();
}

static gboolean widget_is_logout_button(GtkWidget *w) {
    return GTK_IS_BUTTON(w) &&
           g_strcmp0(gtk_widget_get_tooltip_text(w), "Logout") == 0;
}

/* main */

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    load_command_cache();
    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "Dlauncher");
    gtk_window_set_default_size(GTK_WINDOW(window), 750, 600);
    gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(window), TRUE);
    //gtk_window_move(GTK_WINDOW(window), 50, 2);
    gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);
    /*GdkScreen *screen = gdk_screen_get_default();
    int screen_width = gdk_screen_get_width(screen);
    int screen_height = gdk_screen_get_height(screen);
    gint window_width, window_height;
    gtk_window_get_size(GTK_WINDOW(window), &window_width, &window_height);
    gtk_window_move(GTK_WINDOW(window), 0, screen_height - window_height - 30);*/
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(window, "key-press-event", G_CALLBACK(on_key_press), NULL);
    g_signal_connect(window, "focus-out-event",
                     G_CALLBACK(on_focus_out), NULL);
    liststore = gtk_list_store_new(4,
                                   GDK_TYPE_PIXBUF,
                                   G_TYPE_STRING,
                                   G_TYPE_STRING,
                                   G_TYPE_STRING);
    filter = GTK_TREE_MODEL_FILTER(gtk_tree_model_filter_new(GTK_TREE_MODEL(liststore), NULL));
    gtk_tree_model_filter_set_visible_func(filter, filter_visible_func, NULL, NULL);
    icon_view = GTK_ICON_VIEW(gtk_icon_view_new_with_model(GTK_TREE_MODEL(filter)));
    gtk_icon_view_set_pixbuf_column(icon_view, 0);
    gtk_icon_view_set_text_column(icon_view, 1);
    gtk_icon_view_set_tooltip_column(icon_view, 2);
    gtk_icon_view_set_selection_mode(icon_view, GTK_SELECTION_SINGLE);
    gtk_icon_view_set_columns(icon_view, 5);
    gtk_icon_view_set_item_width(icon_view, 80);
    gtk_icon_view_set_item_padding(icon_view, 5);
    gtk_icon_view_set_row_spacing(icon_view, 10);
    gtk_icon_view_set_column_spacing(icon_view, 8);
    gtk_icon_view_set_activate_on_single_click(icon_view, TRUE);
    search_entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(search_entry), "Search applications...");
    g_signal_connect(icon_view, "item-activated",
                     G_CALLBACK(on_item_activated), NULL);
    g_signal_connect(search_entry, "changed", G_CALLBACK(on_search_changed), NULL);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), GTK_WIDGET(icon_view));
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *logout_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_halign(logout_box, GTK_ALIGN_END);
    GtkWidget *logout_img =
        gtk_image_new_from_icon_name("gnome-session-logout",
                                     GTK_ICON_SIZE_BUTTON);
    GtkWidget *logout_btn = gtk_button_new();
    gtk_button_set_image(GTK_BUTTON(logout_btn), logout_img);
    gtk_button_set_relief(GTK_BUTTON(logout_btn), GTK_RELIEF_NONE);
    gtk_widget_set_tooltip_text(logout_btn, "Logout");
    g_signal_connect(logout_btn, "clicked",
                     G_CALLBACK(on_logout_clicked), NULL);
    gtk_box_pack_end(GTK_BOX(logout_box),
                     logout_btn, FALSE, FALSE, 0);
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 5);
    gtk_box_pack_start(GTK_BOX(hbox), search_entry, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hbox), logout_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(window), vbox);
    add_launchers();
    gtk_widget_show_all(window);
    gtk_window_present(GTK_WINDOW(window));
    gtk_widget_grab_focus(search_entry);
    gtk_main();
    return 0;
}
