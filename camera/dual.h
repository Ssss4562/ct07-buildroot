// CT07 sensor discovery only. Offsets relative to SENINF (0x15008000).
// Write order and field masks checked by camera/hal/compare with the factory
// and R8j sensor HALs. Keep both outputs configured across both socket probes.
static const unsigned regs[] = {
    0x120, 0x520, 0x920, 0xd20, 0x100, 0x500, 0x900,
    0, 0x204, 0x200, 0x604, 0x600
};
static void update(volatile uint32_t *r, unsigned off, uint32_t mask, uint32_t val) {
    uint32_t next = (r[off / 4] & ~mask) | val;
    r[off / 4] = next;
#ifdef CT07_TRACE_TEST
    printf("store %08x=%08x\n", 0x15008000 + off, next);
#endif
}
static void configure(volatile uint32_t *r, unsigned clk) {
    unsigned div = clk + 4;
    update(r, clk, 0, 1u << 31);
    update(r, 0, 0, 1u << 10);
    update(r, 0, 0, 1u << 11);
    if (clk == 0x600)
        update(r, div, 0x3f0000, 0x10000);
    update(r, div, 0x3f00, 0);
    update(r, div, 0x3f, 1);
    if (clk == 0x200)
        update(r, div, 0x3f0000, 0x10000);
    update(r, clk, 4, 0);
    update(r, clk, 1u << 28, 0);
    update(r, clk, 3, 1);
    update(r, clk, 0x40, 0);
}
static int dual_search(int fd, volatile uint32_t *r) {
    uint32_t saved[sizeof regs / sizeof *regs];
    uint32_t pll[2] = {1, 1};
    int rc = 5, enabled = 0;
    for (unsigned i = 0; i < sizeof regs / sizeof *regs; i++)
        saved[i] = r[regs[i] / 4];
    // Do not touch a running sensor.
    if ((saved[9] | saved[11]) & 0x20000000u)
        return 6;
    for (unsigned i = 0; i < 7; i++)
        update(r, regs[i], 0, i < 4 ? 1u << 31 : 1);
    for (unsigned i = 0; i < 2; i++) {
        if (ioctl(fd, _IOWR('i', 60, uint32_t[2]), pll)) {
            perror("SET_MCLK_PLL");
            goto out;
        }
        enabled++;
        configure(r, 0x200 + i * 0x400);
    }
    rc = search_sensors();
out:
    // Restore only the registers touched. Keep PLL references until the end.
    for (unsigned i = enabled ? 8 + 2 * enabled : 7; i > 0; i--)
        r[regs[i - 1] / 4] = saved[i - 1];
    pll[0] = 0;
    while (enabled-- > 0)
        if (ioctl(fd, _IOWR('i', 60, uint32_t[2]), pll)) {
            perror("release MCLK");
            rc = 5;
        }
    return rc;
}
