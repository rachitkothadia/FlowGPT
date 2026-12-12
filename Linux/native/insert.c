#include <atspi/atspi.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int budget = 350;

static gboolean has(AtspiAccessible *element, AtspiStateType state) {
    AtspiStateSet *states = atspi_accessible_get_state_set(element);
    if (!states) return FALSE;
    gboolean found = atspi_state_set_contains(states, state);
    g_object_unref(states);
    return found;
}

static AtspiAccessible *focused(AtspiAccessible *element, int depth) {
    if (budget-- <= 0 || depth > 18) return NULL;
    AtspiRole role = atspi_accessible_get_role(element, NULL);
    if (role == ATSPI_ROLE_PASSWORD_TEXT || has(element, ATSPI_STATE_DEFUNCT)) return NULL;
    if (has(element, ATSPI_STATE_FOCUSED) && has(element, ATSPI_STATE_EDITABLE) &&
        has(element, ATSPI_STATE_ENABLED) && has(element, ATSPI_STATE_SHOWING)) {
        return g_object_ref(element);
    }
    int children = atspi_accessible_get_child_count(element, NULL);
    for (int i=0; i<children && budget>0; i++) {
        AtspiAccessible *child = atspi_accessible_get_child_at_index(element, i, NULL);
        if (!child) continue;
        AtspiAccessible *result = focused(child, depth+1);
        g_object_unref(child);
        if (result) return result;
    }
    return NULL;
}

static AtspiAccessible *find_editor(guint own_pid) {
    AtspiAccessible *desktop = atspi_get_desktop(0);
    if (!desktop) return NULL;
    AtspiAccessible *editor = NULL;
    int apps = atspi_accessible_get_child_count(desktop, NULL);
    for (int i=0; i<apps && !editor; i++) {
        AtspiAccessible *app = atspi_accessible_get_child_at_index(desktop,i,NULL);
        if (!app) continue;
        guint pid = atspi_accessible_get_process_id(app,NULL);
        if (pid && pid!=own_pid) {
            int windows = atspi_accessible_get_child_count(app,NULL);
            for (int j=0; j<windows && !editor; j++) {
                AtspiAccessible *window = atspi_accessible_get_child_at_index(app,j,NULL);
                if (!window) continue;
                if (has(window,ATSPI_STATE_ACTIVE)) editor=focused(window,0);
                g_object_unref(window);
            }
        }
        g_object_unref(app);
    }
    g_object_unref(desktop);
    return editor;
}

int main(int argc, char **argv) {
    if (argc < 3 || (strcmp(argv[1],"capture") && strcmp(argv[1],"insert"))) return 2;
    gboolean writing = !strcmp(argv[1],"insert");
    if (writing && argc != 4) return 2;
    guint own_pid = (guint)g_ascii_strtoull(argv[2],NULL,10);
    if (atspi_init()!=0) return 2;
    atspi_set_timeout(250,250);
    AtspiAccessible *editor = find_editor(own_pid);
    if (!editor) return 2;
    AtspiText *text = atspi_accessible_get_text_iface(editor);
    AtspiEditableText *editable = atspi_accessible_get_editable_text_iface(editor);
    if (!text || !editable) return 2;
    int count = atspi_text_get_character_count(text,NULL);
    int caret = atspi_text_get_caret_offset(text,NULL);
    if (count<0 || count>200000 || caret<0 || caret>count || atspi_text_get_n_selections(text,NULL)!=0) return 2;
    gchar *value = atspi_text_get_text(text,0,count,NULL);
    guint pid = atspi_accessible_get_process_id(editor,NULL);
    if (!value || !pid || pid==own_pid || !ATSPI_OBJECT(editor)->path) return 2;
    // Only a hash leaves this process. It binds the target, text, and caret.
    gchar *snapshot = g_strdup_printf("%u:%s:%d:%s",pid,ATSPI_OBJECT(editor)->path,caret,value);
    gchar *token = g_compute_checksum_for_string(G_CHECKSUM_SHA256,snapshot,-1);
    g_free(snapshot);
    g_free(value);
    if (!writing) {
        puts(token);
        return 0;
    }
    if (strcmp(token,argv[3])) return 2;

    GString *input = g_string_new(NULL);
    char chunk[4096];
    size_t size;
    while ((size=fread(chunk,1,sizeof(chunk),stdin))>0) {
        if (input->len+size>1024*1024) return 2;
        g_string_append_len(input,chunk,(gssize)size);
    }
    if (!input->len || !g_utf8_validate(input->str,(gssize)input->len,NULL) ||
        !has(editor,ATSPI_STATE_FOCUSED) || !has(editor,ATSPI_STATE_EDITABLE)) return 2;
    GError *error = NULL;
    // Never simulate a keypress or use the clipboard to write into an external app.
    gboolean inserted = atspi_editable_text_insert_text(editable,caret,input->str,(gint)input->len,&error);
    return inserted && !error ? 0 : 3;
}
