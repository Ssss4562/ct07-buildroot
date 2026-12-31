#pragma once
// vCard 3.0 transfer only. Never replace existing contacts or exported files.
static void contacts_transfer(int importing){
#ifdef SYM_TEST
    int dir=open(".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
#else
    if(!real || !physical_key || access("/run/internal-ready",F_OK)){info("Нужен накопитель E");return;}
    int dir=open("/run/internal/Documents",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
#endif
    if(dir<0){info("Нет E:/Documents");return;}
    int fd=openat(dir,"Contacts.vcf",(importing?O_RDONLY:O_CREAT|O_EXCL|O_WRONLY)|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW,0600);
    if(fd<0){
        close(dir);
        info(importing?"Нет E:/Documents/Contacts.vcf":errno==EEXIST?"Contacts.vcf уже есть. Переименуйте файл":"Ошибка создания VCF");return;
    }
    struct stat st;
    FILE *f=fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size>(1<<20)?NULL:fdopen(fd,importing?"r":"w");
    if(!f){close(fd);close(dir);info("Ошибка VCF или файл больше 1 МБ");return;}
    if(!importing){
        for(int i=0;i<nc;i++){
            fputs("BEGIN:VCARD\r\nVERSION:3.0\r\nFN:",f);
            for(char *p=names[i];*p;p++){
                if(strchr(",;\\",*p))fputc('\\',f);
                if((unsigned char)*p>=32)fputc(*p,f);
            }
            fprintf(f,"\r\nTEL;TYPE=CELL:%s\r\nEND:VCARD\r\n",numbers[i]);
        }
        int ok=!fflush(f)&&!ferror(f)&&!fsync(fd);
        if(fclose(f))ok=0;
        if(!ok)unlinkat(dir,"Contacts.vcf",0);
        close(dir);info(ok?"Контакты сохранены\nE:/Documents/Contacts.vcf":"Ошибка записи");return;
    }
    int in=0,added=0,skipped=0;
    char b[512],name[80]="",num[36]="";
    while(fgets(b,sizeof b,f)){
        b[strcspn(b,"\r\n")]=0;
        if(!strcasecmp(b,"BEGIN:VCARD")){in=1;*name=*num=0;continue;}
        if(!in)continue;
        if(!strcasecmp(b,"END:VCARD")){
            in=0;
            int dup=0;
            for(int i=0;i<nc;i++)if(!strcmp(num,numbers[i]))dup=1;
            if(dup||nc>=64||!*num){skipped++;continue;}
            strcpy(names[nc],*name?name:num);strcpy(numbers[nc++],num);added++;
            continue;
        }
        char *value=strchr(b,':');if(!value)continue;
        *value++=0;b[strcspn(b,";")]=0;
        if(!strcasecmp(b,"FN") && strlen(value)<sizeof name){
            char *to=name;
            while(*value){
                if(*value=='\\'&&value[1])value++;
                if((unsigned char)*value>=32)*to++=*value;
                value++;
            }
            *to=0;
        }else if(!strcasecmp(b,"TEL")&&!*num){
            if(!strncasecmp(value,"tel:",4))value+=4;
            size_t n=0;
            while(*value && n<sizeof num-1){
                if((*value>='0'&&*value<='9')||(!n&&*value=='+'))num[n++]=*value;
                else if(!strchr(" ()-.",*value))break;
                value++;
            }
            num[*value||n<3?0:n]=0;
        }
    }
    fclose(f);close(dir);
    if(added)save();
    snprintf(b,sizeof b,"Добавлено %d\nПропущено %d",added,skipped);info(b);
}
