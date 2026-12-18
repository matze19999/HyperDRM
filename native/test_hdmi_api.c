#define DEV_MODE "/tmp/hyperdrm-hdmi-api-marker"
#define TARGET_PREF "/tmp/hyperdrm-hdmi-api-target.json"
#define HANDOVER_PREF "/tmp/hyperdrm-hdmi-api-handover.json"
#define PICCAP_BINARY "/bin/sh"
#define main service_entry_point
#include "service.c"
#undef main
#include <assert.h>
static char answer[16384];
static bool fake_reply(void *h, void *m, const char *s, LSError *e) {
    (void)h;
    (void)m;
    (void)e;
    snprintf(answer, sizeof(answer), "%s", s);
    return true;
}
static const char *fake_payload(void *m) {
    return m;
}
static bool fake_error_init(LSError *e) {
    memset(e, 0, sizeof(*e));
    return true;
}
static void fake_error_free(LSError *e) {
    (void)e;
}
static bool fake_call(void *h, const char *u, const char *p, Callback cb, void *ctx,
                      unsigned long *t, LSError *e) {
    (void)h;
    (void)u;
    (void)p;
    (void)cb;
    (void)ctx;
    (void)t;
    (void)e;
    return false;
}
static bool fake_cancel(void *h, unsigned long t, LSError *e) {
    (void)h;
    (void)t;
    (void)e;
    return true;
}
static void request(const char *body, bool ok) {
    answer[0] = 0;
    assert(hdmi_piccap((void *)1, (void *)body, NULL));
    assert(ok == (strstr(answer, "\"returnValue\":true") != NULL));
}
static void saved(const char *expected) {
    char text[256] = "";
    FILE *f = fopen(HANDOVER_PREF, "r");
    assert(f);
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = 0;
    assert(strstr(text, expected));
}
int main(void) {
    (void)service_entry_point;
    reply = fake_reply;
    payload = fake_payload;
    error_init = fake_error_init;
    error_free = fake_error_free;
    call_once = fake_call;
    cancel_call = fake_cancel;
    assert(playback_json_init(&playback_json));
    unlink(HANDOVER_PREF);
    if (geteuid() != 0) {
        request("{\"input\":1,\"enabled\":true}", false);
        puts("SKIP: HDMI API persistence needs root (service requires root)");
        return 0;
    }
    /* Invalid requests change nothing. */
    request("", false);
    request("{}", false);
    request("{\"input\":0,\"enabled\":true}", false);
    request("{\"input\":5,\"enabled\":true}", false);
    request("{\"input\":\"1\",\"enabled\":true}", false);
    request("{\"input\":1,\"enabled\":\"yes\"}", false);
    request("{\"input\":1.5,\"enabled\":true}", false);
    request("{\"input\":1,\"enabled\":true} trailing", false);
    assert(hdmi_input.mask == 0 && access(HANDOVER_PREF, F_OK) != 0);

    /* Enabling persists together with the existing handover preferences. */
    handover_enabled = true;
    requested_source = MODE_AUTO;
    request("{\"input\":1,\"enabled\":true}", true);
    assert(hdmi_input.mask == 1 && strstr(answer, "\"hdmiPiccap\":[1]"));
    saved("\"piccapHandover\":true,\"sourceMode\":\"Auto\",\"hdmiPiccap\":[1]");
    request("{\"input\":3,\"enabled\":true}", true);
    saved("\"hdmiPiccap\":[1,3]");
    request("{\"input\":3,\"enabled\":true}", true); /* idempotent */
    assert(hdmi_input.mask == 5);

    /* Source mode and Auto PicCap saves keep the HDMI selection. */
    assert(source_save(false, MODE_HYPERDRM));
    saved("\"piccapHandover\":false,\"sourceMode\":\"HyperDRM\",\"hdmiPiccap\":[1,3]");
    assert(source_save(true, MODE_AUTO));

    /* Reload from disk. */
    hdmi_input.mask = 0;
    handover_enabled = false;
    handover_load();
    assert(hdmi_input.mask == 5 && handover_enabled && requested_source == MODE_AUTO);

    /* A preference file from older versions has no HDMI field. */
    FILE *f = fopen(HANDOVER_PREF, "w");
    assert(f);
    fputs("{\"piccapHandover\":true,\"sourceMode\":\"Auto\"}\n", f);
    fclose(f);
    hdmi_input.mask = 0;
    handover_load();
    assert(hdmi_input.mask == 0 && handover_enabled);
    /* A corrupted HDMI field is ignored instead of enabling inputs. */
    f = fopen(HANDOVER_PREF, "w");
    assert(f);
    fputs("{\"piccapHandover\":true,\"sourceMode\":\"Auto\",\"hdmiPiccap\":[1,9]}\n", f);
    fclose(f);
    handover_load();
    assert(hdmi_input.mask == 0);
    hdmi_input.mask = 5;

    /* Disabling one input keeps the other. */
    request("{\"input\":1,\"enabled\":false}", true);
    assert(hdmi_input.mask == 4);
    saved("\"hdmiPiccap\":[3]");

    /* Status reports the selection. */
    assert(status((void *)1, (void *)"{}", NULL));
    assert(strstr(answer, "\"hdmiPiccap\":[3],\"foregroundHdmi\":0,\"hdmiPiccapActive\":false"));

    /* MQTT commands use the same validated path. */
    char result[512];
    strcpy(mqtt_config.id, "hdr-test");
    command_reply = result;
    mqtt_on_command("hyperdrm/hdr-test/set/hdmi2Piccap", "ON");
    assert(hdmi_input.mask == 6);
    mqtt_on_command("hyperdrm/hdr-test/set/hdmi3Piccap", "OFF");
    assert(hdmi_input.mask == 2);
    mqtt_on_command("hyperdrm/hdr-test/set/hdmi5Piccap", "ON");
    mqtt_on_command("hyperdrm/hdr-test/set/hdmi1Piccapx", "ON");
    mqtt_on_command("hyperdrm/hdr-test/set/hdmi1Piccap", "MAYBE");
    mqtt_on_command("hyperdrm/hdr-test/set/hdmi0Piccap", "ON");
    assert(hdmi_input.mask == 2);
    saved("\"hdmiPiccap\":[2]");

    /* Settle delay: validation, persistence, legacy default, MQTT. */
    assert(hdmi_input.delay_ms == 2000);
    const char *bad[] = {"", "{}", "{\"delayMs\":-1}", "{\"delayMs\":15001}", "{\"delayMs\":\"2000\"}",
                         "{\"delayMs\":1.5}", "{\"delayMs\":2000} x", "{\"delay\":2000}"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        answer[0] = 0;
        assert(hdmi_piccap_delay((void *)1, (void *)bad[i], NULL));
        assert(strstr(answer, "\"returnValue\":false") && hdmi_input.delay_ms == 2000);
    }
    answer[0] = 0;
    assert(hdmi_piccap_delay((void *)1, (void *)"{\"delayMs\":4500}", NULL));
    assert(strstr(answer, "\"hdmiPiccapDelayMs\":4500") && hdmi_input.delay_ms == 4500);
    saved("\"hdmiPiccap\":[2],\"hdmiPiccapDelayMs\":4500");
    assert(hdmi_piccap_delay((void *)1, (void *)"{\"delayMs\":0}", NULL) && hdmi_input.delay_ms == 0);
    assert(hdmi_piccap_delay((void *)1, (void *)"{\"delayMs\":15000}", NULL) && hdmi_input.delay_ms == 15000);
    hdmi_input.delay_ms = 1;
    handover_load();
    assert(hdmi_input.delay_ms == 15000 && hdmi_input.mask == 2);
    f = fopen(HANDOVER_PREF, "w");
    assert(f);
    fputs("{\"piccapHandover\":true,\"sourceMode\":\"Auto\",\"hdmiPiccap\":[2],\"hdmiPiccapDelayMs\":99999}\n", f);
    fclose(f);
    hdmi_input.delay_ms = 2000;
    handover_load();
    assert(hdmi_input.delay_ms == 2000);
    mqtt_on_command("hyperdrm/hdr-test/set/hdmiPiccapDelayMs", "3500.0");
    assert(hdmi_input.delay_ms == 3500);
    mqtt_on_command("hyperdrm/hdr-test/set/hdmiPiccapDelayMs", "2000");
    assert(hdmi_input.delay_ms == 2000);
    const char *mqtt_bad[] = {"abc", "", "-500", "20000", "1500.5", "nan", "inf", "2000x"};
    for (size_t i = 0; i < sizeof(mqtt_bad) / sizeof(mqtt_bad[0]); i++) {
        mqtt_on_command("hyperdrm/hdr-test/set/hdmiPiccapDelayMs", mqtt_bad[i]);
        assert(hdmi_input.delay_ms == 2000);
    }
    assert(status((void *)1, (void *)"{}", NULL) && strstr(answer, "\"hdmiPiccapDelayMs\":2000"));

    /* Histogram wait: validation, persistence, MQTT, status. */
    assert(piccap_histogram_wait_ms == 20000);
    const char *wait_bad[] = {"{\"delayMs\":-1}", "{\"delayMs\":30001}", "{\"delayMs\":\"1\"}", "{}", ""};
    for (size_t i = 0; i < sizeof(wait_bad) / sizeof(wait_bad[0]); i++) {
        answer[0] = 0;
        assert(piccap_histogram_wait((void *)1, (void *)wait_bad[i], NULL));
        assert(strstr(answer, "\"returnValue\":false") && piccap_histogram_wait_ms == 20000);
    }
    assert(piccap_histogram_wait((void *)1, (void *)"{\"delayMs\":30000}", NULL));
    assert(strstr(answer, "\"piccapHistogramWaitMs\":30000") && piccap_histogram_wait_ms == 30000);
    saved("\"hdmiPiccapDelayMs\":2000,\"hdmiPiccapKeep\":false,\"piccapHistogramWaitMs\":30000");
    piccap_histogram_wait_ms = 1;
    handover_load();
    assert(piccap_histogram_wait_ms == 30000 && hdmi_input.delay_ms == 2000);
    const char *wait_files[] = {"99999", "-1", "\"20000\"", "1.5", "null"};
    for (size_t i = 0; i < sizeof(wait_files) / sizeof(wait_files[0]); i++) {
        f = fopen(HANDOVER_PREF, "w");
        assert(f);
        fprintf(f, "{\"piccapHandover\":true,\"sourceMode\":\"Auto\",\"hdmiPiccap\":[2],"
                   "\"piccapHistogramWaitMs\":%s}\n", wait_files[i]);
        fclose(f);
        handover_load();
        assert(piccap_histogram_wait_ms == 30000);
    }
    mqtt_on_command("hyperdrm/hdr-test/set/piccapHistogramWaitMs", "12000.0");
    assert(piccap_histogram_wait_ms == 12000);
    mqtt_on_command("hyperdrm/hdr-test/set/piccapHistogramWaitMs", "30500");
    mqtt_on_command("hyperdrm/hdr-test/set/piccapHistogramWaitMs", "x");
    assert(piccap_histogram_wait_ms == 12000);
    /* The normal delay keeps its own 15 s limit. */
    mqtt_on_command("hyperdrm/hdr-test/set/hdmiPiccapDelayMs", "20000");
    assert(hdmi_input.delay_ms == 2000);
    assert(status((void *)1, (void *)"{}", NULL) &&
           strstr(answer, "\"piccapHistogramWaitMs\":12000,\"histogramStartedAgoMs\":-1,\"drmSeenAgoMs\":-1,\"piccapWaitMs\":0"));
    histogram_started_at = milliseconds();
    assert(status((void *)1, (void *)"{}", NULL) && strstr(answer, "\"histogramStartedAgoMs\":0"));
    histogram_started_at = 0;
    assert(piccap_histogram_wait((void *)1, (void *)"{\"delayMs\":20000}", NULL));
    /* An older file with the earlier DRM wait field loads without error. */
    f = fopen(HANDOVER_PREF, "w");
    assert(f);
    fputs("{\"piccapHandover\":true,\"sourceMode\":\"Auto\",\"hdmiPiccap\":[2],\"hdmiPiccapDelayMs\":2000,"
          "\"hdmiPiccapDrmDelayMs\":20000}\n", f);
    fclose(f);
    handover_load();
    assert(piccap_histogram_wait_ms == 20000 && hdmi_input.mask == 2 && !hdmi_input.keep);

    /* Keep PicCap outside HDMI: validation, persistence, MQTT, status. */
    const char *keep_bad[] = {"{\"enabled\":1}", "{}", "", "{\"enabled\":\"true\"}", "{\"enabled\":true} x"};
    for (size_t i = 0; i < sizeof(keep_bad) / sizeof(keep_bad[0]); i++) {
        answer[0] = 0;
        assert(hdmi_piccap_keep((void *)1, (void *)keep_bad[i], NULL));
        assert(strstr(answer, "\"returnValue\":false") && !hdmi_input.keep);
    }
    assert(hdmi_piccap_keep((void *)1, (void *)"{\"enabled\":true}", NULL));
    assert(strstr(answer, "\"hdmiPiccapKeep\":true") && hdmi_input.keep);
    saved("\"hdmiPiccapKeep\":true");
    hdmi_input.keep = false;
    handover_load();
    assert(hdmi_input.keep);
    assert(status((void *)1, (void *)"{}", NULL) &&
           strstr(answer, "\"hdmiPiccapKeep\":true,\"hdmiPiccapKept\":false"));
    hdmi_input.kept = true;
    mqtt_on_command("hyperdrm/hdr-test/set/hdmiPiccapKeep", "maybe");
    assert(hdmi_input.keep && hdmi_input.kept);
    mqtt_on_command("hyperdrm/hdr-test/set/hdmiPiccapKeep", "OFF");
    assert(!hdmi_input.keep && !hdmi_input.kept);
    saved("\"hdmiPiccapKeep\":false");
    mqtt_on_command("hyperdrm/hdr-test/set/hdmiPiccapKeep", "ON");
    assert(hdmi_input.keep);
    mqtt_on_command("hyperdrm/hdr-test/set/hdmiPiccapKeep", "OFF");

    /* Discovery and state for every entity fit the MQTT output queue. */
    mqtt.stage = MQTT_READY;
    mqtt.out_len = 0;
    mqtt.error = NULL;
    mqtt_on_ready();
    assert(mqtt.stage == MQTT_READY && !mqtt.error);
    printf("MQTT discovery+state bytes: %zu of %zu\n", mqtt.out_len, sizeof(mqtt.out));
    assert(mqtt.out_len < sizeof(mqtt.out) * 3 / 4);
    assert(strstr(mqtt_last_state, "\"hdmi2Piccap\":\"ON\"") &&
           strstr(mqtt_last_state, "\"hdmi1Piccap\":\"OFF\"") &&
           strstr(mqtt_last_state, "\"foregroundHdmi\":\"None\"") &&
           strstr(mqtt_last_state, "\"hdmiPiccapDelayMs\":2000,\"hdmiPiccapKeep\":\"OFF\",\"piccapHistogramWaitMs\":20000"));
    unlink(HANDOVER_PREF);
    unlink(TARGET_PREF);
    puts("PASS: HDMI API validation, persistence, legacy and corrupt preferences, status, MQTT commands and queue size");
    return 0;
}
