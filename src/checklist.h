#pragma once
// Independent storage keeps the list intact if the shell is rolled back.
#define TODO_PATH SYM_DATA ".todo"
enum { TODO_LIMIT = 48 };
struct todo_list {
    int size;
    struct { int done; char label[sizeof entry]; } rows[TODO_LIMIT];
};
static struct todo_list todos;
static int todo_done(void) {
    int n = 0;
    for (int i = 0; i < todos.size; i++) n += todos.rows[i].done;
    return n;
}
static int todo_read(void) {
    if (!real) return 1;
    FILE *f = fopen(TODO_PATH, "r");
    if (!f && errno != ENOENT) return 0;
    struct todo_list list = {0};
    if (f) {
        char line[sizeof entry + 4];
        while (fgets(line, sizeof line, f)) {
            size_t n = strlen(line);
            if (list.size == TODO_LIMIT || n < 4 || n > sizeof entry + 2 ||
                (line[0] != '0' && line[0] != '1') || line[1] != '\t' || line[n-1] != '\n') {
                fclose(f);
                return 0;
            }
            line[n-1] = 0;
            list.rows[list.size].done = line[0] == '1';
            copy_text(list.rows[list.size].label, sizeof list.rows[0].label, line+2);
            list.size++;
        }
        int failed = ferror(f);
        fclose(f);
        if (failed) return 0;
    }
    todos = list;
    return 1;
}
static int todo_commit(const struct todo_list *list) {
    if (real) {
        FILE *f = fopen(TODO_PATH ".new", "w");
        if (!f) goto error;
        for (int i = 0; i < list->size; i++)
            fprintf(f, "%d\t%s\n", list->rows[i].done, list->rows[i].label);
        int failed = ferror(f) || fflush(f) || fsync(fileno(f));
        if (fclose(f) || failed || rename(TODO_PATH ".new", TODO_PATH)) {
            unlink(TODO_PATH ".new");
            goto error;
        }
    }
    todos = *list;
    return 1;
error:
    info(tr("Список не сохранён"));
    return 0;
}
static void todo_finish(void) {
    if (!entry[strspn(entry, " \t\r\n")]) { info(tr("Введите текст")); return; }
    struct todo_list list = todos;
    int pos = replace_entry;
    if (pos < 0) {
        if (list.size == TODO_LIMIT) { info(tr("Список заполнен")); return; }
        pos = list.size++;
        list.rows[pos].done = 0;
    }
    copy_text(list.rows[pos].label, sizeof list.rows[pos].label, entry);
    if (todo_commit(&list)) {
        back();
        sel = pos;
    }
}
static void todo_key(char k) {
    if (k == 'r') { back(); return; }
    if (k == 'e') { home(); return; }
    if (page == TODO_DELETE || page == TODO_CLEAR) {
        if (k != 'o') return;
        int all = page == TODO_CLEAR;
        back();
        struct todo_list list = {0};
        for (int i = 0; i < todos.size; i++)
            if (!(all ? todos.rows[i].done : i == sel))
                list.rows[list.size++] = todos.rows[i];
        if (todo_commit(&list) && sel >= todos.size)
            sel = todos.size ? todos.size - 1 : 0;
        return;
    }
    int n = todos.size;
    if (k == '#' || (k == 'o' && !n)) {
        if (n == TODO_LIMIT) info(tr("Список заполнен"));
        else edit(EDIT_TODO);
    } else if (k == '0') {
        if (todo_done()) go(TODO_CLEAR);
        else info(tr("Нет выполненных дел"));
    } else if (n) {
        if (k == 'o') {
            struct todo_list list = todos;
            list.rows[sel].done ^= 1;
            todo_commit(&list);
        } else if (k == 'E') {
            int i = sel;
            edit(EDIT_TODO);
            replace_entry = i;
            copy_text(entry, sizeof entry, todos.rows[i].label);
        } else if (k == 'X') go(TODO_DELETE);
        else if (k == 'U' || k == 'D') sel = (sel + (k == 'U' ? n-1 : 1)) % n;
        else if (k == 'L') sel = sel > 4 ? sel-5 : 0;
        else if (k == 'R') sel = sel+5 < n ? sel+5 : n-1;
    }
}
static void todo_screen(void) {
    int n = todos.size, done = todo_done();
    char buf[sizeof entry + 4];
    if (page != TODO_LIST) {
        header(tr("Список дел"), 0);
        selection(4, 70, 232, 194, 0);
        if (page == TODO_CLEAR) {
            center(120, 140, 1, INK, tr("Удалить выполненные?"));
            snprintf(buf, sizeof buf, tr("%d из %d"), done, n);
            center(120, 182, 3, INK, buf);
        } else {
            center(120, 100, 2, INK, tr("Удалить дело?"));
            wrap(todos.rows[stack[depth-1][1]].label, 134, 1, 210, 246, INK);
        }
        soft("", tr("Да"), tr("Отмена"));
        return;
    }
    snprintf(buf, sizeof buf, tr("Список дел  %d/%d"), done, n);
    header(n ? buf : tr("Список дел"), 0);
    if (!n) {
        icon(19, 120, 123, 54);
        center(120, 187, 2, WHITE, tr("Список пуст"));
        center(120, 218, 1, WHITE, tr("Нажмите # или ОК"));
        soft("", tr("Создать"), tr("Назад"));
        return;
    }
    box(6, 53, 228, 3, WHITE, 80);
    box(6, 53, 228 * done / n, 3, 0x71eeae, 255);
    int first = sel < 5 ? 0 : sel - 4;
    for (int i = first; i < n && i < first + 5; i++) {
        int y = 62 + (i-first)*40;
        int checked = todos.rows[i].done;
        unsigned ink = sel == i ? INK : WHITE;
        if (sel == i) selection(3, y, 227, 39, 0);
        box(11, y+10, 18, 18, ink, 230);
        box(13, y+12, 14, 14, checked ? 0x087243 : sel == i ? 0xd2f6ff : NAVY, 255);
        if (checked) {
            for (int j = 0; j < 4; j++) box(14+j, y+18+j, 2, 3, WHITE, 255);
            for (int j = 0; j < 8; j++) box(17+j, y+21-j, 2, 3, WHITE, 255);
        }
        const char *s = todos.rows[i].label;
        if (width(1, s) > 188) {
            const char *p = s;
            int w = 0;
            while (*p && w < 158) w += glyph(1, &p)->advance;
            snprintf(buf, sizeof buf, "%.*s…", (int)(p-s), s);
            s = buf;
        }
        text(37, y+25, 1, ink, s);
    }
    if (n > 5) {
        box(233, 62, 3, 199, WHITE, 85);
        box(232, 62+sel*199/n, 5, 199/n, WHITE, 255);
    }
    center(120, 282, 0, WHITE, done ? tr("# Добавить   0 Убрать готовые") : tr("# Добавить"));
    soft("", todos.rows[sel].done ? tr("Снять") : tr("Готово"), tr("Назад"));
}
