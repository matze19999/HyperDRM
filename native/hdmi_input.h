#ifndef HYPERDRM_HDMI_INPUT_H
#define HYPERDRM_HDMI_INPUT_H
/* Per-input PicCap preference for the TV's HDMI inputs.
 *
 * HDMI resources do not reveal whether HDCP is active, so HDMI never starts
 * PicCap on its own (see playback.h). Instead the user opts in per input,
 * for example a set-top box on HDMI 1, while a console on HDMI 2 keeps the
 * histogram path. The foreground app id names the physical input
 * (com.webos.app.hdmi1 .. hdmi4) regardless of the label given to it.
 *
 * Safety rules:
 * - One bounded request at a time, at most once per HDMI_POLL_MS, with a
 *   reply timeout. A failed request waits for the next poll slot.
 * - A change needs two identical consecutive readings, so a transient or
 *   alternating foreground app cannot make the source flap.
 * - Missing, failed or stale readings mean "no HDMI input", which keeps the
 *   conservative histogram fallback. The stale window covers one lost reply
 *   (timeout, pause, retry and its own timeout), so a single hiccup of the
 *   application manager does not restart PicCap.
 * - Replies from a cancelled or superseded request are ignored.
 * - PicCap is used only after the input has been on screen for delay_ms
 *   (default 2 s, 0-15 s), so a short visit does not start it. The
 *   histogram keeps the LEDs alive until the delay has passed. (Every PicCap
 *   start also waits after a histogram initialization or protected
 *   playback, see handover.h.)
 * - The delay counts as passed only on a reading taken after it ran out, so a
 *   user who already left the input never gets PicCap from an older reading.
 *   Once passed it stays passed for that input (changing the delay later does
 *   not stop a running PicCap); a new input, a reset or a stale timeout
 *   starts it again.
 * - Optional "keep" (off by default): once PicCap runs for a settled input,
 *   it keeps running while the foreground is confirmed to be no HDMI input
 *   (home screen, settings, apps). Restarting PicCap shortly after the
 *   histogram capture was initialized makes it reconnect for ~15-18 s on an LG
 *   C5, so a short trip to the home screen otherwise costs that time. The
 *   handover clears the latch on protected playback, on a failed or stale
 *   media probe, on any other confirmed HDMI input, when the input is no
 *   longer set to PicCap, on stale readings and whenever PicCap is not
 *   running; it never starts PicCap outside HDMI.
 */
#define HDMI_INPUTS 4
#define HDMI_MASK_ALL ((1u << HDMI_INPUTS) - 1)
#define HDMI_POLL_MS 1000
#define HDMI_REPLY_TIMEOUT_MS 2500
/* Last answered poll + one hung request (POLL + TIMEOUT) + pause (POLL)
 * + a retry that may itself take up to TIMEOUT, plus margin. */
#define HDMI_STALE_MS (3 * HDMI_POLL_MS + 2 * HDMI_REPLY_TIMEOUT_MS)
#define HDMI_DELAY_DEFAULT_MS 2000u
#define HDMI_DELAY_MAX_MS 15000u
#define HDMI_FOREGROUND_URI "luna://com.webos.service.applicationmanager/getForegroundAppInfo"

static struct {
    unsigned mask;      /* bit n-1 set: use PicCap while HDMI n is in the foreground */
    unsigned active;    /* confirmed foreground HDMI input 1..4, 0 = none or unknown */
    unsigned candidate; /* latest reading, confirmed by the next identical one */
    bool busy;
    unsigned long token;
    uintptr_t serial;
    uint64_t next_read, deadline, confirmed_at;
    uint64_t candidate_since; /* first reading of the current candidate */
    uint64_t active_since;    /* first reading of the confirmed input */
    unsigned delay_ms;        /* time on screen before PicCap is used */
    bool settled;             /* a reading after the delay confirmed the input */
    bool keep;                /* setting: keep PicCap outside HDMI until DRM or another input */
    bool kept;                /* latch: PicCap from a settled input is being kept */
    unsigned kept_input;      /* the input that set the latch */
} hdmi_input = {.delay_ms = HDMI_DELAY_DEFAULT_MS};

static bool hdmi_input_ready(uint64_t now) {
    return now >= hdmi_input.active_since + hdmi_input.delay_ms;
}

/* Return the HDMI input number for an exact webOS HDMI app id, otherwise 0. */
static unsigned hdmi_input_from_app(const char *app) {
    static const char prefix[] = "com.webos.app.hdmi";
    const size_t length = sizeof(prefix) - 1;
    if (!app || strncmp(app, prefix, length) || app[length] < '1' ||
        app[length] > (char)('0' + HDMI_INPUTS) || app[length + 1])
        return 0;
    return (unsigned)(app[length] - '0');
}

static bool hdmi_input_enabled(unsigned input) {
    return input >= 1 && input <= HDMI_INPUTS && (hdmi_input.mask >> (input - 1)) & 1u;
}

/* True while a confirmed foreground HDMI input is set to PicCap and a reading
 * taken after its delay ran out has confirmed it. */
static bool hdmi_input_piccap(void) {
    return hdmi_input_enabled(hdmi_input.active) && hdmi_input.settled;
}

/* True while a selected input is on screen but its delay has not passed. */
static inline bool hdmi_input_pending(void) {
    return hdmi_input_enabled(hdmi_input.active) && !hdmi_input.settled;
}

/* A reading confirmed the foreground recently (HDMI input or not). */
static bool hdmi_input_known(uint64_t now) {
    return hdmi_input.confirmed_at && now < hdmi_input.confirmed_at + HDMI_STALE_MS;
}

static void hdmi_input_cancel(void) {
    unsigned long token = hdmi_input.token;
    hdmi_input.busy = false;
    hdmi_input.token = 0;
    hdmi_input.serial++; /* invalidate any reply that is still in flight */
    if (token) {
        LSError error;
        error_init(&error);
        cancel_call(service_handle, token, &error);
        error_free(&error);
    }
}

static void hdmi_input_reset(void) {
    hdmi_input_cancel();
    hdmi_input.active = hdmi_input.candidate = 0;
    hdmi_input.next_read = hdmi_input.confirmed_at = 0;
    hdmi_input.candidate_since = hdmi_input.active_since = 0;
    hdmi_input.settled = false;
    hdmi_input.kept = false;
}

static bool hdmi_input_reply(void *h, void *message, void *context) {
    (void)h;
    if (!hdmi_input.busy || (uintptr_t)context != hdmi_input.serial)
        return true;
    hdmi_input.busy = false;
    hdmi_input.token = 0;
    void *root = playback_parse_exact(&playback_json, payload(message));
    void *app = playback_field(&playback_json, root, "appId");
    if (playback_true(&playback_json, root, "returnValue") && app && playback_json.type(app) == 6) {
        unsigned reading = hdmi_input_from_app(playback_json.string(app));
        uint64_t now = milliseconds();
        if (reading == hdmi_input.candidate) {
            if (reading != hdmi_input.active) {
                hdmi_input.active_since = hdmi_input.candidate_since;
                hdmi_input.settled = false;
            }
            hdmi_input.active = reading;
            hdmi_input.confirmed_at = now;
            if (!hdmi_input.settled && hdmi_input_ready(now))
                hdmi_input.settled = true;
        } else {
            hdmi_input.candidate_since = now;
        }
        hdmi_input.candidate = reading;
    }
    /* Invalid replies change nothing; the stale timeout clears the input. */
    if (root)
        playback_json.put(root);
    return true;
}

/* Poll only while the per-input rule can matter. Disabling it drops all state. */
static void hdmi_input_tick(uint64_t now, bool enabled) {
    if (!enabled || !hdmi_input.mask || !playback_json.lib) {
        if (hdmi_input.busy || hdmi_input.active || hdmi_input.candidate || hdmi_input.next_read)
            hdmi_input_reset();
        return;
    }
    if (hdmi_input.busy && now >= hdmi_input.deadline) {
        hdmi_input_cancel();
        hdmi_input.next_read = now + HDMI_POLL_MS; /* pause after a hung request */
    }
    if (hdmi_input.active && now >= hdmi_input.confirmed_at + HDMI_STALE_MS) {
        hdmi_input.active = hdmi_input.candidate = 0;
        hdmi_input.settled = false;
        hdmi_input.kept = false;
    }
    if (hdmi_input.busy || now < hdmi_input.next_read)
        return;
    hdmi_input.next_read = now + HDMI_POLL_MS;
    hdmi_input.deadline = now + HDMI_REPLY_TIMEOUT_MS;
    LSError error;
    error_init(&error);
    hdmi_input.busy = call_once(service_handle, HDMI_FOREGROUND_URI, "{}", hdmi_input_reply,
                                (void *)++hdmi_input.serial, &hdmi_input.token, &error);
    if (!hdmi_input.busy)
        hdmi_input.token = 0;
    error_free(&error);
}

/* Serialize the mask as a JSON array of input numbers, e.g. [1,3]. */
static void hdmi_input_mask_json(unsigned mask, char *out, size_t capacity) {
    size_t used = 0;
    if (capacity < 3)
        return;
    out[used++] = '[';
    for (unsigned input = 1; input <= HDMI_INPUTS; input++)
        if ((mask >> (input - 1)) & 1u && used + 3 < capacity) {
            if (used > 1)
                out[used++] = ',';
            out[used++] = (char)('0' + input);
        }
    out[used++] = ']';
    out[used] = 0;
}

/* Parse a JSON array of input numbers 1..4. Anything else is rejected. */
static bool hdmi_input_mask_parse(PlaybackJson *j, void *array, unsigned *mask) {
    if (!array || j->type(array) != 5 || j->length(array) > HDMI_INPUTS)
        return false;
    unsigned next = 0;
    for (size_t i = 0; i < j->length(array); i++) {
        void *item = j->at(array, i);
        if (!item || j->type(item) != 3)
            return false;
        char *end = NULL;
        long input = strtol(j->string(item), &end, 10);
        if (!end || *end || input < 1 || input > HDMI_INPUTS)
            return false;
        next |= 1u << (input - 1);
    }
    *mask = next;
    return true;
}
#endif
