struct sim_slot {
    int card, reg, csq, online, bars;
    char network[56], label[80];
};
static struct sim_slot slots[2];

static const char *card_name(int card) {
    switch (card) {
    case 1: return tr("SIM готова");
    case 2: return tr("Нужен PIN");
    case 3: return tr("Нужен PUK");
    case 4: return tr("Нет карты");
    default: return tr("Поиск SIM");
    }
}
static void slot_read(int index, FILE *file) {
    struct sim_slot *s = &slots[index];
    *s = (struct sim_slot){.csq = 99};
    char op[48] = "", line[80];
    if (file && fgets(line, sizeof line, file) &&
        sscanf(line, "%d%d%d", &s->card, &s->reg, &s->csq) == 3) {
        if (fgets(op, sizeof op, file))
            op[strcspn(op, "\r\n")] = 0;
        s->online = s->card == 1 && (s->reg == 1 || s->reg == 5);
        if (s->online && s->csq >= 0 && s->csq <= 31)
            s->bars = 1 + s->csq * 4 / 31;
    } else
        *s = (struct sim_slot){.csq = 99};
    if (!strcmp(op, "25020"))
        copy_text(op, sizeof op, "Tele2");
    else if (!strcmp(op, "25099") || !strcmp(op, "25028"))
        copy_text(op, sizeof op, tr("Билайн"));
    const char *name = s->online     ? (*op ? op : tr("В сети"))
                       : s->card != 1 ? card_name(s->card)
                       : s->reg == 2  ? tr("Поиск сети")
                       : s->reg == 3  ? tr("Отказ сети")
                                      : tr("Нет сети");
    snprintf(s->network, sizeof s->network, "%s", name);
    snprintf(s->label, sizeof s->label, "SIM%d  %s", index + 1, name);
}
static void cellular(void) {
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(i ? "/run/cell2" : "/run/cell", "r");
        slot_read(i, f);
        if (f)
            fclose(f);
    }
}
static void standby_slots(void) {
    int x = SE && page == HOME ? 47 : 4;
    for (int i = 0; i < 2; i++) {
        const struct sim_slot *s = &slots[i];
        int y = (SE && page == HOME ? 47 : 67) + 21 * i;
        for (int j = 0; j < 5; j++) {
            int h = 3 + j * 2;
            box(x + 4 * j, y - h, 3, h, WHITE, j < s->bars ? 255 : 70);
        }
        int limit = SE && page == HOME ? 160 : 111;
        char short_label[48];
        snprintf(short_label, sizeof short_label, "SIM%d  %s", i + 1, s->online ? tr("В сети") : tr("Поиск"));
        const char *label = width(0, s->label) > limit ? short_label : s->label;
        int font = width(1, label) <= limit ? 1 : 0;
        text(x + 24, y + 1, font, INK, label);
        text(x + 23, y, font, WHITE, label);
    }
}
