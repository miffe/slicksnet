/*
 * mathutil.c - integer math helpers (segments 26a3 and 2a55).
 * Angles are in tenths of a degree (0..3599); 0 = up (-y), 900 = +x, 1800 = +y, 2700 = -x.
 * All arithmetic reproduces the original 16/32-bit integer behaviour exactly.
 */
#include "slicks.h"

/* atan2_dist: slope r = minor*1000/major (|r| <= 1000) is split into three bands. */
#define SLOPE_SCALE     1000L
#define SLOPE_BAND      500L    /* |r| < 500: near an axis, else near a diagonal */
#define AXIS_GAIN       532L    /* angle change per unit slope near an axis (x/1000) */
#define DIAG_GAIN       368L    /* angle change per unit slope near a diagonal (x/1000) */
#define AXIS_LEN_DIV    2118L   /* length correction divisor near an axis */
#define DIAG_LEN_DIV    2526L   /* length correction divisor near a diagonal */
#define DIAG_LEN_MUL    0x105L  /* major * 261/256 */

/* 26a3:000d - absolute value of a 32-bit integer. */
long long_abs(long value)
{
    if (value < 0)
        value = -value;
    return value;
}

/* 26a3:0035 - integer square root: largest i with i*i <= n (linear search). */
i16 isqrt_long(long n)
{
    i16 root = 0;     /* 16-bit: wraps for n >= 32768^2, as in the original */
    long next = 1;

    /* 32-bit product wraps like the original __LXMUL__ */
    while ((long)((ulong)next * (ulong)next) <= n) {
        root++;
        next++;
    }
    return root;
}

/* Length estimate near a diagonal: major*261/256 -/+ slope*minor/2526. */
static i16 diag_len_base(long major)
{
    return (i16)((major * DIAG_LEN_MUL) >> 8);
}

static i16 diag_len_corr(long slope, long minor_abs)
{
    return (i16)((slope * minor_abs) / DIAG_LEN_DIV);
}

static i16 axis_len_corr(long slope, i16 minor)
{
    return (i16)((slope * (long)minor) / AXIS_LEN_DIV);
}

static i16 diag_angle(long slope)
{
    return (i16)((DIAG_GAIN * slope) / SLOPE_SCALE);
}

static i16 axis_angle(long slope)
{
    return (i16)((AXIS_GAIN * slope) / SLOPE_SCALE);
}

/* 26a3:0073 - angle of the vector (dx,dy) in 0.1 degrees using a piecewise linear
 * approximation; writes an approximate vector length to *dist. */
i16 atan2_dist(i16 dx, i16 dy, uint *dist)
{
    long adx = long_abs((long)dx);
    long ady = long_abs((long)dy);
    long slope;

    if (adx >= ady) {
        /* mostly horizontal */
        if (dy == 0) {
            *dist = (uint)adx;
            return (dx < 0) ? 2700 : 900;
        }
        slope = ((long)dy * SLOPE_SCALE) / (long)dx;
        if (dx >= 0) {
            if (slope < -SLOPE_BAND) {
                *dist = diag_len_base(adx) - diag_len_corr(slope, ady);
                return diag_angle(slope) + 818;
            }
            if (slope < SLOPE_BAND) {
                *dist = (i16)adx + axis_len_corr(slope, dy);
                return axis_angle(slope) + 900;
            }
            *dist = diag_len_base(adx) + diag_len_corr(slope, ady);
            return diag_angle(slope) + 982;
        } else {
            if (slope < -SLOPE_BAND) {
                *dist = diag_len_base(adx) - diag_len_corr(slope, ady);
                return diag_angle(slope) + 2618;
            }
            if (slope < SLOPE_BAND) {
                *dist = (i16)adx - axis_len_corr(slope, dy);
                return axis_angle(slope) + 2700;
            }
            *dist = diag_len_base(adx) + diag_len_corr(slope, ady);
            return diag_angle(slope) + 2782;
        }
    }

    /* mostly vertical */
    slope = ((long)dx * SLOPE_SCALE) / (long)dy;
    if (dy >= 0) {
        if (slope < -SLOPE_BAND) {
            *dist = diag_len_base(ady) - diag_len_corr(slope, adx);
            return 1882 - diag_angle(slope);
        }
        if (slope < SLOPE_BAND) {
            *dist = (i16)ady + axis_len_corr(slope, dx);
            return 1800 - axis_angle(slope);
        }
        *dist = diag_len_base(ady) + diag_len_corr(slope, adx);
        return 1718 - diag_angle(slope);
    } else {
        if (slope < -SLOPE_BAND) {
            *dist = diag_len_base(ady) - diag_len_corr(slope, adx);
            return 82 - diag_angle(slope);
        }
        if (slope < SLOPE_BAND) {
            *dist = (i16)ady - axis_len_corr(slope, dx);
            return (i16)((-AXIS_GAIN * slope) / SLOPE_SCALE);
        }
        *dist = diag_len_base(ady) + diag_len_corr(slope, adx);
        return 3518 - diag_angle(slope);
    }
}

/* 26a3:05d6 - signed difference (-1800..1800) between the direction of (dx,dy) and
 * cur_angle; *dist receives the approximate length. */
i16 angle_diff_to(i16 dx, i16 dy, i16 cur_angle, uint *dist)
{
    i16 diff = (i16)(atan2_dist(dx, dy, dist) - cur_angle);

    while (diff < -1800)
        diff += 3600;
    while (diff > 1800)
        diff -= 3600;
    return diff;
}

/* 2a55:0003 - one of 16 compass directions (0 = up/-y, 4 = +x, 8 = +y, 12 = -x) for the
 * vector (dx,dy), from slope thresholds. Only the low byte is meaningful (the original
 * left garbage in AH). */
i16 direction16_from_vector(i16 dx, i16 dy)
{
    i16 slope;

    if (dy == 0)
        return (dx < 0) ? 12 : 4;

    if (dx < -900 || dx > 900) {
        dx >>= 6;
        dy >>= 6;       /* may become 0 -> divide error, as in the original */
    }
    slope = (i16)((i16)((u16)dx << 6) / dy);  /* 16-bit shift wraps like the original */

    if (dy < 0) {
        if (slope < -322) return 4;
        if (slope < -96)  return 3;
        if (slope < -43)  return 2;
        if (slope < -13)  return 1;
        if (slope < 13)   return 0;
        if (slope < 43)   return 15;
        if (slope < 96)   return 14;
        if (slope < 322)  return 13;
        return 12;
    } else {
        if (slope < -322) return 12;
        if (slope < -96)  return 11;
        if (slope < -43)  return 10;
        if (slope < -13)  return 9;
        if (slope < 13)   return 8;
        if (slope < 43)   return 7;
        if (slope < 96)   return 6;
        if (slope < 322)  return 5;
        return 4;
    }
}
