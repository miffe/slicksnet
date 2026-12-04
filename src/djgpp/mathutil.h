/* mathutil.h - integer math helpers (segments 26a3, 2a55). Angles in 0.1 degrees. */
#ifndef MATHUTIL_H
#define MATHUTIL_H

/* functions (original address) */
long long_abs(long value); /* 26a3:000d */
i16 isqrt_long(long n); /* 26a3:0035 */
i16 atan2_dist(i16 dx, i16 dy, uint * dist); /* 26a3:0073 */
i16 angle_diff_to(i16 dx, i16 dy, i16 cur_angle, uint * dist); /* 26a3:05d6 */
i16 direction16_from_vector(i16 dx, i16 dy); /* 2a55:0003 returns 0..15 */

#endif
