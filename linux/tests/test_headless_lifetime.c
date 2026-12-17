// Exercise the real creation, mode and delete handlers without a compositor.
#include "host/tr_host_internal.h"

#include <stdio.h>
#include <string.h>

#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #cond); return 1; \
} } while (0)

static int status;
static int ensure_result;
static uint64_t now_ms = 1000;

uint64_t tr_host_now_ms(void) { return now_ms; }
void tr_host_wake_reaper(tr_host_t *host) { (void)host; }
bool tr_host_update_idle_state_locked(tr_host_t *host) { return host->dynamic_headless; }
void tr_input_set_output(tr_input_t *in, const char *id) { (void)in; (void)id; }
void tr_host_write_display_json(tr_jb_t *jb, const tr_display_t *d) { (void)jb; (void)d; }
int tr_capture_list_displays(tr_display_t *out, int max) { (void)out; (void)max; return 0; }
int tr_capture_remove_headless(const char *name) { return strcmp(name, "TAILREMOTE"); }
int tr_capture_ensure_headless(int w, int h, int fps, float scale, char *name, size_t cap) {
    (void)w; (void)h; (void)fps; (void)scale;
    if (ensure_result) return ensure_result;
    snprintf(name, cap, "TAILREMOTE");
    return 0;
}
int tailhttp_send_json(tailhttp_conn_t *conn, int code, const char *json, size_t len, const char *headers) {
    (void)conn; (void)json; (void)len; (void)headers;
    status = code;
    return 0;
}
int tailhttp_send_error(tailhttp_conn_t *conn, int code, const char *message, const char *tag, bool auth) {
    (void)conn; (void)message; (void)tag; (void)auth;
    status = code;
    return 0;
}

static int request(tr_host_t *host, const char *method, const char *path) {
    char body[] = "{\"width\":1280,\"height\":720,\"hiDPI\":true}";
    tailhttp_req_t req = { .body = body, .body_len = sizeof(body) - 1 };
    snprintf(req.method, sizeof(req.method), "%s", method);
    snprintf(req.path, sizeof(req.path), "%s", path);
    status = 0;
    tr_host_handle_displays(host, NULL, &req);
    return status;
}

int main(void) {
    const char *mode = "/api/displays/TAILREMOTE/mode";
    tr_host_t host = { .mu = PTHREAD_MUTEX_INITIALIZER, .vdisp_mu = PTHREAD_MUTEX_INITIALIZER };
    host.cfg.headless = true;
    // A successful --headless startup records the output, with no dynamic lease.
    strcpy(host.headless_name, "TAILREMOTE");
    CHECK(request(&host, "POST", mode) == 200);
    CHECK(!host.dynamic_headless && !host.vdisp_lease_until_ms);
    CHECK(request(&host, "POST", "/api/displays") == 200);
    CHECK(!host.dynamic_headless && !host.vdisp_lease_until_ms);
    CHECK(request(&host, "DELETE", "/api/displays/TAILREMOTE") == 200);
    CHECK(!host.headless_name[0]);

    // The flag alone is insufficient: no startup output was retained.
    CHECK(request(&host, "POST", "/api/displays") == 200);
    CHECK(host.dynamic_headless && host.vdisp_lease_until_ms > now_ms);
    uint64_t first_lease = host.vdisp_lease_until_ms;
    now_ms += 500;
    ensure_result = -1;
    CHECK(request(&host, "POST", mode) == 422);
    CHECK(host.dynamic_headless && host.vdisp_lease_until_ms == first_lease);
    ensure_result = 0;
    CHECK(request(&host, "POST", mode) == 200);
    CHECK(host.dynamic_headless && host.vdisp_lease_until_ms > first_lease);
    CHECK(request(&host, "DELETE", "/api/displays/TAILREMOTE") == 200);
    CHECK(!host.dynamic_headless && !host.vdisp_lease_until_ms);
    host.cfg.headless = false;
    CHECK(request(&host, "POST", mode) == 200);
    CHECK(host.dynamic_headless && host.vdisp_lease_until_ms > now_ms);
    pthread_mutex_destroy(&host.vdisp_mu);
    pthread_mutex_destroy(&host.mu);
    puts("headless lifetime: PASS");
    return 0;
}
