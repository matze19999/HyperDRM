#ifndef HYPERDRM_COLOR_TUNING_CONFIG_H
#define HYPERDRM_COLOR_TUNING_CONFIG_H
/* JSON form of ColorTuning, shared by the colorTuning method and its file:
 * {"mean":"encoded|linear|highlight","darkIgnore":0-100,"saturation":50-200,
 *  "smoothing":0-2000,"cut":0-255}. Missing keys keep their current value.
 * The saved custom slot is reported and stored as customMean,
 * customDarkIgnore and customSaturation; a non-preset result updates it. */
#include <stdio.h>
#include <stdlib.h>
#include "color_tuning.h"
#include "playback.h"
#include "atomic_file.h"
#ifndef COLOR_TUNING_PREF
#define COLOR_TUNING_PREF                                                                          \
    "/media/developer/apps/usr/palm/services/org.webosbrew.histogramhyperion.service/"             \
    "color-tuning.json"
#endif
static inline bool color_tuning_number(PlaybackJson *j, void *root, const char *key, unsigned *out,
                                       bool *valid) {
    void *v = playback_field(j, root, key);
    if (!v)
        return false;
    if (j->type(v) != 3) {
        *valid = false;
        return false;
    }
    char *end = NULL;
    long n = strtol(j->string(v), &end, 10);
    if (n < 0 || n > 100000 || !end || *end) {
        *valid = false;
        return false;
    }
    *out = (unsigned)n;
    return true;
}
static inline bool color_tuning_mean(PlaybackJson *j, void *root, const char *key, TuningMean *out,
                                     bool *valid) {
    void *v = playback_field(j, root, key);
    if (!v)
        return false;
    const char *name = j->type(v) == 6 ? j->string(v) : "";
    if (!strcmp(name, "encoded"))
        *out = TUNING_MEAN_ENCODED;
    else if (!strcmp(name, "linear"))
        *out = TUNING_MEAN_LINEAR;
    else if (!strcmp(name, "highlight"))
        *out = TUNING_MEAN_HIGHLIGHT;
    else
        *valid = false;
    return *valid;
}
/* Applies the keys in text on top of *t. Returns false (and leaves *t) when
 * the text is not an object, a value has the wrong type or is out of range. */
static inline bool color_tuning_parse(PlaybackJson *j, const char *text, ColorTuning *t) {
    void *root = j->lib && text ? playback_parse_exact(j, text) : NULL;
    if (!root)
        return false;
    ColorTuning next = *t;
    bool valid = j->type(root) == 4;
    if (valid)
        color_tuning_mean(j, root, "mean", &next.mean, &valid);
    if (valid && color_tuning_mean(j, root, "customMean", &next.custom_mean, &valid))
        next.has_custom = 1;
    if (valid) {
        color_tuning_number(j, root, "customDarkIgnore", &next.custom_dark_ignore, &valid);
        color_tuning_number(j, root, "customSaturation", &next.custom_saturation, &valid);
        color_tuning_number(j, root, "darkIgnore", &next.dark_ignore, &valid);
        color_tuning_number(j, root, "saturation", &next.saturation, &valid);
        color_tuning_number(j, root, "smoothing", &next.smoothing, &valid);
        color_tuning_number(j, root, "cut", &next.cut, &valid);
    }
    j->put(root);
    if (!valid || !color_tuning_valid(&next))
        return false;
    color_tuning_remember_custom(&next);
    *t = next;
    return true;
}
static inline int color_tuning_json(const ColorTuning *t, char *out, size_t size) {
    int n = snprintf(out, size,
                     "{\"mean\":\"%s\",\"darkIgnore\":%u,\"saturation\":%u,\"smoothing\":%u,"
                     "\"cut\":%u",
                     color_tuning_mean_name(t->mean), t->dark_ignore, t->saturation, t->smoothing,
                     t->cut);
    if (n > 0 && (size_t)n < size && t->has_custom)
        n += snprintf(out + n, size - (size_t)n,
                      ",\"customMean\":\"%s\",\"customDarkIgnore\":%u,\"customSaturation\":%u",
                      color_tuning_mean_name(t->custom_mean), t->custom_dark_ignore,
                      t->custom_saturation);
    if (n > 0 && (size_t)n + 1 < size) {
        out[n++] = '}';
        out[n] = 0;
    }
    return n;
}
static inline bool color_tuning_save(const char *path, const ColorTuning *t) {
    char data[256];
    int n = color_tuning_json(t, data, sizeof(data) - 1);
    data[n++] = '\n';
    return atomic_replace(path, data, (size_t)n) != SAVE_UNCHANGED;
}
/* A missing or invalid file leaves the defaults (all off). */
static inline void color_tuning_load(PlaybackJson *j, const char *path, ColorTuning *t) {
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char text[256];
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = 0;
    ColorTuning loaded = COLOR_TUNING_DEFAULT;
    if (color_tuning_parse(j, text, &loaded))
        *t = loaded;
}
#endif
