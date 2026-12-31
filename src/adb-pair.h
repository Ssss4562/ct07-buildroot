static char adb_request[33], adb_hash[65];
static void adb_screen(void) {
    if (page == ADB_FORGET) {
        header(tr("Доверие ADB"), 0);
        selection(4, 80, 232, 150, 0);
        wrap(tr("Забыть все ПК? При новом подключении потребуется разрешение."), 109, 1, 200, 214, INK);
        soft("", tr("Забыть"), tr("Назад"));
        return;
    }
    header(tr("Доверять ПК?"), 0);
    center(120, 68, 1, WHITE, tr("ADB даёт полный доступ"));
    center(120, 89, 0, WHITE, tr("Ключ ПК · SHA-256"));
    for (int i = 0; i < 4; i++) {
        char row[24];
        const char *p = adb_hash + i*16;
        snprintf(row, sizeof row, "%.4s %.4s %.4s %.4s", p, p+4, p+8, p+12);
        center(120, 109+18*i, 0, WHITE, row);
    }
    const char *choices[] = {tr("Отклонить"), tr("Один раз"),
                              !access("/run/persistent", F_OK) ? tr("Всегда") : tr("До перезагрузки")};
    for (int i = 0; i < 3; i++) {
        if (sel == i) selection(5, 177+i*36, 230, 34, 0);
        center(120, 200+i*36, 1, sel == i && !SE ? INK : WHITE, choices[i]);
    }
    soft("", tr("Выбрать"), tr("Отказ"));
}
