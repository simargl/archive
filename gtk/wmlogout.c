#include <gtk/gtk.h>
#include <stdlib.h>

static void on_button_clicked(GtkWidget *button, gpointer data) {
    const char *name = (const char *)data;
    // Define commands corresponding to each button
    const char *commands[] = {
        NULL,
        "killall X & killall Xorg & killall Xorg.bin & killall labwc & killall sway & killall weston &",
        "wmreboot &",
        "wmpoweroff &",
        "pm-suspend &"
    };

    const char *labels[] = {"Cancel", "Logout", "Reboot", "Poweroff", "Suspend"};
    int index = -1;
    for (int i = 0; i < 5; i++) {
        if (g_strcmp0(name, labels[i]) == 0) {
            index = i;
            break;
        }
    }

    if (index == -1) return; // safety check

    g_print("Button %s clicked\n", name);
    if (commands[index] != NULL) {
        system(commands[index]);
        // Exit after command
        gtk_main_quit();
    } else if (g_strcmp0(name, "Cancel") == 0) {
        gtk_main_quit();
    }
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    if (event->keyval == GDK_KEY_Escape) {
        gtk_main_quit();
        return TRUE; // Event handled
    }
    return FALSE; // Event not handled
}

int main(int argc, char *argv[]) {
    GtkWidget *window;
    GtkWidget *grid;
    GtkWidget *buttons[5];
    const char *button_labels[5] = {"Cancel", "Logout", "Reboot", "Poweroff", "Suspend"};

    gtk_init(&argc, &argv);

    // Create a new top-level window
    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);

    // Remove titlebar and make full screen
    gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
    gtk_window_fullscreen(GTK_WINDOW(window));

    // Connect key press event to handle ESC
    g_signal_connect(window, "key-press-event", G_CALLBACK(on_key_press), NULL);

    // Create a grid to hold buttons
    grid = gtk_grid_new();
    gtk_container_add(GTK_CONTAINER(window), grid);

    // Set spacing and alignment
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 20);

    // Create and add buttons
    for (int i = 0; i < 5; i++) {
        buttons[i] = gtk_button_new_with_label(button_labels[i]);
        // Set size for square buttons
        gtk_widget_set_size_request(buttons[i], 100, 100); // 100x100 pixels
        g_signal_connect(buttons[i], "clicked", G_CALLBACK(on_button_clicked), (gpointer)button_labels[i]);
        gtk_grid_attach(GTK_GRID(grid), buttons[i], i, 0, 1, 1);
    }

    // Center the grid
    gtk_widget_set_halign(grid, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(grid, GTK_ALIGN_CENTER);

    // Show all widgets
    gtk_widget_show_all(window);

    // Connect the destroy signal
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    gtk_main();

    return 0;
}
