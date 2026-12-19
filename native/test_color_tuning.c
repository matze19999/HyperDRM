#define _DEFAULT_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define COLOR_TUNING_PREF "/tmp/hyperdrm-color-tuning-test.json"
#include "color_tuning_config.h"
static Histogram h[16];
static void fill(Histogram *r, const unsigned char colors[][3], const unsigned *counts, unsigned n) {
    memset(r, 0, sizeof(*r));
    for (unsigned i = 0; i < n; i++)
        for (unsigned c = 0; c < 3; c++)
            r->bins[c][colors[i][c]] += counts[i];
}
static void region(const Histogram *r, ColorTuning t, unsigned char out[3]) {
    double light[3];
    assert(color_tuning_region(r, &t, light));
    color_tuning_saturate(light, t.saturation);
    for (unsigned c = 0; c < 3; c++)
        out[c] = color_encode(light[c]);
}
static int near(int a, int b, int tolerance) {
    return abs(a - b) <= tolerance;
}
int main(void) {
    ColorTuning off = COLOR_TUNING_DEFAULT;
    assert(!color_tuning_active(&off) && color_tuning_valid(&off));
    unsigned char out[3];

    /* Neutral settings reproduce the existing encoded and linear means. */
    for (unsigned seed = 1; seed < 40; seed++) {
        Histogram r = {0};
        srand(seed);
        for (unsigned c = 0; c < 3; c++)
            for (unsigned k = 0; k < 600; k++)
                r.bins[c][rand() % 256]++;
        region(&r, off, out);
        for (unsigned c = 0; c < 3; c++)
            assert(near(out[c], histogram_mean(r.bins[c]), 1));
        ColorTuning linear = off;
        linear.mean = TUNING_MEAN_LINEAR;
        region(&r, linear, out);
        for (unsigned c = 0; c < 3; c++)
            assert(near(out[c], histogram_mean_linear(r.bins[c]), 1));
    }

    /* Half black, half red: ignoring dark pixels recovers the red. */
    const unsigned char red_black[][3] = {{0, 0, 0}, {220, 10, 10}};
    const unsigned half[] = {500, 500};
    fill(&h[0], red_black, half, 2);
    region(&h[0], off, out);
    assert(out[0] == 110 && out[1] == 5);
    ColorTuning dark = off;
    dark.dark_ignore = 100;
    region(&h[0], dark, out);
    assert(out[0] == 220 && out[1] == 10 && out[2] == 10);
    dark.dark_ignore = 50;
    region(&h[0], dark, out);
    assert(out[0] == 165);
    /* An all-dark region keeps its plain mean. */
    const unsigned char dim[][3] = {{4, 4, 4}, {12, 12, 12}};
    fill(&h[1], dim, half, 2);
    dark.dark_ignore = 100;
    region(&h[1], dark, out);
    assert(out[0] == 8 && out[1] == 8 && out[2] == 8);

    /* Highlight weighting: a small bright patch counts more than in light. */
    const unsigned char spot[][3] = {{20, 20, 30}, {250, 200, 60}};
    const unsigned mostly[] = {900, 100};
    fill(&h[2], spot, mostly, 2);
    ColorTuning linear = off, highlight = off;
    linear.mean = TUNING_MEAN_LINEAR;
    highlight.mean = TUNING_MEAN_HIGHLIGHT;
    unsigned char lin[3];
    region(&h[2], linear, lin);
    region(&h[2], highlight, out);
    assert(out[0] > lin[0] + 40 && out[1] > lin[1] + 30 && out[0] < 250 && out[1] < 200);
    /* Uniform regions are unchanged by any weighting. */
    const unsigned char flat[][3] = {{90, 140, 200}};
    const unsigned all[] = {1000};
    fill(&h[3], flat, all, 1);
    region(&h[3], highlight, out);
    assert(out[0] == 90 && out[1] == 140 && out[2] == 200);

    /* Saturation keeps grey and the brightest channel, and never clips the hue. */
    ColorTuning sat = off;
    sat.saturation = 150;
    const unsigned char grey[][3] = {{128, 128, 128}};
    fill(&h[4], grey, all, 1);
    region(&h[4], sat, out);
    assert(out[0] == 128 && out[1] == 128 && out[2] == 128);
    const unsigned char pastel[][3] = {{200, 120, 110}};
    fill(&h[5], pastel, all, 1);
    region(&h[5], sat, out);
    assert(out[0] >= 200 && out[1] < 120 && out[2] < 110 && out[1] > out[2]);
    const unsigned char vivid[][3] = {{250, 40, 20}};
    fill(&h[6], vivid, all, 1);
    sat.saturation = 200;
    region(&h[6], sat, out);
    assert(out[0] >= 250 && out[1] < 40 && out[2] < 20);
    sat.saturation = 50;
    region(&h[6], sat, out);
    assert(out[0] < 250 && out[1] > 40 && out[2] > 20);

    /* Change score: identical samples 0, a shift of every value by 10 bins 10. */
    static Histogram a[16], b[16];
    for (unsigned r = 0; r < 16; r++) {
        const unsigned char c0[][3] = {{50, 60, 70}}, c1[][3] = {{60, 70, 80}};
        fill(&a[r], c0, all, 1);
        fill(&b[r], c1, all, 1);
    }
    assert(color_tuning_change(a, a) == 0);
    assert(color_tuning_change(a, b) > 9.99 && color_tuning_change(a, b) < 10.01);

    /* Smoothing approaches the new color; a cut jumps; repeats reuse results. */
    ColorTuningState state = {0};
    ColorTuning smooth = off;
    smooth.smoothing = 100;
    unsigned char frame[16][3];
    color_tuning_frame(&state, &smooth, a, 1000, frame);
    assert(frame[0][0] == 50);
    assert(!color_tuning_frame(&state, &smooth, b, 1100, frame));
    double expected = color_light(50) + (color_light(60) - color_light(50)) * (1 - exp(-1.0));
    assert(frame[0][0] == color_encode(expected) && frame[0][0] > 50 && frame[0][0] < 60);
    color_tuning_frame(&state, &smooth, b, 1600, frame);
    assert(frame[0][0] == 60);
    smooth.cut = 5;
    assert(color_tuning_frame(&state, &smooth, a, 1650, frame));
    assert(frame[0][0] == 50 && state.cuts == 1 && state.last_change > 9.9);
    smooth.cut = 20;
    assert(!color_tuning_frame(&state, &smooth, b, 1700, frame));
    assert(frame[0][0] > 50 && frame[0][0] < 60);
    color_tuning_reset(&state);
    color_tuning_frame(&state, &smooth, a, 1750, frame);
    assert(frame[0][0] == 50);

    /* JSON settings: partial updates, validation, file round trip. */
    PlaybackJson j = {0};
    if (playback_json_init(&j)) {
        ColorTuning t = off;
        assert(color_tuning_parse(&j, "{}", &t) && !memcmp(&t, &off, sizeof(t)));
        assert(color_tuning_parse(&j, "{\"mean\":\"highlight\",\"saturation\":130}", &t));
        assert(t.mean == TUNING_MEAN_HIGHLIGHT && t.saturation == 130 && !t.dark_ignore);
        assert(color_tuning_parse(&j, "{\"darkIgnore\":60,\"smoothing\":200,\"cut\":20}", &t));
        assert(t.mean == TUNING_MEAN_HIGHLIGHT && t.dark_ignore == 60 && t.smoothing == 200 &&
               t.cut == 20 && color_tuning_active(&t));
        ColorTuning keep = t;
        const char *bad[] = {"[]", "{\"mean\":\"vivid\"}", "{\"mean\":1}", "{\"saturation\":20}",
                             "{\"saturation\":201}", "{\"darkIgnore\":101}", "{\"smoothing\":-1}",
                             "{\"cut\":\"5\"}", "{\"cut\":1.5}", "{\"smoothing\":3000}", "{"};
        for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
            assert(!color_tuning_parse(&j, bad[i], &t));
            assert(!memcmp(&t, &keep, sizeof(t)));
        }
        char text[256];
        color_tuning_json(&t, text, sizeof(text));
        assert(!strcmp(text, "{\"mean\":\"highlight\",\"darkIgnore\":60,\"saturation\":130,"
                             "\"smoothing\":200,\"cut\":20,\"customMean\":\"highlight\","
                             "\"customDarkIgnore\":60,\"customSaturation\":130}"));

        /* Custom values survive switching to a preset and can be selected again. */
        assert(t.has_custom && !strcmp(color_tuning_mode_name(&t), "Custom"));
        ColorTuning preset = t;
        assert(color_tuning_apply_mode(&preset, "Natural") && !strcmp(color_tuning_mode_name(&preset), "Natural"));
        assert(preset.smoothing == 200 && preset.custom_saturation == 130 && preset.custom_dark_ignore == 60);
        assert(color_tuning_apply_mode(&preset, "Custom"));
        assert(preset.mean == TUNING_MEAN_HIGHLIGHT && preset.dark_ignore == 60 && preset.saturation == 130);
        ColorTuning fresh = off;
        assert(!color_tuning_apply_mode(&fresh, "Custom") && !color_tuning_apply_mode(&fresh, "Sharp"));
        assert(color_tuning_parse(&j, "{\"mean\":\"linear\",\"darkIgnore\":50,\"saturation\":120}", &fresh));
        assert(!fresh.has_custom); /* a preset leaves the slot empty */
        assert(color_tuning_parse(&j, "{\"customMean\":\"linear\",\"customDarkIgnore\":10,\"customSaturation\":140}", &fresh));
        assert(fresh.has_custom && fresh.custom_dark_ignore == 10 && fresh.saturation == 120);
        assert(!color_tuning_parse(&j, "{\"customSaturation\":10}", &fresh));
        assert(!color_tuning_parse(&j, "{\"customMean\":\"vivid\"}", &fresh));
        unlink(COLOR_TUNING_PREF);
        ColorTuning loaded = off;
        color_tuning_load(&j, COLOR_TUNING_PREF, &loaded);
        assert(!memcmp(&loaded, &off, sizeof(off)));
        assert(color_tuning_save(COLOR_TUNING_PREF, &t));
        color_tuning_load(&j, COLOR_TUNING_PREF, &loaded);
        assert(!memcmp(&loaded, &t, sizeof(t)));
        FILE *f = fopen(COLOR_TUNING_PREF, "w");
        fputs("{\"saturation\":999}", f);
        fclose(f);
        loaded = off;
        color_tuning_load(&j, COLOR_TUNING_PREF, &loaded);
        assert(!memcmp(&loaded, &off, sizeof(off)));
        unlink(COLOR_TUNING_PREF);
    } else
        puts("SKIP: json-c not available for the settings tests");
    puts("PASS: neutral means, dark pixels, highlights, saturation, change score, smoothing, cuts, "
         "settings");
    return 0;
}
