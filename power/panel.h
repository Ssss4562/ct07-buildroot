/* Included by mtkfb.c on the CT07. The normal fbdev mapping still works for
 * fbcon, old builds and early boot. The shell can also publish complete frames
 * in panel byte order. Only the console thread talks to the SPI controller. */
#define CT07_PRESENT565 _IO('Q', 0x77)
static DEFINE_MUTEX(ct07_frame_lock);
static u16 ct07_next_frame[320][240] __aligned(64);
static bool ct07_pending;
static unsigned int ct07_frames, ct07_replaced, ct07_errors;
module_param(ct07_frames, uint, 0444);
module_param(ct07_replaced, uint, 0444);
module_param(ct07_errors, uint, 0444);

static int ct07_present(struct fb_info *info, void __user *frame)
{
	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	if (info->var.xres != 240 || info->var.yres != 320)
		return -ENODEV;

	mutex_lock(&ct07_frame_lock);
	if (copy_from_user(ct07_next_frame, frame, sizeof(ct07_next_frame))) {
		ACCESS_ONCE(ct07_pending) = false;
		mutex_unlock(&ct07_frame_lock);
		return -EFAULT;
	}
	if (ct07_pending)
		ct07_replaced++;
	ACCESS_ONCE(ct07_pending) = true;
	mutex_unlock(&ct07_frame_lock);
	wake_up_interruptible(&ct07_lcd_wait);
	return 0;
}

/* 32 rows = 15360 bytes, exactly 15 MTK DMA packets. Copy only changed
 * bands into the private DMA buffer. The writer never touches that buffer. */
static bool ct07_take_frame(u16 *tx, unsigned int *first, unsigned int *end)
{
	unsigned int y;
	bool ready;

	mutex_lock(&ct07_frame_lock);
	ready = ct07_pending;
	if (ready) {
		for (y = 0; y < 320; y += 32) {
			u16 *dest = tx + 240 * y;

			if (!memcmp(dest, ct07_next_frame[y], 32 * 480))
				continue;
			memcpy(dest, ct07_next_frame[y], 32 * 480);
			*first = min(*first, y);
			*end = y + 32;
		}
		ACCESS_ONCE(ct07_pending) = false;
	}
	mutex_unlock(&ct07_frame_lock);
	return ready;
}
