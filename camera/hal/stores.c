// QEMU 11.1 user-mode plugin. Watch only the model's anonymous MMIO buffers.
#include <qemu-plugin.h>
#include <stdio.h>
QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
static void store(unsigned cpu, qemu_plugin_meminfo_t info, uint64_t addr, void *u) {
    if ((addr>=0x15000000 && addr<0x1500c000) ||
        (addr>=0x10000000 && addr<0x10000100) ||
        (addr>=0x10211000 && addr<0x10212000) ||
        (addr>=0x10215000 && addr<0x10218000)) {
        qemu_plugin_mem_value val=qemu_plugin_mem_get_value(info);
        if (val.type==QEMU_PLUGIN_MEM_VALUE_U32)
            fprintf(stderr,"store %08x=%08x\n",(unsigned)addr,val.data.u32);
        else fprintf(stderr,"store %08x width=%d\n",(unsigned)addr,8<<val.type);
    }
}
static void translated(struct qemu_plugin_tb *tb, void *u) {
    for (size_t i=0;i<qemu_plugin_tb_n_insns(tb);++i)
        qemu_plugin_register_vcpu_mem_cb(qemu_plugin_tb_get_insn(tb,i),store,
            QEMU_PLUGIN_CB_NO_REGS,QEMU_PLUGIN_MEM_W,NULL);
}
QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id,const qemu_info_t *info,
                                          int argc, char **argv) {
    qemu_plugin_register_vcpu_tb_trans_cb(id,translated,NULL);
    return 0;
}
