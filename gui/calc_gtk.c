#include "calc.h"
#include <gtk/gtk.h>

static GtkWidget *g_entry;
static GtkTextBuffer *g_buf;

static void append_text(const char *txt) {
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(g_buf, &end);
    gtk_text_buffer_insert(g_buf, &end, txt, -1);
}

static void on_eval(GtkWidget *w, gpointer data) {
    (void)w; (void)data;
    const char *in = gtk_entry_get_text(GTK_ENTRY(g_entry));
    if (!in || !*in) return;
    char line[MAXLINE]; snprintf(line, sizeof(line), "%s", in);

    append_text("> "); append_text(in); append_text("\n");
    calc_capture_start();
    run_line(line);
    char *out = calc_capture_stop();
    append_text(out);
    free(out);
    gtk_entry_set_text(GTK_ENTRY(g_entry), "");
}

int main(int argc, char **argv) {
    calc_init();
    gtk_init(&argc, &argv);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "calc-pro — Scientific Calculator");
    gtk_window_set_default_size(GTK_WINDOW(win), 760, 520);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);
    gtk_container_add(GTK_CONTAINER(win), vbox);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *tv = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv), TRUE);
    g_buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
    gtk_container_add(GTK_CONTAINER(scroll), tv);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    g_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(g_entry), "Enter expression or command (e.g. (3+4i)^2, symdiff sin(x^2), 50!)...");
    g_signal_connect(g_entry, "activate", G_CALLBACK(on_eval), NULL);

    GtkWidget *btn = gtk_button_new_with_label("Evaluate");
    g_signal_connect(btn, "clicked", G_CALLBACK(on_eval), NULL);

    gtk_box_pack_start(GTK_BOX(hbox), g_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);

    append_text("calc-pro GTK+3 GUI ready. Type 'help' for commands.\n");
    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}