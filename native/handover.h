#ifndef HYPERDRM_HANDOVER_H
#define HYPERDRM_HANDOVER_H
#include "playback.h"
#include "atomic_file.h"
#ifndef CALIBRATION_ACTIVE
#define CALIBRATION_ACTIVE false
#endif
#ifndef PICCAP_BINARY
#define PICCAP_BINARY                                                                              \
    "/media/developer/apps/usr/palm/services/org.webosbrew.piccap.service/hyperion-webos"
#endif
#ifndef HANDOVER_PREF
#define HANDOVER_PREF                                                                              \
    "/media/developer/apps/usr/palm/services/org.webosbrew.histogramhyperion.service/"             \
    "handover.json"
#endif
static PlaybackJson playback_json;
static bool handover_enabled, piccap_owned, piccap_busy, media_busy, piccap_connected;
enum { MODE_AUTO, MODE_HYPERDRM, MODE_PICCAP };
static unsigned requested_source;
static const char *const source_modes[] = {"Auto", "HyperDRM", "PicCap"};
static PlaybackProtection protection;
static uint64_t protection_at, next_media_probe, next_piccap_probe, handover_cooldown,
    piccap_action_at;
typedef enum {
    SOURCE_HISTOGRAM,
    SOURCE_PICCAP_STARTING,
    SOURCE_PICCAP,
    SOURCE_PICCAP_STOPPING
} CaptureSource;
static CaptureSource capture_source;
static void *service_handle;
static bool (*call_once)(void *, const char *, const char *, Callback, void *, unsigned long *,
                         LSError *);
static bool (*cancel_call)(void *, unsigned long, LSError *);
static unsigned long piccap_token, media_token;
static uint64_t piccap_deadline, media_deadline;
static unsigned clear_samples, piccap_fallbacks;
static bool media_valid; /* last media probe reply parsed as a pipeline list */
static uint64_t clear_since, unknown_since, piccap_disconnected_since;
#define CLEAR_STABLE_MS 2000
#define UNKNOWN_GRACE_MS 1500
#define PICCAP_LOSS_MS 5000
#define PICCAP_FAILURE_COOLDOWN_MS 30000
/* LG C5 (webOS 26): PicCap started within about 15-18 s after HyperDRM
 * initialized its histogram capture, or after protected (SVP) playback ended,
 * reconnects to the receiver every one to two seconds for about 12 s; started
 * later it connects at once, and PicCap restarted on its own is stable. Every
 * PicCap start therefore waits until piccap_histogram_wait_ms have passed since
 * the later of the last successful histogram initialization and the last
 * protected media reading, while the histogram keeps the LEDs alive. The wait
 * is bounded: it never exceeds the same time counted from the moment PicCap
 * became due, even if either event repeats. 0 restores the immediate start. */
#define PICCAP_HISTOGRAM_WAIT_DEFAULT_MS 20000u
#define PICCAP_HISTOGRAM_WAIT_MAX_MS 30000u
static unsigned piccap_histogram_wait_ms = PICCAP_HISTOGRAM_WAIT_DEFAULT_MS;
static uint64_t histogram_started_at, drm_seen_at, piccap_due_since;
static uint64_t piccap_wait_until(void) {
    uint64_t event = histogram_started_at > drm_seen_at ? histogram_started_at : drm_seen_at;
    if (!event || !piccap_due_since)
        return 0;
    uint64_t a = event + piccap_histogram_wait_ms, b = piccap_due_since + piccap_histogram_wait_ms;
    return a < b ? a : b;
}
static TargetConfig piccap_target;
static char piccap_error[128];
static bool piccap_request(int command);
#include "hdmi_input.h"
static inline bool piccap_installed(void) {
    return access(PICCAP_BINARY, X_OK) == 0;
}
static bool source_save_all(bool enabled, unsigned mode, unsigned hdmi_mask) {
    char data[256], inputs[16];
    hdmi_input_mask_json(hdmi_mask, inputs, sizeof(inputs));
    snprintf(data, sizeof(data),
             "{\"piccapHandover\":%s,\"sourceMode\":\"%s\",\"hdmiPiccap\":%s,"
             "\"hdmiPiccapDelayMs\":%u,\"hdmiPiccapKeep\":%s,\"piccapHistogramWaitMs\":%u}\n",
             enabled ? "true" : "false", source_modes[mode], inputs, hdmi_input.delay_ms,
             hdmi_input.keep ? "true" : "false", piccap_histogram_wait_ms);
    return atomic_replace(HANDOVER_PREF, data, strlen(data)) != SAVE_UNCHANGED;
}
static bool source_save(bool enabled, unsigned mode) {
    return source_save_all(enabled, mode, hdmi_input.mask);
}
static bool handover_save(bool enabled) {
    return source_save(enabled, requested_source);
}
static void handover_load(void) {
    int fd = open(HANDOVER_PREF, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return;
    char text[320];
    ssize_t n = read(fd, text, sizeof(text) - 1);
    close(fd);
    if (n > 0) {
        text[n] = 0;
        void *root = playback_json.parse(text);
        handover_enabled = playback_true(&playback_json, root, "piccapHandover");
        for (unsigned mode = MODE_AUTO; mode <= MODE_PICCAP; mode++)
            if (playback_is(&playback_json, root, "sourceMode", source_modes[mode]))
                requested_source = mode;
        unsigned mask;
        if (hdmi_input_mask_parse(&playback_json,
                                  playback_field(&playback_json, root, "hdmiPiccap"), &mask))
            hdmi_input.mask = mask;
        void *delay = playback_field(&playback_json, root, "hdmiPiccapDelayMs");
        if (delay && playback_json.type(delay) == 3) {
            char *end = NULL;
            long ms = strtol(playback_json.string(delay), &end, 10);
            if (end && !*end && ms >= 0 && ms <= (long)HDMI_DELAY_MAX_MS)
                hdmi_input.delay_ms = (unsigned)ms;
        }
        hdmi_input.keep = playback_true(&playback_json, root, "hdmiPiccapKeep");
        void *wait = playback_field(&playback_json, root, "piccapHistogramWaitMs");
        if (wait && playback_json.type(wait) == 3) {
            char *end = NULL;
            long ms = strtol(playback_json.string(wait), &end, 10);
            if (end && !*end && ms >= 0 && ms <= (long)PICCAP_HISTOGRAM_WAIT_MAX_MS)
                piccap_histogram_wait_ms = (unsigned)ms;
        }
        if (root)
            playback_json.put(root);
    }
}
/* PicCap is required regardless of playback state: manual PicCap mode, or Auto
 * mode with a confirmed foreground HDMI input that the user set to PicCap, or
 * PicCap kept after leaving such an input (see hdmi_input.h). */
static bool piccap_forced(void) {
    return requested_source == MODE_PICCAP ||
           (requested_source == MODE_AUTO && (hdmi_input_piccap() || hdmi_input.kept));
}
static bool media_reply(void *h, void *m, void *ctx) {
    (void)h;
    (void)ctx;
    media_busy = false;
    media_token = 0;
    protection = playback_classify_valid(&playback_json, payload(m), &media_valid);
    protection_at = milliseconds();
    if (protection == PLAYBACK_CLEAR) {
        if (!clear_samples)
            clear_since = protection_at;
        if (clear_samples < 3)
            clear_samples++;
        unknown_since = 0;
    } else {
        clear_samples = 0;
        clear_since = 0;
        if (protection == PLAYBACK_UNKNOWN && !unknown_since)
            unknown_since = protection_at;
        else if (protection == PLAYBACK_PROTECTED) {
            unknown_since = 0;
            drm_seen_at = protection_at; /* PicCap waits after this too */
        }
    }
    return true;
}
/* Commands: 0 status, 1 start, 2 stop, 3 getSettings, 4 setSettings,
 * 5 check whether an externally started PicCap can be adopted. */
static bool piccap_reply(void *h, void *m, void *ctx) {
    (void)h;
    int command = (int)(intptr_t)ctx;
    piccap_busy = false;
    piccap_token = 0;
    void *root = playback_json.parse(payload(m));
    bool ok = playback_true(&playback_json, root, "returnValue");
    if (command == 0) {
        void *running = playback_field(&playback_json, root, "isRunning");
        if (ok && running && playback_json.type(running) == 1) {
            bool active = playback_json.boolean(running);
            piccap_connected = playback_true(&playback_json, root, "connected");
            if (active) {
                if (capture_source == SOURCE_PICCAP_STARTING)
                    capture_source = SOURCE_PICCAP;
                if (piccap_connected)
                    piccap_disconnected_since = 0;
                else if (!piccap_disconnected_since)
                    piccap_disconnected_since = milliseconds();
            } else if (capture_source != SOURCE_PICCAP_STARTING ||
                       milliseconds() - piccap_action_at >= 2000) {
                if (capture_source != SOURCE_PICCAP_STOPPING)
                    handover_cooldown = milliseconds() + 10000;
                piccap_owned = false;
                capture_source = SOURCE_HISTOGRAM;
                piccap_connected = false;
                piccap_disconnected_since = 0;
                if (handover_cooldown < milliseconds() + 3000)
                    handover_cooldown = milliseconds() + 3000;
                if (!retries.paused)
                    retries.due = milliseconds();
            }
        } else if (!piccap_installed()) {
            piccap_owned = false;
            capture_source = SOURCE_HISTOGRAM;
            piccap_connected = false;
        }
    } else if (command == 5 && capture_source == SOURCE_PICCAP_STARTING) {
        void *running = playback_field(&playback_json, root, "isRunning");
        if (ok && running && playback_json.type(running) == 1) {
            if (playback_json.boolean(running)) {
                capture_source = SOURCE_PICCAP;
                piccap_connected = playback_true(&playback_json, root, "connected");
                piccap_disconnected_since = piccap_connected ? 0 : milliseconds();
            } else if (!piccap_request(1)) {
                capture_source = SOURCE_PICCAP_STOPPING;
                snprintf(piccap_error, sizeof(piccap_error), "Cannot start PicCap");
            }
        } else {
            capture_source = SOURCE_PICCAP_STOPPING;
            snprintf(piccap_error, sizeof(piccap_error), "Cannot read PicCap status");
        }
    } else if (command == 3 && capture_source == SOURCE_PICCAP_STARTING) {
        void *port = playback_field(&playback_json, root, "port"),
             *socket = playback_field(&playback_json, root, "unix-socket");
        bool same =
            ok &&
            playback_is(&playback_json, root, "address", target_piccap_host(&piccap_target)) &&
            port && playback_json.type(port) == 3 &&
            strtoul(playback_json.string(port), NULL, 10) == piccap_target.piccap_port && socket &&
            playback_json.type(socket) == 1 && !playback_json.boolean(socket);
        if (ok) {
            int command = same ? (piccap_forced() ? 5 : 1) : 4;
            if (!piccap_request(command)) {
                capture_source = SOURCE_PICCAP_STOPPING;
                snprintf(piccap_error, sizeof(piccap_error), "PicCap endpoint request failed");
            }
        } else {
            capture_source = SOURCE_PICCAP_STOPPING;
            snprintf(piccap_error, sizeof(piccap_error), "Cannot read PicCap settings");
        }
    } else if (command == 4) {
        if (!ok) {
            capture_source = SOURCE_PICCAP_STOPPING;
            snprintf(piccap_error, sizeof(piccap_error), "PicCap rejected receiver settings");
        }
        /* setSettings restarts PicCap itself; status confirms ownership. */
    } else if (command == 1 && !ok) {
        capture_source = SOURCE_PICCAP_STOPPING;
        handover_cooldown = milliseconds() + 10000;
    }
    if (command >= 3 && capture_source == SOURCE_PICCAP_STOPPING)
        handover_cooldown = milliseconds() + 10000;
    if (root)
        playback_json.put(root);
    next_piccap_probe = milliseconds() + 500;
    if (command == 2)
        piccap_request(0);
    return true;
}
static bool piccap_request(int command) {
    if (piccap_busy)
        return false;
    const char *uri = command == 3   ? "luna://org.webosbrew.piccap.service/getSettings"
                      : command == 4 ? "luna://org.webosbrew.piccap.service/setSettings"
                      : command == 1 ? "luna://org.webosbrew.piccap.service/start"
                      : command == 2 ? "luna://org.webosbrew.piccap.service/stop"
                                     : "luna://org.webosbrew.piccap.service/status";
    LSError e;
    error_init(&e);
    char data[160];
    snprintf(data, sizeof(data), "{\"address\":\"%s\",\"port\":%u,\"unix-socket\":false}",
             target_piccap_host(&piccap_target), piccap_target.piccap_port);
    piccap_busy = call_once(service_handle, uri, command == 4 ? data : "{}", piccap_reply,
                            (void *)(intptr_t)command, &piccap_token, &e);
    piccap_deadline = milliseconds() + 3000;
    error_free(&e);
    if (command && command != 5)
        piccap_action_at = milliseconds();
    return piccap_busy;
}
static void select_manual_source(unsigned selection, bool histogram_running, bool starting,
                                 uint64_t now) {
    if (retries.paused)
        retry_reset(&retries);
    if (selection == MODE_PICCAP)
        handover_cooldown = 0;
    else if (!piccap_owned && !histogram_running && piccap_installed()) {
        /* Confirm the stop before opening the histogram, even if PicCap was
         * started independently. */
        piccap_owned = true;
        capture_source = SOURCE_PICCAP_STOPPING;
        next_piccap_probe = 0;
    }
    if (!piccap_owned && !histogram_running && !starting)
        retry_source_transition(&retries, now);
}
/* Return true while PicCap owns capture or a stop confirmation is pending. */
static bool handover_tick(bool allow_capture) {
    uint64_t now = milliseconds();
    if (media_busy && now >= media_deadline) {
        LSError e;
        error_init(&e);
        cancel_call(service_handle, media_token, &e);
        error_free(&e);
        media_busy = false;
        media_token = 0;
        media_valid = false;
        protection = PLAYBACK_UNKNOWN;
        clear_samples = 0;
        clear_since = 0;
        if (!unknown_since)
            unknown_since = now;
    }
    if (piccap_busy && now >= piccap_deadline) {
        snprintf(piccap_error, sizeof(piccap_error), "PicCap request timed out");
        LSError e;
        error_init(&e);
        cancel_call(service_handle, piccap_token, &e);
        error_free(&e);
        piccap_busy = false;
        piccap_token = 0;
        capture_source = SOURCE_PICCAP_STOPPING;
        next_piccap_probe = 0;
    }
    /* The probe also runs for the per-input HDMI rule: a PicCap kept outside
     * HDMI must stop on protected playback (see hdmi_input.h). */
    bool hdmi_rule = hdmi_input.mask && requested_source != MODE_HYPERDRM;
    if (allow_capture && (handover_enabled || hdmi_rule) && !media_busy && now >= next_media_probe &&
        !retries.paused && playback_json.lib && piccap_installed()) {
        LSError e;
        error_init(&e);
        media_busy = call_once(service_handle, "luna://com.webos.media/getActivePipelines", "{}",
                               media_reply, NULL, &media_token, &e);
        media_deadline = now + 3000;
        error_free(&e);
        next_media_probe = now + 1000;
    }
    if (protection == PLAYBACK_CLEAR && now - protection_at >= 3000) {
        protection = PLAYBACK_UNKNOWN;
        clear_samples = 0;
        clear_since = 0;
        if (!unknown_since)
            unknown_since = now;
    }
    /* Mask first: with no input selected this adds no work to the 5 ms tick.
     * Keep reading in manual PicCap mode too, so a switch back to Auto while a
     * PicCap input is on screen does not stop and restart PicCap. */
    hdmi_input_tick(now, hdmi_input.mask && allow_capture && !CALIBRATION_ACTIVE &&
                             requested_source != MODE_HYPERDRM &&
                             target_piccap_compatible(&target) && piccap_installed() &&
                             !retries.paused && !retries.blocked);
    /* Clear the keep latch first; set it only while PicCap runs for a settled
     * input. It needs a fresh, well-formed media probe without protected
     * playback and a known foreground; DRM, a failed or missing probe, any
     * other HDMI input and an input no longer set to PicCap end it. */
    bool keep_ok = hdmi_input.keep && requested_source == MODE_AUTO && piccap_owned &&
                   capture_source != SOURCE_PICCAP_STOPPING && protection != PLAYBACK_PROTECTED &&
                   media_valid && protection_at && now - protection_at < 5000 &&
                   hdmi_input_known(now);
    if (!keep_ok || (hdmi_input.kept && (!hdmi_input_enabled(hdmi_input.kept_input) ||
                                         (hdmi_input.active &&
                                          hdmi_input.active != hdmi_input.kept_input))))
        hdmi_input.kept = false;
    else if (!hdmi_input.kept && hdmi_input_piccap() && capture_source == SOURCE_PICCAP) {
        hdmi_input.kept = true;
        hdmi_input.kept_input = hdmi_input.active;
    }
    bool forced = piccap_forced();
    bool session = allow_capture && !CALIBRATION_ACTIVE && (forced || (requested_source == MODE_AUTO && handover_enabled)) && target_piccap_compatible(&target) &&
                   piccap_installed() && !retries.paused && !retries.blocked;
    bool clear = session && (forced || (protection == PLAYBACK_CLEAR && now - protection_at < 3000));
    bool due = clear && (forced || (clear_samples >= 3 && now - clear_since >= CLEAR_STABLE_MS)) &&
               now >= handover_cooldown;
    if (!due || capture_source != SOURCE_HISTOGRAM)
        piccap_due_since = 0;
    else if (!piccap_due_since)
        piccap_due_since = now;
    bool stable = due && (!piccap_wait_until() || now >= piccap_wait_until());
    if (capture_source == SOURCE_HISTOGRAM && stable) {
        piccap_target = target;
        piccap_error[0] = 0;
        piccap_disconnected_since = now;
        release_capture(false);
        retries.due = 0;
        piccap_owned = true;
        capture_source = SOURCE_PICCAP_STARTING;
        if (!piccap_request(3)) {
            capture_source = SOURCE_PICCAP_STOPPING;
            handover_cooldown = now + PICCAP_FAILURE_COOLDOWN_MS;
        }
    }
    bool grace = protection == PLAYBACK_UNKNOWN && unknown_since &&
                 now - unknown_since < UNKNOWN_GRACE_MS && capture_source == SOURCE_PICCAP;
    bool lost = piccap_owned && capture_source == SOURCE_PICCAP && piccap_disconnected_since &&
                now - piccap_disconnected_since >= PICCAP_LOSS_MS;
    if (lost) {
        snprintf(piccap_error, sizeof(piccap_error),
                 "PicCap receiver disconnected; histogram fallback");
        piccap_fallbacks++;
        handover_cooldown = now + PICCAP_FAILURE_COOLDOWN_MS;
    }
    if (piccap_owned &&
        (!session || (!clear && !grace) || lost || strcmp(piccap_target.host, target.host) ||
         piccap_target.piccap_port != target.piccap_port) &&
        capture_source != SOURCE_PICCAP_STOPPING) {
        capture_source = SOURCE_PICCAP_STOPPING;
        next_piccap_probe = 0;
    }
    if (piccap_owned && !piccap_busy && now >= next_piccap_probe) {
        if (capture_source == SOURCE_PICCAP_STOPPING)
            piccap_request(2);
        else
            piccap_request(0);
        next_piccap_probe = now + 1000;
    }
    return piccap_owned;
}
#endif
