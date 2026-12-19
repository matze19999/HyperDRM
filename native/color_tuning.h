#ifndef HYPERDRM_COLOR_TUNING_H
#define HYPERDRM_COLOR_TUNING_H
/* Optional color evaluation of the LG histograms. Every option defaults to off,
 * which reproduces the plain per-channel mean exactly.
 *
 * LG reports three independent channel histograms per region, so which red,
 * green and blue values belong to the same pixel is unknown. The options that
 * need whole pixels pair the channels by rank (darkest red with darkest green
 * and darkest blue, and so on). That pairing is exact for neutral and single
 * colored regions and for the dark share of any region, and a fair estimate
 * otherwise; the plain means do not depend on it.
 *
 * Measured on an LG C5: the histograms are already display referred in HDR10
 * (values up to 255 are common), so no PQ conversion is applied. LG refreshes
 * them about every 150 ms, independent of the polling interval. */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "histogram.h"
#include "color_space.h"
typedef enum { TUNING_MEAN_ENCODED, TUNING_MEAN_LINEAR, TUNING_MEAN_HIGHLIGHT } TuningMean;
#define TUNING_DARK_LEVEL 20      /* a pixel whose brightest channel is at most this is dark */
#define TUNING_SATURATION_MAX 200 /* percent */
#define TUNING_SMOOTHING_MAX 2000 /* ms */
#define TUNING_CUT_MAX 255        /* change score, mean bins of histogram movement */
typedef struct {
    TuningMean mean;
    unsigned dark_ignore; /* 0-100 %: how far dark pixels stop dimming a region */
    unsigned saturation;  /* 100 = unchanged */
    unsigned smoothing;   /* ms time constant, 0 = off */
    unsigned cut;         /* change score that skips smoothing, 0 = never */
    /* The last combination that matched no preset, kept so "Custom" can be
     * selected again after switching to a preset. Not used for processing. */
    unsigned has_custom;
    TuningMean custom_mean;
    unsigned custom_dark_ignore, custom_saturation;
} ColorTuning;
#define COLOR_TUNING_DEFAULT ((ColorTuning){TUNING_MEAN_ENCODED, 0, 100, 0, 0, 0, TUNING_MEAN_ENCODED, 0, 100})
static inline bool color_tuning_active(const ColorTuning *t) {
    return t->mean != TUNING_MEAN_ENCODED || t->dark_ignore || t->saturation != 100 || t->smoothing;
}
static inline bool color_tuning_valid(const ColorTuning *t) {
    return t->mean <= TUNING_MEAN_HIGHLIGHT && t->dark_ignore <= 100 && t->saturation >= 50 &&
           t->saturation <= TUNING_SATURATION_MAX && t->smoothing <= TUNING_SMOOTHING_MAX &&
           t->cut <= TUNING_CUT_MAX && t->has_custom <= 1 && t->custom_mean <= TUNING_MEAN_HIGHLIGHT &&
           t->custom_dark_ignore <= 100 && t->custom_saturation >= 50 &&
           t->custom_saturation <= TUNING_SATURATION_MAX;
}
static inline const char *color_tuning_mean_name(TuningMean m) {
    return m == TUNING_MEAN_LINEAR ? "linear" : m == TUNING_MEAN_HIGHLIGHT ? "highlight" : "encoded";
}
/* The app's color modes; any other combination is reported as "Custom". */
static const struct ColorTuningPreset {
    const char *name;
    TuningMean mean;
    unsigned dark_ignore, saturation;
} color_tuning_presets[] = {{"Original", TUNING_MEAN_ENCODED, 0, 100},
                            {"Natural", TUNING_MEAN_ENCODED, 25, 115},
                            {"Bright", TUNING_MEAN_LINEAR, 50, 120},
                            {"Vivid", TUNING_MEAN_HIGHLIGHT, 50, 130}};
#define TUNING_SCENE_SMOOTHING 150 /* ms, the app's scene-cut smoothing switch */
#define TUNING_SCENE_CUT 20
static inline const char *color_tuning_mode_name(const ColorTuning *t) {
    for (unsigned i = 0; i < sizeof(color_tuning_presets) / sizeof(*color_tuning_presets); i++) {
        const struct ColorTuningPreset *p = &color_tuning_presets[i];
        if (t->mean == p->mean && t->dark_ignore == p->dark_ignore && t->saturation == p->saturation)
            return p->name;
    }
    return "Custom";
}
/* Keeps a non-preset combination in the custom slot. */
static inline void color_tuning_remember_custom(ColorTuning *t) {
    if (strcmp(color_tuning_mode_name(t), "Custom"))
        return;
    t->has_custom = 1;
    t->custom_mean = t->mean;
    t->custom_dark_ignore = t->dark_ignore;
    t->custom_saturation = t->saturation;
}
/* Applies a named mode (or the saved Custom values) and keeps smoothing and
 * cut; false for an unknown name or when no custom values were saved yet. */
static inline bool color_tuning_apply_mode(ColorTuning *t, const char *name) {
    if (!strcmp(name, "Custom")) {
        if (!t->has_custom)
            return false;
        t->mean = t->custom_mean;
        t->dark_ignore = t->custom_dark_ignore;
        t->saturation = t->custom_saturation;
        return true;
    }
    for (unsigned i = 0; i < sizeof(color_tuning_presets) / sizeof(*color_tuning_presets); i++) {
        const struct ColorTuningPreset *p = &color_tuning_presets[i];
        if (!strcmp(name, p->name)) {
            t->mean = p->mean;
            t->dark_ignore = p->dark_ignore;
            t->saturation = p->saturation;
            return true;
        }
    }
    return false;
}
static inline double tuning_luma(const double c[3]) {
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
}
/* Evaluates one region in linear light; returns false for an empty region. */
static inline bool color_tuning_region(const Histogram *h, const ColorTuning *t, double out[3]) {
    const double *light = color_light_table();
    uint32_t left[3];
    unsigned bin[3] = {0, 0, 0};
    uint64_t total = 0;
    for (unsigned b = 0; b < 256; b++)
        total += h->bins[0][b];
    for (unsigned c = 1; c < 3; c++) {
        uint64_t n = 0;
        for (unsigned b = 0; b < 256; b++)
            n += h->bins[c][b];
        if (n < total)
            total = n; /* channels describe the same pixels; tolerate a mismatch */
    }
    if (!total)
        return false;
    for (unsigned c = 0; c < 3; c++)
        left[c] = h->bins[c][0];
    /* Sums over all pixels and over the bright (not dark) pixels only. */
    double all[3] = {0}, bright[3] = {0}, all_w = 0, bright_w = 0;
    uint64_t remaining = total;
    while (remaining) {
        for (unsigned c = 0; c < 3; c++)
            while (!left[c] && bin[c] < 255)
                left[c] = h->bins[c][++bin[c]];
        uint32_t n = left[0];
        if (left[1] < n)
            n = left[1];
        if (left[2] < n)
            n = left[2];
        if (n > remaining)
            n = (uint32_t)remaining;
        if (!n)
            break;
        double px[3];
        for (unsigned c = 0; c < 3; c++) {
            px[c] = t->mean == TUNING_MEAN_ENCODED ? bin[c] / 255.0 : light[bin[c]];
            left[c] -= n;
        }
        double w = n;
        if (t->mean == TUNING_MEAN_HIGHLIGHT)
            w *= sqrt(tuning_luma(px)) + 1.0 / 64; /* brighter pixels count more */
        bool dark = bin[0] <= TUNING_DARK_LEVEL && bin[1] <= TUNING_DARK_LEVEL &&
                    bin[2] <= TUNING_DARK_LEVEL;
        for (unsigned c = 0; c < 3; c++) {
            all[c] += px[c] * w;
            if (!dark)
                bright[c] += px[c] * w;
        }
        all_w += w;
        if (!dark)
            bright_w += w;
        remaining -= n;
    }
    for (unsigned c = 0; c < 3; c++) {
        double v = all[c] / all_w;
        if (t->dark_ignore && bright_w > 0) {
            /* Dark pixels stop diluting the color of the rest of the region. */
            double b = bright[c] / bright_w;
            v += (b - v) * t->dark_ignore / 100.0;
        }
        if (t->mean != TUNING_MEAN_ENCODED) {
            out[c] = v;
            continue;
        }
        /* Encoded mean: interpolate its light between the two nearest levels. */
        double e = v * 255;
        unsigned lo = e <= 0 ? 0 : e >= 255 ? 254 : (unsigned)e;
        double f = e - lo;
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        out[c] = light[lo] + (light[lo + 1] - light[lo]) * f;
    }
    return true;
}
/* Scales the distance from grey at constant luminance, in linear light. */
static inline void color_tuning_saturate(double c[3], unsigned saturation) {
    if (saturation == 100)
        return;
    double y = tuning_luma(c), s = saturation / 100.0;
    double next[3], scale = 1;
    for (unsigned i = 0; i < 3; i++) {
        next[i] = y + (c[i] - y) * s;
        /* Keep the hue: shrink the boost instead of clipping a single channel. */
        if (next[i] > 1 && c[i] - y > 0)
            scale = fmin(scale, (1 - y) / ((c[i] - y) * s));
        if (next[i] < 0 && c[i] - y < 0)
            scale = fmin(scale, y / ((y - c[i]) * s));
    }
    for (unsigned i = 0; i < 3; i++) {
        double v = y + (c[i] - y) * s * scale;
        c[i] = v < 0 ? 0 : v > 1 ? 1 : v;
    }
}
/* Mean movement of the 48 channel histograms between two samples, in bins
 * (earth mover's distance of the normalized histograms). 0 for identical. */
static inline double color_tuning_change(const Histogram a[16], const Histogram b[16]) {
    double sum = 0;
    for (unsigned r = 0; r < 16; r++)
        for (unsigned c = 0; c < 3; c++) {
            uint64_t ta = 0, tb = 0;
            for (unsigned i = 0; i < 256; i++) {
                ta += a[r].bins[c][i];
                tb += b[r].bins[c][i];
            }
            if (!ta || !tb)
                continue;
            /* Integer arithmetic: |ca/ta - cb/tb| summed as |ca*tb - cb*ta|. */
            uint64_t ca = 0, cb = 0, distance = 0;
            for (unsigned i = 0; i < 256; i++) {
                ca += a[r].bins[c][i];
                cb += b[r].bins[c][i];
                uint64_t x = ca * tb, y = cb * ta;
                distance += x > y ? x - y : y - x;
            }
            sum += (double)distance / ((double)ta * (double)tb);
        }
    return sum / 48;
}
typedef struct {
    double light[16][3], fresh[16][3];
    Histogram previous[16];
    ColorTuning applied;
    uint64_t at;
    bool ready;
    double last_change;
    unsigned cuts;
} ColorTuningState;
static inline void color_tuning_reset(ColorTuningState *s) {
    s->ready = false;
}
/* Turns one histogram sample into 16 encoded colors. Returns true when the
 * sample was treated as a scene cut. */
static inline bool color_tuning_frame(ColorTuningState *s, const ColorTuning *t,
                                      const Histogram hist[16], uint64_t now,
                                      unsigned char out[16][3]) {
    /* LG refreshes about every third poll; repeated samples reuse the result. */
    bool repeated = s->ready && !memcmp(&s->applied, t, sizeof(*t)) &&
                    !memcmp(s->previous, hist, sizeof(s->previous));
    if (!repeated)
        for (unsigned r = 0; r < 16; r++) {
            if (!color_tuning_region(&hist[r], t, s->fresh[r]))
                s->fresh[r][0] = s->fresh[r][1] = s->fresh[r][2] = 0;
            color_tuning_saturate(s->fresh[r], t->saturation);
        }
    bool cut = false;
    if (s->ready && !repeated && t->cut) {
        s->last_change = color_tuning_change(s->previous, hist);
        cut = s->last_change >= t->cut;
        if (cut)
            s->cuts++;
    }
    if (!t->smoothing || !s->ready || cut || now <= s->at) {
        memcpy(s->light, s->fresh, sizeof(s->light));
    } else {
        double a = 1 - exp(-(double)(now - s->at) / t->smoothing);
        for (unsigned r = 0; r < 16; r++)
            for (unsigned c = 0; c < 3; c++)
                s->light[r][c] += (s->fresh[r][c] - s->light[r][c]) * a;
    }
    if (!repeated)
        memcpy(s->previous, hist, sizeof(s->previous));
    s->applied = *t;
    s->at = now;
    s->ready = true;
    for (unsigned r = 0; r < 16; r++)
        for (unsigned c = 0; c < 3; c++)
            out[r][c] = color_encode(s->light[r][c]);
    return cut;
}
#endif
