#ifndef CT07_FRAME_H
#define CT07_FRAME_H
#define FRAME_BYTES (640 * 480 * 3 / 2)
struct camera_frame {
    unsigned stop, sequence;
    unsigned char nv21[FRAME_BYTES];
};
static inline unsigned load_counter(unsigned *p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }
static inline void store_counter(unsigned *p, unsigned value) { __atomic_store_n(p, value, __ATOMIC_RELEASE); }
#endif
