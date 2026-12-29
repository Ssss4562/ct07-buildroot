#include <libmtp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <unistd.h>
#include <assert.h>

int main(void) {
    setbuf(stdout, NULL);
    LIBMTP_Init();
    LIBMTP_raw_device_t *list = NULL;
    int count = 0;
    if (LIBMTP_Detect_Raw_Devices(&list, &count) || count != 1 ||
        list[0].device_entry.vendor_id != 0x18d1 || list[0].device_entry.product_id != 0x4ee1)
        return 2;
    LIBMTP_mtpdevice_t *d = LIBMTP_Open_Raw_Device_Uncached(list);
    if (!d || LIBMTP_Get_Storage(d, LIBMTP_STORAGE_SORTBY_NOTSORTED))
        return 3;
    int verified = 0;
    for (LIBMTP_devicestorage_t *s = d->storage; s; s = s->next) {
        printf("Storage %s capacity %llu available %llu\n", s->StorageDescription,
            (unsigned long long)s->MaxCapacity, (unsigned long long)s->FreeSpaceInBytes);
        if (strcmp(s->StorageDescription,"CT07") && strcmp(s->StorageDescription,"microSD"))
            return 4;
        if (s->FreeSpaceInBytes < 8000000) return 5;
        FILE *src = tmpfile(), *dst = tmpfile();
        unsigned char buf[4096], back[4096];
        unsigned long long nonce;
        assert(getrandom(&nonce, sizeof nonce, 0) == sizeof nonce);
        char name[96];
        snprintf(name, sizeof name, "Проверка-%016llx.bin", nonce);
        for (int n=0;n<256;n++) {
            assert(getrandom(buf, sizeof buf, 0)==sizeof buf);
            assert(fwrite(buf,1,sizeof buf,src)==sizeof buf);
        }
        rewind(src);
        LIBMTP_file_t *f = LIBMTP_new_file_t();
        f->filename = strdup(name);
        f->filetype = LIBMTP_FILETYPE_UNKNOWN;
        f->storage_id = s->id;
        f->filesize = 1048576;
        if (LIBMTP_Send_File_From_File_Descriptor(d,fileno(src),f,NULL,NULL) || !f->item_id) {
            LIBMTP_Dump_Errorstack(d);
            return 6;
        }
        int rc = LIBMTP_Get_File_To_File_Descriptor(d,f->item_id,fileno(dst),NULL,NULL);
        rewind(src);
        rewind(dst);
        for (int n=0;n<256;n++) {
            if (fread(buf,1,sizeof buf,src)!=sizeof buf || fread(back,1,sizeof back,dst)!=sizeof back ||
                    memcmp(buf,back,sizeof buf)) rc = 1;
        }
        if (fgetc(dst)!=EOF) rc=1;
        if (LIBMTP_Delete_Object(d, f->item_id)) return 7;
        LIBMTP_destroy_file_t(f);
        fclose(src);
        fclose(dst);
        if (rc) return 8;
        puts("1 MiB upload + download + byte compare + deletion OK");
        verified++;
    }
    LIBMTP_Release_Device(d);
    free(list);
    return verified != 2;
}
