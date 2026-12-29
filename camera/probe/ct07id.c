// SPDX-License-Identifier: GPL-2.0
// Developer-only one-shot test for CT07, ARM64 v3 #2, while SENINF is clocked.
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/delay.h>

extern int kdCISModulePowerOn(int sensor, char *name, bool on, char *mode);
extern int mt_set_gpio_out(unsigned long, unsigned long);
static int slot;
module_param(slot, int, 0);

static int transfer(struct i2c_adapter *a, int addr, u8 *buf, int n, int flags)
{
    struct i2c_msg m = { .addr = addr, .flags = flags, .len = n, .buf = buf, .timing = 100 };
    int rc = i2c_transfer(a, &m, 1);
    return rc == 1 ? 0 : (rc < 0 ? rc : -EIO);
}

static int read_id(struct i2c_adapter *a, int addr)
{
    u8 page[] = {0xfd, 0};
    u8 hi = 0xa0, lo = 0xb0;
    int rc = transfer(a, addr, page, 2, 0);
    if (!rc) rc = transfer(a, addr, &hi, 1, 0);
    if (!rc) rc = transfer(a, addr, &hi, 1, I2C_M_RD);
    if (!rc) rc = transfer(a, addr, &lo, 1, 0);
    if (!rc) rc = transfer(a, addr, &lo, 1, I2C_M_RD);
    return rc ? rc : (hi << 8) | lo;
}

static int __init test_id(void)
{
    struct i2c_adapter *a;
    char *sensor;
    int rc, id1, id2;
    unsigned long reset;
    if (slot != 1 && slot != 2) return -EINVAL;
    reset = 0x80000000UL | (slot == 1 ? 42UL : 43UL);
    a = i2c_get_adapter(0);
    if (!a) return -ENODEV;
    sensor = slot == 1 ? "sp0a09mipiraw" : "sp0a09smipiraw";
    rc = kdCISModulePowerOn(slot, sensor, true, "kd_camera_hw");
    if (!rc) {
        msleep(120);
        id1 = read_id(a, 0x21);
        id2 = read_id(a, 0x3c);
        pr_info("ct07id slot=%d 0x21=%d 0x3c=%d\n", slot, id1, id2);
        if (id1 < 0 && id2 < 0) {
            /* Pulse only the selected sensor reset after rails and PWDN have settled. */
            mt_set_gpio_out(reset, 0);
            msleep(12);
            mt_set_gpio_out(reset, 1);
            msleep(40);
            id1 = read_id(a, 0x21);
            id2 = read_id(a, 0x3c);
            pr_info("ct07id reset slot=%d 0x21=%d 0x3c=%d\n", slot, id1, id2);
        }
    }
    kdCISModulePowerOn(slot, sensor, false, "kd_camera_hw");
    i2c_put_adapter(a);
    return rc;
}
static void __exit stop_id(void) {}
module_init(test_id);
module_exit(stop_id);
MODULE_LICENSE("GPL");
