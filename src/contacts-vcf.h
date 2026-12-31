#pragma once
#include "vcard.h"
// vCard 3.0 transfer only. Never replace existing contacts or exported files.
static void contacts_transfer(int importing) {
#ifdef SYM_TEST
    int dir = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
#else
    if (!real || !physical_key || access("/run/internal-ready", F_OK)) {
        info(tr("Нужен накопитель E"));
        return;
    }
    int dir = open("/run/internal/Documents", O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
#endif
    if (dir < 0) {
        info(tr("Нет E:/Documents"));
        return;
    }
    int fd = openat(dir, "Contacts.vcf",
                    (importing ? O_RDONLY : O_CREAT | O_EXCL | O_WRONLY) | O_NONBLOCK | O_CLOEXEC |
                        O_NOFOLLOW,
                    0600);
    if (fd < 0) {
        close(dir);
        info(importing         ? tr("Нет E:/Documents/Contacts.vcf")
             : errno == EEXIST ? tr("Contacts.vcf уже есть. Переименуйте файл")
                               : tr("Ошибка создания VCF"));
        return;
    }
    struct stat st;
    FILE *f = fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size > (1 << 20)
                  ? NULL
                  : fdopen(fd, importing ? "r" : "w");
    if (!f) {
        close(fd);
        close(dir);
        info(tr("Ошибка VCF или файл больше 1 МБ"));
        return;
    }
    if (!importing) {
        for (int i = 0; i < nc; i++)
            vcard_write(f, names[i], numbers[i]);
        int ok = !fflush(f) && !ferror(f) && !fsync(fd);
        if (fclose(f))
            ok = 0;
        if (!ok)
            unlinkat(dir, "Contacts.vcf", 0);
        close(dir);
        info(ok ? tr("Контакты сохранены\nE:/Documents/Contacts.vcf") : tr("Ошибка записи"));
        return;
    }
    int added = 0, skipped = 0;
    struct vcard card;
    while (vcard_next(f, &card)) {
        int dup = 0;
        for (int i = 0; i < nc; i++)
            if (!strcmp(card.number, numbers[i]))
                dup = 1;
        if (dup || nc >= 64 || !*card.number ||
            !copy_text(names[nc], sizeof names[nc], *card.name ? card.name : card.number) ||
            !copy_text(numbers[nc], sizeof numbers[nc], card.number)) {
            skipped++;
            continue;
        }
        nc++;
        added++;
    }
    char b[128];
    fclose(f);
    close(dir);
    if (added)
        save();
    snprintf(b, sizeof b, tr("Добавлено %d\nПропущено %d"), added, skipped);
    info(b);
}
