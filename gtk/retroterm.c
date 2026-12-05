// gcc -o retroterm retroterm.c `pkg-config --cflags --libs gtk+-3.0 vte-2.91`
#include <gtk/gtk.h>
#include <vte/vte.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <termios.h>
#include <sys/types.h>
typedef struct {
    GtkWidget* window;
    GtkWidget* notebook;
} AppData;
/* -------------------------------------------------- */
/* Solarized Dark                                    */
/* -------------------------------------------------- */
void apply_solarized_dark(VteTerminal* term) {
    GdkRGBA bg, fg;
    gdk_rgba_parse(&bg, "#002b36");
    gdk_rgba_parse(&fg, "#839496");
    GdkRGBA palette[16];
    const gchar* colors[] = {
        "#073642", "#dc322f", "#859900", "#b58900",
        "#268bd2", "#d33682", "#2aa198", "#eee8d5",
        "#545454", "#cb4b16", "#586e75", "#657b83",
        "#839496", "#6c71c4", "#93a1a1", "#fdf6e3"
    };
    for (int i = 0; i < 16; i++)
        gdk_rgba_parse(&palette[i], colors[i]);
    vte_terminal_set_colors(term, &fg, &bg, palette, 16);
}
/* -------------------------------------------------- */
/* Nord                                               */
/* -------------------------------------------------- */
void apply_nord_theme(VteTerminal* term) {
    GdkRGBA bg, fg;
    gdk_rgba_parse(&bg, "#2E3440"); // Nord background
    gdk_rgba_parse(&fg, "#D8DEE9"); // Nord foreground
    GdkRGBA palette[16];
    const gchar* colors[] = {
        "#3B4252", // Polar Night 1
        "#BF616A", // Red
        "#A3BE8C", // Green
        "#EBCB8B", // Yellow
        "#81A1C1", // Blue
        "#B48EAD", // Purple
        "#88C0D0", // Cyan
        "#E5E9F0", // Light gray
        "#2E3440", // Nord background (duplicate for reference)
        "#BF616A", // Red
        "#4C566A", // Darker gray
        "#D8DEE9", // Nord foreground
        "#D8DEE9", // Nord foreground (for bright text)
        "#81A1C1", // Blue accent
        "#A3BE8C", // Green accent
        "#EBCB8B"  // Yellow accent
    };
    for (int i = 0; i < 16; i++)
        gdk_rgba_parse(&palette[i], colors[i]);
    vte_terminal_set_colors(term, &fg, &bg, palette, 16);
}
/* -------------------------------------------------- */
/* Dracula                                            */
/* -------------------------------------------------- */
void apply_dracula_theme(VteTerminal* term) {
    GdkRGBA bg, fg;
    gdk_rgba_parse(&bg, "#282a36"); // Dracula background
    gdk_rgba_parse(&fg, "#f8f8f2"); // Dracula foreground
    GdkRGBA palette[16];
    const gchar* colors[] = {
        "#000000", // Black
        "#ff5555", // Red
        "#50fa7b", // Green
        "#f1fa8c", // Yellow
        "#bd93f9", // Blue
        "#ff79c6", // Magenta
        "#8be9fd", // Cyan
        "#bbbbbb", // Light gray
        "#44475a", // Dark gray
        "#ff5555", // Bright Red
        "#50fa7b", // Bright Green
        "#f1fa8c", // Bright Yellow
        "#bd93f9", // Bright Blue
        "#ff79c6", // Bright Magenta
        "#8be9fd", // Bright Cyan
        "#f8f8f2"  // Bright white (foreground)
    };
    for (int i = 0; i < 16; i++)
        gdk_rgba_parse(&palette[i], colors[i]);
    vte_terminal_set_colors(term, &fg, &bg, palette, 16);
}
/* -------------------------------------------------- */
/* Helpers                                            */
/* -------------------------------------------------- */
void update_tab_visibility(AppData* app) {
    int pages = gtk_notebook_get_n_pages(GTK_NOTEBOOK(app->notebook));
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(app->notebook), pages > 1);
}
gboolean confirm_dialog(GtkWindow* parent, const char* msg) {
    GtkWidget* dialog =
        gtk_message_dialog_new(parent,
                               GTK_DIALOG_MODAL,
                               GTK_MESSAGE_WARNING,
                               GTK_BUTTONS_YES_NO,
                               "%s", msg);
    gint res = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    return (res == GTK_RESPONSE_YES);
}
/* -------------------------------------------------- */
/* Process detection (WORKS WITH VTE 0.42.5)        */
/* -------------------------------------------------- */
gboolean terminal_has_running_process(VteTerminal* term) {
    GPid shell_pid = GPOINTER_TO_INT(
                         g_object_get_data(G_OBJECT(term), "shell-pid"));
    if (shell_pid <= 0)
        return FALSE;
    VtePty* pty = vte_terminal_get_pty(term);
    if (!pty)
        return FALSE;
    int fd = vte_pty_get_fd(pty);
    if (fd < 0)
        return FALSE;
    pid_t fg_pgrp = tcgetpgrp(fd);
    pid_t shell_pgrp = getpgid(shell_pid);
    if (fg_pgrp == -1 || shell_pgrp == -1)
        return FALSE;
    /* If foreground process group differs from shell,
       something like htop/vim is running */
    if (fg_pgrp != shell_pgrp)
        return TRUE;
    return FALSE;
}
/* -------------------------------------------------- */
/* Tab title update                                  */
/* -------------------------------------------------- */
void update_tab_title(VteTerminal* term, gpointer user_data) {
    GtkWidget* label = GTK_WIDGET(user_data);
    const char* title = vte_terminal_get_window_title(term);
    if (title && strlen(title) > 0)
        gtk_label_set_text(GTK_LABEL(label), title);
}
/* -------------------------------------------------- */
/* Close tab logic                                   */
/* -------------------------------------------------- */
void close_tab_page(AppData* app, GtkWidget* page) {
    GtkWidget* term_widget =
        g_object_get_data(G_OBJECT(page), "terminal");
    if (!term_widget)
        term_widget = page;
    if (VTE_IS_TERMINAL(term_widget)) {
        if (terminal_has_running_process(
                    VTE_TERMINAL(term_widget))) {
            if (!confirm_dialog(GTK_WINDOW(app->window),
                                "A process is still running.\nClose this tab?"))
                return;
        }
    }
    int page_num =
        gtk_notebook_page_num(GTK_NOTEBOOK(app->notebook), page);
    if (page_num != -1)
        gtk_notebook_remove_page(GTK_NOTEBOOK(app->notebook), page_num);
    if (gtk_notebook_get_n_pages(GTK_NOTEBOOK(app->notebook)) == 0)
        gtk_main_quit();
    update_tab_visibility(app);
}
/* -------------------------------------------------- */
void close_tab_clicked(GtkWidget* btn, gpointer data) {
    GtkWidget* page = GTK_WIDGET(data);
    AppData* app = g_object_get_data(G_OBJECT(page), "app");
    close_tab_page(app, page);
}
void toggle_fullscreen(GtkWidget* menu_item, gpointer user_data) {
    GtkWindow* window = GTK_WINDOW(user_data);
    static gboolean is_fullscreen = FALSE;
    if (!is_fullscreen) {
        gtk_window_fullscreen(window);
        is_fullscreen = TRUE;
    }
    else {
        gtk_window_unfullscreen(window);
        is_fullscreen = FALSE;
    }
}
/* -------------------------------------------------- */
/* Right click menu                                  */
/* -------------------------------------------------- */
void new_tab_cb(GtkWidget* w, gpointer data);
void close_tab_cb(GtkWidget* w, gpointer data);
gboolean terminal_button_press(GtkWidget* widget,
                               GdkEventButton* event,
                               gpointer data) {
    if (event->type == GDK_BUTTON_PRESS && event->button == 3) {
        AppData* app = data;
        GtkWidget* menu = gtk_menu_new();
        GtkWidget* new_tab = gtk_menu_item_new_with_label("New Tab");
        GtkWidget* close_tab = gtk_menu_item_new_with_label("Close Tab");
        GtkWidget* sep1 = gtk_separator_menu_item_new();
        GtkWidget* fullscreen = gtk_menu_item_new_with_label("Full Screen");
        GtkWidget* sep2 = gtk_separator_menu_item_new();
        GtkWidget* copy = gtk_menu_item_new_with_label("Copy");
        GtkWidget* paste = gtk_menu_item_new_with_label("Paste");
        g_signal_connect(new_tab, "activate",
                         G_CALLBACK(new_tab_cb), app);
        g_signal_connect(close_tab, "activate",
                         G_CALLBACK(close_tab_cb), app);
        g_signal_connect(fullscreen, "activate",
                         G_CALLBACK(toggle_fullscreen), app->window);
        g_signal_connect_swapped(copy, "activate",
                                 G_CALLBACK(vte_terminal_copy_clipboard),
                                 widget);
        g_signal_connect_swapped(paste, "activate",
                                 G_CALLBACK(vte_terminal_paste_clipboard),
                                 widget);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), new_tab);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), close_tab);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), sep1);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), fullscreen);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), sep2);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), copy);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), paste);
        gtk_widget_show_all(menu);
        gtk_menu_popup(GTK_MENU(menu),
                       NULL, NULL, NULL, NULL,
                       event->button,
                       event->time);
        return TRUE;
    }
    return FALSE;
}
/* -------------------------------------------------- */
/* Create terminal tab                               */
/* -------------------------------------------------- */
GtkWidget* create_terminal_tab(AppData* app) {
    GtkWidget* hbox_term = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    VteTerminal* term = VTE_TERMINAL(vte_terminal_new());
    gtk_widget_set_hexpand(GTK_WIDGET(term), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(term), TRUE);
    vte_terminal_set_scrollback_lines(term, -1);
    PangoFontDescription* font =
        pango_font_description_from_string("Consolas 14");
    vte_terminal_set_font(term, font);
    pango_font_description_free(font);
    vte_terminal_set_cursor_blink_mode(term,
                                       VTE_CURSOR_BLINK_OFF);
    apply_solarized_dark(term);
    char* argv[] = { "/bin/bash", NULL };
    GPid child_pid = 0;
    vte_terminal_spawn_sync(term,
                            VTE_PTY_DEFAULT,
                            NULL,
                            argv,
                            NULL,
                            G_SPAWN_DEFAULT,
                            NULL, NULL,
                            &child_pid,
                            NULL,
                            NULL);
    /* Store shell PID */
    g_object_set_data(G_OBJECT(term),
                      "shell-pid",
                      GINT_TO_POINTER(child_pid));
    GtkWidget* hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget* label = gtk_label_new("Terminal");
    GtkWidget* close_btn = gtk_button_new_with_label("×");
    gtk_button_set_relief(GTK_BUTTON(close_btn),
                          GTK_RELIEF_NONE);
    gtk_box_pack_start(GTK_BOX(hbox), label, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), close_btn, FALSE, FALSE, 0);
    gtk_widget_show_all(hbox);
    GtkAdjustment* vadj =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(term));
    GtkWidget* scrollbar =
        gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL, vadj);
    gtk_box_pack_start(GTK_BOX(hbox_term),
                       GTK_WIDGET(term),
                       TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox_term),
                       scrollbar,
                       FALSE, FALSE, 0);
    int page =
        gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook),
                                 GTK_WIDGET(hbox_term), hbox);
    gtk_widget_show_all(hbox_term);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook), page);
    gtk_widget_grab_focus(GTK_WIDGET(term));
    g_signal_connect(term, "window-title-changed",
                     G_CALLBACK(update_tab_title), label);
    g_signal_connect(term, "button-press-event",
                     G_CALLBACK(terminal_button_press), app);
    g_object_set_data(G_OBJECT(hbox_term),
                      "terminal",
                      term);
    g_object_set_data(G_OBJECT(hbox_term),
                      "app",
                      app);
    g_signal_connect(close_btn,
                     "clicked",
                     G_CALLBACK(close_tab_clicked),
                     hbox_term);
    update_tab_visibility(app);
    return GTK_WIDGET(hbox_term);
}
/* -------------------------------------------------- */
void new_tab_cb(GtkWidget* w, gpointer data) {
    create_terminal_tab((AppData*)data);
}
void close_tab_cb(GtkWidget* w, gpointer data) {
    AppData* app = data;
    int page =
        gtk_notebook_get_current_page(GTK_NOTEBOOK(app->notebook));
    if (page == -1)
        return;
    GtkWidget* child =
        gtk_notebook_get_nth_page(GTK_NOTEBOOK(app->notebook), page);
    close_tab_page(app, child);
}
/* -------------------------------------------------- */
/* Window close                                      */
/* -------------------------------------------------- */
gboolean on_window_delete(GtkWidget* widget,
                          GdkEvent* event,
                          gpointer data) {
    AppData* app = data;
    int pages =
        gtk_notebook_get_n_pages(GTK_NOTEBOOK(app->notebook));
    for (int i = 0; i < pages; i++) {
        GtkWidget* child =
            gtk_notebook_get_nth_page(GTK_NOTEBOOK(app->notebook), i);
        GtkWidget* term_widget =
            g_object_get_data(G_OBJECT(child), "terminal");
        if (!term_widget)
            term_widget = child;
        if (VTE_IS_TERMINAL(term_widget)) {
            if (terminal_has_running_process(
                        VTE_TERMINAL(term_widget))) {
                if (!confirm_dialog(GTK_WINDOW(widget),
                                    "A process is still running.\nExit anyway?"))
                    return TRUE;
                break;
            }
        }
    }
    return FALSE;
}
/* -------------------------------------------------- */
/* Main                                              */
/* -------------------------------------------------- */
int main(int argc, char* argv[]) {
    gtk_init(&argc, &argv);
    AppData app;
    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "Terminal");
    gtk_window_set_icon_name(GTK_WINDOW(app.window), "terminal-tango");
    gtk_window_set_resizable(GTK_WINDOW(app.window), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(app.window), 820, 450);
    g_signal_connect(app.window, "delete-event",
                     G_CALLBACK(on_window_delete), &app);
    g_signal_connect(app.window, "destroy",
                     G_CALLBACK(gtk_main_quit), NULL);
    app.notebook = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(app.notebook), TRUE);
    gtk_container_add(GTK_CONTAINER(app.window), app.notebook);
    create_terminal_tab(&app);
    gtk_widget_show_all(app.window);
    gtk_main();
    return 0;
}
