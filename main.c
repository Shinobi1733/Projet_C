//#include <gtk/gtk.h>
//#include "ui.h"
/*
int main(int argc, char **argv) {
    GtkApplication *app = gtk_application_new("com.example.ProjetC", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(ui_activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
*/
#include <stdio.h>
#include <stdlib.h>

#include "stack.h"
#include "tree.h"
#include "list.h"
#include "queue.h"

int main(void) {
    stack *s= stack_new();
    int *p=malloc(sizeof(int));


    stack_free(s);
    return 0;
}