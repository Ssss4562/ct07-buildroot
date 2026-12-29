#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <sys/ioctl.h>
#define CT07_TRACE_TEST 1
static int refs, fail, searches;
static int test_ioctl(int fd, unsigned long cmd, uint32_t *pll) {
    assert(fd==1 && cmd==_IOWR('i',60,uint32_t[2]) && pll[1]==1);
    if (!pll[0]) { assert(refs>0); refs--; return 0; }
    if (refs+1==fail) { errno=EIO; return -1; }
    printf("ioctl c008693c on=1 group=1 model=0\n");
    refs++;
    return 0;
}
static int search_sensors(void) { assert(refs==2); searches++; return 1; }
#define ioctl test_ioctl
#include "../dual.h"
int main(int argc, char **argv) {
    uint32_t r[1024], old[1024];
    memset(r,argc>1 ? 255 : 0,sizeof r);
    // The test can observe the preserved gate bit by configuring directly.
    if (argc>1) {
        for (unsigned i=0;i<7;i++) update(r,regs[i],0,i<4?1u<<31:1);
        for (unsigned i=0;i<2;i++) {
            printf("ioctl c008693c on=1 group=1 model=0\n");
            configure(r,0x200+i*0x400);
        }
        assert(dual_search(1,r)==6 && refs==0);
        return 0;
    }
    memcpy(old,r,sizeof r);
    assert(dual_search(1,r)==1 && refs==0 && searches==1 && !memcmp(old,r,sizeof r));
    puts("end");
    for (fail=1;fail<=2;fail++) {
        memset(r,0x55,sizeof r);
        memcpy(old,r,sizeof r);
        assert(dual_search(1,r)==5 && refs==0 && searches==1 && !memcmp(old,r,sizeof r));
    }
    return 0;
}
