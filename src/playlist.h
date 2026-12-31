// The browser can be reused while audio is playing. Keep the directory open so
// removing an SD card cannot redirect an old queue to a different mount.
static void queue_clear(void) {
    if (queue.dir >= 0)
        close(queue.dir);
    queue.dir = -1;
    queue.count = queue.index = 0;
    requested_track = -1;
}
static void queue_capture(void) {
    queue_clear();
    queue.dir = open(path, O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_RDONLY);
    if (queue.dir < 0)
        return;
    queue.recordings = kind == 6;
    for (int i = 0; i < nf; i++) {
        if (folder[i] || !music_file(files[i]))
            continue;
        if (i == sel)
            queue.index = queue.count;
        queue.row[queue.count] = i;
        copy_text(queue.name[queue.count], sizeof queue.name[0], files[i]);
        queue.count++;
    }
}
static int next_song(int dir, int automatic) {
    int n = queue.count;
    if (!n || (automatic && queue.recordings))
        return -1;
    if (automatic && winamp && repeat_mode == 1)
        return queue.index;
    if (winamp && shuffle_on && dir > 0 && n > 1)
        return (queue.index + 1 + rand() % (n - 1)) % n;
    int next = queue.index + dir;
    if (automatic && next == n && !(winamp && repeat_mode == 2))
        return -1;
    return (next + n) % n;
}
static int play_index(int index) {
    if (index < 0 || index >= queue.count || queue.dir < 0)
        return 0;
    const char *name = queue.name[index];
    int fd = openat(queue.dir, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    struct stat st;
    if (fd < 0)
        return 0;
    pid_t p = fstat(fd, &st) || !S_ISREG(st.st_mode) ? -1 : player_start(fd, name, 0);
    close(fd);
    if (p < 0)
        return 0;
    queue.index = index;
    if (page == AUDIO && depth && stack[depth-1][0] == FILES) {
        int i = queue.row[index];
        if (i < nf && !strcmp(files[i], name))
            stack[depth-1][1] = i;
    }
    audio_pid = p;
    busy_audio_stop = 0;
    return 1;
}
static void skip_song(int direction) {
    if (busy_audio_stop || audio_pid <= 0)
        return;
    if (progress.video) {
        if (page != AUDIO || !depth || stack[depth-1][0] != FILES)
            return;
        requested_track = adjacent_media(stack[depth-1][1], direction, 1);
    } else {
        requested_track = next_song(direction, 0);
    }
    if (requested_track >= 0) {
        busy_audio_stop = 1;
        kill(audio_pid, SIGINT);
    }
}
static void player_control(char k) {
    if (play_fd < 0 || busy_audio_stop)
        return;
    if (k == '#' || k == '*' || k == '4' || k == '6') {
        skip_song(k == '*' || k == '4' ? -1 : 1);
        return;
    }
    if (k == 'U' || k == 'D') {
        int v = level + (k == 'U' ? 1 : -1);
        if (v < 1 || v > 5) return;
        level = v;
        if (real) media_volume(level);
        save();
        k = '0' + level;
    } else if (k == 'o' || k == 'g')
        k = 'p';
    else if (k != 'L' && k != 'R')
        return;
    send(play_fd, &k, 1, MSG_DONTWAIT | MSG_NOSIGNAL);
}
