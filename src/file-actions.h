// Capture the same selection as Bluetooth before go() changes the cursor.
static int delete_indices[128], delete_count;
static void begin_file_delete(void) {
    delete_count = 0;
    for (int i = 0; i < nf; i++)
        if (file_selected(i)) delete_indices[delete_count++] = i;
    if (delete_count) go(FILE_DELETE);
}
static void file_delete_screen(void) {
    header(tr("Удаление"), 0);
    selection(4, 62, 232, 211, 0);
    char label[80];
    center(120, 90, 1, INK, delete_count == 1 ? tr("Удалить файл?") : tr("Удалить выбранные?"));
    wrap(files[delete_indices[sel]], 123, 0, 210, 210, INK);
    if (delete_count > 1) {
        snprintf(label, sizeof label, "<  %d / %d  >", sel + 1, delete_count);
        center(120, 232, 0, INK, label);
    }
    center(120, 259, 0, INK, tr("Без восстановления"));
    soft("", tr("Удалить"), tr("Отмена"));
}
// Reopen each component without following symlinks. A card may have
// been unmounted or a directory replaced since the listing was drawn.
static int deletion_dir(const char *base) {
    size_t len = strlen(base);
    if (strncmp(path, base, len) || path[len] != '/') return -1;
    char copy[sizeof path];
    if (!copy_text(copy, sizeof copy, path + len + 1)) return -1;
    char *rest = copy, *part = strsep(&rest, "/");
    if (strcmp(part, "phone") && strcmp(part, "internal") && strcmp(part, "card")) return -1;
    int flags = O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC;
    int fd = open(base, flags);
    while (fd >= 0 && part) {
        int next = visible_name(part) ? openat(fd, part, flags) : -1;
        close(fd);
        fd = next;
        part = strsep(&rest, "/");
    }
    struct stat st;
    if (fd >= 0 && (fstat(fd, &st) || st.st_dev != folder_stat.st_dev ||
                    st.st_ino != folder_stat.st_ino)) {
        close(fd);
        return -1;
    }
    return fd;
}
static int unchanged_file(int fd, int i) {
    struct stat st, *old = &file_stat[i];
    return i < nf && !folder[i] && visible_name(files[i]) &&
           !fstatat(fd, files[i], &st, AT_SYMLINK_NOFOLLOW) && S_ISREG(st.st_mode) &&
           st.st_dev == old->st_dev && st.st_ino == old->st_ino && st.st_size == old->st_size &&
           st.st_ctim.tv_sec == old->st_ctim.tv_sec && st.st_ctim.tv_nsec == old->st_ctim.tv_nsec;
}
static int delete_files(const char *base) {
    int fd = deletion_dir(base);
    if (fd < 0) return -1;
    for (int i = 0; i < delete_count; i++) {
        if (!unchanged_file(fd, delete_indices[i])) {
            close(fd);
            return -1;
        }
    }
    int removed = 0;
    for (int i = 0; i < delete_count; i++) {
        int idx = delete_indices[i];
        if (unchanged_file(fd, idx) && !unlinkat(fd, files[idx], 0)) removed++;
    }
    close(fd);
    return removed;
}
static void finish_file_delete(void) {
    int removed = delete_files("/run");
    back();
    int cursor = sel;
    scan();
    sel = cursor < nf ? cursor : nf ? nf - 1 : 0;
    char label[96];
    if (removed < 0)
        info(tr("Список изменился.\nНичего не удалено"));
    else if (!removed)
        info(tr("Не удалось удалить"));
    else {
        snprintf(label, sizeof label, tr("Удалено: %d из %d"), removed, delete_count);
        info(label);
    }
}
