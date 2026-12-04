/* mathutil.h - integer math helpers (segments 26a3, 2a55). Angles in 0.1 degrees. */
#ifndef MATHUTIL_H
#define MATHUTIL_H

/* functions (original address) */
long long_abs(long value); /* 26a3:000d */
int isqrt_long(long n); /* 26a3:0035 */
int atan2_dist(int dx, int dy, uint * dist); /* 26a3:0073 */
int angle_diff_to(int dx, int dy, int cur_angle, uint * dist); /* 26a3:05d6 */
int direction16_from_vector(int dx, int dy); /* 2a55:0003 returns 0..15 */

#endif
