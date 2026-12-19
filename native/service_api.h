/* Luna API handlers. Included after the shared runtime context. */
#include "service_calibration.h"
#include "color_tuning_config.h"
static bool start_failure(void *h, void *m, const char *message) {
    retry_update(&retries, boot_enabled() && geteuid() == 0, false, milliseconds());
    char json[512];
    snprintf(
        json, sizeof(json),
        "{\"returnValue\":false,\"errorText\":\"%s\",\"retryScheduled\":%s,\"retryBlocked\":%s}",
        message, retries.due ? "true" : "false", retries.blocked ? "true" : "false");
    return respond(h, m, json);
}
static bool start(void *h, void *m, void *ctx) {
    (void)ctx;
    const char *p = m ? payload(m) : NULL;
    if (p && strcmp(p, "{}") != 0)
        return respond(h, m,
                       "{\"returnValue\":false,\"errorText\":\"Start expects an empty object; use "
                       "settings to configure the receiver\"}");
    if (m)
        retry_reset(&retries);
    if (capture_power_suspended) {
        if (!retries.paused && !retries.blocked)
            retries.due = milliseconds();
        return respond(h, m, "{\"returnValue\":true,\"powerPaused\":true,\"retryScheduled\":true}");
    }
    if (piccap_owned)
        return respond(h, m, "{\"returnValue\":true,\"running\":true,\"activeSource\":\"PicCap\"}");
    if (capture_ctx.handle)
        return respond(h, m, "{\"returnValue\":true,\"running\":true}");
    if (!playback_json.lib) {
        set_error("JSON-C is unavailable; cannot start receiver output");
        return start_failure(h, m, "JSON-C is unavailable");
    }
    capture_ctx.frames = 0;
    capture_ctx.revoked = 0;
    last_error[0] = 0;
    capture_ctx.diagnostic[0] = 0;
    if (receiver_runtime.starting)
        return respond(h, m, "{\"returnValue\":true,\"connecting\":true}");
    receiver_runtime.clear_pending = false;
    if (!receiver_begin(milliseconds())) {
        set_error(receiver_error());
        return start_failure(h, m, receiver_error());
    }
    receiver_runtime.starting = true;
    return respond(h, m, "{\"returnValue\":true,\"connecting\":true}");
}
static bool initialize_capture(void *h, void *m) {
    if (!enter_developer_mode()) {
        stop_capture();
        set_error("Developer initialization needs root. Elevate this own service through Homebrew "
                  "Channel.");
        return start_failure(h, m,
                             "Root access is required for temporary LG developer initialization");
    }
    capture_ctx.handle = vt_init(policy);
    if (!leave_developer_mode()) {
        stop_capture();
        retries.blocked = true;
        set_error("Developer marker cleanup failed; manual intervention required");
        return start_failure(h, m, "Developer marker cleanup failed");
    }
    if (!capture_ctx.handle) {
        stop_capture();
        set_error("LG refused histogram initialization");
        return start_failure(
            h, m,
            "LG refused histogram initialization. Another capture source may hold VT_CAPTURE.");
    }
    histogram_started_at = milliseconds(); /* PicCap waits after this (handover.h) */
    if (vt_preset(capture_ctx.handle, 0) != 0) {
        stop_capture();
        set_error("LG histogram preset initialization failed");
        return start_failure(h, m, "Histogram preset failed");
    }
    capture_ctx.preset = capture_ctx.letterbox_mode = 0;
    capture_ctx.capture_due = capture_ctx.settle_until = 0;
    capture_ctx.pending_letterbox = -1;
    capture_ctx.next_border_probe = 0;
    retries.due = 0;
    retries.attempts = 0;
    retries.quick_retries = 0;
    if (capture_ctx.recovery_started) {
        capture_ctx.last_recovery_ms = milliseconds() - capture_ctx.recovery_started;
        capture_ctx.recovery_started = 0;
    }
    return respond(h, m, "{\"returnValue\":true,\"running\":true}");
}
static bool stop(void *h, void *m, void *ctx) {
    (void)ctx;
    calibration_ctx.until = 0;
    retry_pause(&retries);
    bool bridging = bridge_phase != BRIDGE_IDLE;
    stream_close(milliseconds());
    bridge_phase = BRIDGE_IDLE;
    memset(&capture_ctx.continuity, 0, sizeof(capture_ctx.continuity));
    stop_capture();
    if (bridging && !capture_power_suspended && !receiver_ready()) {
        receiver_begin(milliseconds());
        receiver_runtime.clear_pending = true;
    }
    return respond(h, m, "{\"returnValue\":true,\"running\":false}");
}
static bool autostart_request(void *h, void *m, const char *p) {
    bool enabled;
    if (p && strcmp(p, "{\"enabled\":true}") == 0)
        enabled = true;
    else if (p && strcmp(p, "{\"enabled\":false}") == 0)
        enabled = false;
    else
        return respond(h, m, "{\"returnValue\":false,\"errorText\":\"Expected enabled boolean\"}");
    if (geteuid() != 0)
        return respond(
            h, m,
            "{\"returnValue\":false,\"rootRequired\":true,\"errorText\":\"Root access is required "
            "to change autostart. Select Enable Root Access in Overview.\"}");
    if (!set_boot(enabled))
        return respond(
            h, m,
            "{\"returnValue\":false,\"errorText\":\"Cannot update the HyperDRM boot hook. Check "
            "the installed boot script and whether another file occupies the hook path.\"}");
    if (enabled)
        retry_reset(&retries);
    retry_update(&retries, enabled, capture_ctx.handle != NULL, milliseconds());
    return respond(h, m,
                   enabled ? "{\"returnValue\":true,\"autostart\":true}"
                           : "{\"returnValue\":true,\"autostart\":false}");
}
static bool autostart(void *h, void *m, void *ctx) {
    (void)ctx;
    return autostart_request(h, m, payload(m));
}
static bool restart_service(void *h, void *m, void *ctx) {
    (void)ctx;
    if (strcmp(payload(m), "{}"))
        return respond(h, m,
                       "{\"returnValue\":false,\"errorText\":\"Restart expects an empty object\"}");
    bool ok = respond(h, m, "{\"returnValue\":true,\"restarting\":true}");
    quitting = 1;
    return ok;
}
static bool handover_request(void *h, void *m, const char *p) {
    bool enabled;
    if (strcmp(p, "{\"enabled\":true}") == 0)
        enabled = true;
    else if (strcmp(p, "{\"enabled\":false}") == 0)
        enabled = false;
    else
        return respond(h, m, "{\"returnValue\":false,\"errorText\":\"Expected enabled boolean\"}");
    if (!playback_json.lib || geteuid() != 0)
        return respond(
            h, m, "{\"returnValue\":false,\"errorText\":\"Root service and JSON-C are required\"}");
    if (enabled && !piccap_installed())
        return respond(h, m, "{\"returnValue\":false,\"errorText\":\"PicCap is not installed\"}");
    if (!handover_save(enabled))
        return respond(
            h, m,
            "{\"returnValue\":false,\"errorText\":\"Could not save PicCap handover preference\"}");
    handover_enabled = enabled;
    protection = PLAYBACK_UNKNOWN;
    clear_samples = 0;
    clear_since = unknown_since = 0;
    next_media_probe = 0;
    return respond(h, m, "{\"returnValue\":true}");
}
static bool handover(void *h, void *m, void *ctx) {
    (void)ctx;
    return handover_request(h, m, payload(m));
}
/* Per-HDMI-input PicCap preference: {"input":1..4,"enabled":true|false}.
 * Applies in source mode Auto only; manual modes keep their meaning. */
static bool hdmi_piccap_set(void *h, void *m, unsigned input, bool enabled) {
    if (!playback_json.lib || geteuid() != 0)
        return respond(
            h, m, "{\"returnValue\":false,\"errorText\":\"Root service and JSON-C are required\"}");
    if (input < 1 || input > HDMI_INPUTS)
        return respond(h, m, "{\"returnValue\":false,\"errorText\":\"Expected HDMI input 1-4\"}");
    if (enabled && !piccap_installed())
        return respond(h, m, "{\"returnValue\":false,\"errorText\":\"PicCap is not installed\"}");
    unsigned next = enabled ? hdmi_input.mask | (1u << (input - 1))
                            : hdmi_input.mask & ~(1u << (input - 1));
    if (next != hdmi_input.mask) {
        if (!source_save_all(handover_enabled, requested_source, next))
            return respond(
                h, m,
                "{\"returnValue\":false,\"errorText\":\"Could not save HDMI PicCap preference\"}");
        hdmi_input.mask = next & HDMI_MASK_ALL;
    }
    char json[96], inputs[16];
    hdmi_input_mask_json(hdmi_input.mask, inputs, sizeof(inputs));
    snprintf(json, sizeof(json), "{\"returnValue\":true,\"hdmiPiccap\":%s}", inputs);
    return respond(h, m, json);
}
static bool hdmi_piccap_request(void *h, void *m, const char *p) {
    PlaybackJson *j = &playback_json;
    void *root = j->lib && p ? playback_parse_exact(j, p) : NULL;
    void *input = root ? playback_field(j, root, "input") : NULL;
    void *flag = root ? playback_field(j, root, "enabled") : NULL;
    long number = 0;
    bool valid = input && flag && j->type(input) == 3 && j->type(flag) == 1;
    bool enabled = valid && j->boolean(flag);
    if (valid) {
        char *end = NULL;
        number = strtol(j->string(input), &end, 10);
        valid = end && !*end && number >= 1 && number <= HDMI_INPUTS;
    }
    if (root)
        j->put(root);
    if (!valid)
        return respond(h, m,
                       "{\"returnValue\":false,\"errorText\":\"Expected input 1-4 and enabled "
                       "boolean\"}");
    return hdmi_piccap_set(h, m, (unsigned)number, enabled);
}
/* PicCap waits, both {"delayMs":N}:
 * - wait=false: time an HDMI input must be on screen, 0-15000 ms;
 * - wait=true: time after the last histogram start or protected playback before
 *   PicCap starts for a selected HDMI input, 0-30000 ms. */
static bool hdmi_piccap_delay_set(void *h, void *m, long ms, bool wait) {
    if (!playback_json.lib || geteuid() != 0)
        return respond(
            h, m, "{\"returnValue\":false,\"errorText\":\"Root service and JSON-C are required\"}");
    unsigned *field = wait ? &piccap_histogram_wait_ms : &hdmi_input.delay_ms;
    long max = wait ? (long)PICCAP_HISTOGRAM_WAIT_MAX_MS : (long)HDMI_DELAY_MAX_MS;
    if (ms < 0 || ms > max)
        return respond(h, m,
                       wait ? "{\"returnValue\":false,\"errorText\":\"Expected delayMs 0-30000\"}"
                            : "{\"returnValue\":false,\"errorText\":\"Expected delayMs 0-15000\"}");
    unsigned previous = *field;
    if ((unsigned)ms != previous) {
        *field = (unsigned)ms;
        if (!source_save(handover_enabled, requested_source)) {
            *field = previous;
            return respond(
                h, m,
                "{\"returnValue\":false,\"errorText\":\"Could not save PicCap delay\"}");
        }
    }
    char json[96];
    snprintf(json, sizeof(json), "{\"returnValue\":true,\"%s\":%u}",
             wait ? "piccapHistogramWaitMs" : "hdmiPiccapDelayMs", *field);
    return respond(h, m, json);
}
static bool hdmi_piccap_delay_request(void *h, void *m, bool wait) {
    PlaybackJson *j = &playback_json;
    const char *p = payload(m);
    void *root = j->lib && p ? playback_parse_exact(j, p) : NULL;
    void *value = root ? playback_field(j, root, "delayMs") : NULL;
    long ms = -1;
    if (value && j->type(value) == 3) {
        char *end = NULL;
        long parsed = strtol(j->string(value), &end, 10);
        if (end && !*end)
            ms = parsed;
    }
    if (root)
        j->put(root);
    return hdmi_piccap_delay_set(h, m, ms, wait);
}
static bool hdmi_piccap_delay(void *h, void *m, void *ctx) {
    (void)ctx;
    return hdmi_piccap_delay_request(h, m, false);
}
static bool piccap_histogram_wait(void *h, void *m, void *ctx) {
    (void)ctx;
    return hdmi_piccap_delay_request(h, m, true);
}
static bool hdmi_piccap(void *h, void *m, void *ctx) {
    (void)ctx;
    return hdmi_piccap_request(h, m, payload(m));
}
static void apply_hot_target(const TargetConfig *next) {
    if (next->black_bar_detection_disabled != target.black_bar_detection_disabled) {
        capture_ctx.pending_letterbox = -1;
        capture_ctx.candidate_since = 0;
    }
    target = *next;
}

static bool black_bar_detection_request(void *h, void *m, const char *p) {
    PlaybackJson *j = &playback_json;
    void *root = j->lib ? playback_parse_exact(j, p) : NULL;
    void *flag = root ? playback_field(j, root, "enabled") : NULL;
    bool valid = flag && j->type(flag) == 1;
    TargetConfig next = target;
    if (valid)
        next.black_bar_detection_disabled = !j->boolean(flag);
    if (root)
        j->put(root);
    if (!valid)
        return respond(h, m, "{\"returnValue\":false,\"errorText\":\"Expected enabled boolean\"}");
    if (next.black_bar_detection_disabled != target.black_bar_detection_disabled) {
        if (!target_save(TARGET_PREF, &next))
            return respond(h, m, "{\"returnValue\":false,\"errorText\":\"Could not save black bar detection\"}");
        apply_hot_target(&next);
    }
    return respond(h, m, "{\"returnValue\":true}");
}

static bool black_bar_detection(void *h, void *m, void *ctx) {
    (void)ctx;
    return black_bar_detection_request(h, m, payload(m));
}

static bool settings_request(void *h, void *m, const char *p) {
    TargetConfig next = target;
    if (!playback_json.lib || !target_parse(&playback_json, p, &next))
        return respond(h, m,
                       "{\"returnValue\":false,\"errorText\":\"Enter a valid IPv4/IPv6 address, "
                       "integer port (1-65535), receiver and optional API token\"}");
    if (!target_save(TARGET_PREF, &next))
        return respond(
            h, m, "{\"returnValue\":false,\"errorText\":\"Could not save receiver settings\"}");
    /* Histogram settings take effect without reconnecting the receiver. */
    if ((next.black_cutoff != target.black_cutoff ||
         next.black_bar_detection_disabled != target.black_bar_detection_disabled) && !strcmp(next.host, target.host) &&
        !strcmp(next.receiver, target.receiver) && !strcmp(next.output, target.output) &&
        !strcmp(next.token, target.token) && next.port == target.port &&
        next.piccap_port == target.piccap_port &&
        target_capture_interval(&next) == target_capture_interval(&target)) {
        apply_hot_target(&next);
        return respond(h, m, "{\"returnValue\":true}");
    }
    bool active = capture_ctx.handle || receiver_runtime.starting || piccap_owned || retries.due;
    stop_capture();
    stream_close(milliseconds());
    bridge_phase = BRIDGE_IDLE;
    memset(&capture_ctx.continuity, 0, sizeof(capture_ctx.continuity));
    test_close();
    display_reset();
    target = next;
    last_error[0] = 0;
    protection = PLAYBACK_UNKNOWN;
    clear_samples = 0;
    clear_since = unknown_since = 0;
    if (active && !retries.paused && !retries.blocked)
        retries.due = milliseconds();
    return respond(h, m, "{\"returnValue\":true}");
}
static bool settings(void *h, void *m, void *ctx) {
    (void)ctx;
    return settings_request(h, m, payload(m));
}
static bool test_connection(void *h, void *m, void *ctx) {
    (void)ctx;
    if (strcmp(payload(m), "{}") || !playback_json.lib)
        return respond(
            h, m,
            "{\"returnValue\":false,\"errorText\":\"Test requires an empty object and JSON-C\"}");
    if (!test_begin(&target, milliseconds()))
        return respond(
            h, m, "{\"returnValue\":false,\"errorText\":\"A connection test is already running\"}");
    return respond(h, m, "{\"returnValue\":true,\"testing\":true}");
}
#include "service_status.h"

/* Optional histogram color evaluation; every option is off by default.
 * {} reports the settings, any subset of the keys changes and saves them. */
static bool color_tuning_request(void *h, void *m, const char *p) {
    ColorTuning next = color_tuning;
    if (!playback_json.lib || !color_tuning_parse(&playback_json, p, &next))
        return respond(h, m,
                       "{\"returnValue\":false,\"errorText\":\"Expected mean (encoded, linear, "
                       "highlight), darkIgnore 0-100, saturation 50-200, smoothing 0-2000 ms, "
                       "cut 0-255\"}");
    if (memcmp(&next, &color_tuning, sizeof(next)) != 0) {
        if (!color_tuning_save(COLOR_TUNING_PREF, &next))
            return respond(h, m,
                           "{\"returnValue\":false,\"errorText\":\"Could not save color tuning\"}");
        color_tuning = next;
        color_tuning_reset(&color_tuning_state);
    }
    char settings[256], json[448];
    color_tuning_json(&color_tuning, settings, sizeof(settings));
    snprintf(json, sizeof(json),
             "{\"returnValue\":true,\"settings\":%s,\"active\":%s,\"lastChange\":%.1f,"
             "\"cuts\":%u}",
             settings, color_tuning_active(&color_tuning) ? "true" : "false",
             color_tuning_state.last_change, color_tuning_state.cuts);
    return respond(h, m, json);
}
/* Sets the color mode or scene-cut switch the way the app does (used by MQTT). */
static bool color_tuning_set(const char *mode, int scene_cuts) {
    ColorTuning next = color_tuning;
    if (mode && !color_tuning_apply_mode(&next, mode))
        return false;
    if (scene_cuts >= 0) {
        next.smoothing = scene_cuts ? TUNING_SCENE_SMOOTHING : 0;
        next.cut = scene_cuts ? TUNING_SCENE_CUT : 0;
    }
    if (memcmp(&next, &color_tuning, sizeof(next)) != 0) {
        if (!color_tuning_save(COLOR_TUNING_PREF, &next))
            return false;
        color_tuning = next;
        color_tuning_reset(&color_tuning_state);
    }
    return true;
}
static bool color_tuning_method(void *h, void *m, void *ctx) {
    (void)ctx;
    return color_tuning_request(h, m, payload(m));
}
