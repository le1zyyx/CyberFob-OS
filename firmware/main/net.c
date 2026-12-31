/* Wi-Fi, for a few seconds at a time: it loads the weather in Kyiv and the exact time, then the radio is off again.
   The network comes from the iPhone: the watch opens its own (WPA2, a new password every time, shown as a QR code) with
   one page on it; the page takes the name and the password of the home network. They stay in this watch's flash. */
#include "board.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "extra.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "net";
#define AP_NAME "CyberFob"
#define SETUP_MS 600000
#define NEED 40000 /* free internal memory, bytes */
#define EVERY_MIN 60 /* the weather is loaded again after this, while the screen is lit */
#define URL "https://api.open-meteo.com/v1/forecast?latitude=50.4501&longitude=30.5234" \
            "&current=temperature_2m,weather_code,relative_humidity_2m,wind_speed_10m" \
            "&hourly=temperature_2m,weather_code&forecast_hours=13&wind_speed_unit=ms&timezone=Europe%2FKyiv"

typedef struct { char ssid[33], pass[65]; } home_t;
static home_t home, typed; /* the saved one; what the page has just sent */

enum { GOT = 1, LOST = 2, SENT = 4, STOP = 8 };
static EventGroupHandle_t ev;
static volatile bool busy;
static volatile int next = -1; /* NET_DO_*: asked for while something else runs */
static int fails;
static int64_t next_try;
static volatile int why; /* the last disconnection's reason */
static bool wrong;       /* the page says so */
static char *options;    /* the networks around, as <option>s */

static void tell(int net, const char *text) { ui_lock(), weather_net(net, text), ui_unlock(); }

/* ---------- the radio ---------- */
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) xEventGroupSetBits(ev, GOT);
    else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) why = ((wifi_event_sta_disconnected_t *)data)->reason, xEventGroupSetBits(ev, LOST);
    else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) tell(NET_PHONE, NULL);
}

static unsigned room(void) { return (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA); }

static bool radio_on(wifi_mode_t mode)
{
    static bool once;
    if (!once) {
        if (esp_netif_init() || esp_event_loop_create_default()) return false;
        esp_netif_create_default_wifi_sta(), esp_netif_create_default_wifi_ap();
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
        once = true;
    }
    if (room() < NEED) { ESP_LOGW(TAG, "too little memory for Wi-Fi: %u", room()); return false; } /* the driver crashes without it */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    cfg.nvs_enable = 0; /* we keep the network ourselves */
    esp_err_t e = esp_wifi_init(&cfg);
    if (e) { ESP_LOGW(TAG, "Wi-Fi did not start: %s", esp_err_to_name(e)); return false; }
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_mode(mode);
    if ((e = esp_wifi_start())) {
        ESP_LOGW(TAG, "Wi-Fi did not start: %s", esp_err_to_name(e));
        esp_wifi_deinit();
        return false;
    }
    return true;
}

static void radio_off(void) { esp_wifi_stop(), esp_wifi_deinit(); }

static bool join(const home_t *h)
{
    wifi_config_t c = {.sta = {.scan_method = WIFI_ALL_CHANNEL_SCAN, .sort_method = WIFI_CONNECT_AP_BY_SIGNAL, .sae_pwe_h2e = WPA3_SAE_PWE_BOTH}};
    memcpy(c.sta.ssid, h->ssid, strnlen(h->ssid, sizeof c.sta.ssid));
    memcpy(c.sta.password, h->pass, strnlen(h->pass, sizeof c.sta.password));
    esp_wifi_set_config(WIFI_IF_STA, &c);
    int64_t end = esp_timer_get_time() + 20000000;
    for (int tries = 0; tries < 4 && esp_timer_get_time() < end; tries++) {
        xEventGroupClearBits(ev, GOT | LOST);
        if (esp_wifi_connect()) return false;
        int64_t left = (end - esp_timer_get_time()) / 1000;
        EventBits_t b = xEventGroupWaitBits(ev, GOT | LOST | STOP, pdFALSE, pdFALSE, pdMS_TO_TICKS(left > 0 ? left : 1));
        if (b & STOP) break;
        if (b & GOT) return true;
        ESP_LOGI(TAG, "no link, reason %d", why);
    }
    esp_wifi_disconnect();
    return false;
}

/* ---------- the weather and the time ---------- */
void sntp_sync_time(struct timeval *tv) /* in place of lwIP's own: our clock keeps the time itself */
{
    clock_set((int64_t)tv->tv_sec * 1000 + tv->tv_usec / 1000, CLOCK_NET);
    sntp_set_sync_status(SNTP_SYNC_STATUS_COMPLETED);
}

static bool number(const cJSON *o, const char *key, double lo, double hi, int *out)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    if (!cJSON_IsNumber(v) || !(v->valuedouble >= lo && v->valuedouble <= hi)) return false;
    *out = (int)lround(v->valuedouble);
    return true;
}

static bool understand(const char *text)
{
    cJSON *j = cJSON_Parse(text);
    const cJSON *now = cJSON_GetObjectItemCaseSensitive(j, "current"), *hours = cJSON_GetObjectItemCaseSensitive(j, "hourly");
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(hours, "temperature_2m"), *c = cJSON_GetObjectItemCaseSensitive(hours, "weather_code");
    int temp, code, hum, wind, ht[4], hc[4];
    bool ok = number(now, "temperature_2m", -60, 60, &temp) && number(now, "weather_code", 0, 99, &code) &&
              number(now, "relative_humidity_2m", 0, 100, &hum) && number(now, "wind_speed_10m", 0, 120, &wind);
    static const int at[4] = {1, 3, 6, 12};
    for (int i = 0; ok && i < 4; i++) {
        const cJSON *a = cJSON_GetArrayItem(t, at[i]), *b = cJSON_GetArrayItem(c, at[i]);
        ok = cJSON_IsNumber(a) && cJSON_IsNumber(b) && fabs(a->valuedouble) <= 60 && b->valueint >= 0 && b->valueint <= 99;
        if (ok) ht[i] = (int)lround(a->valuedouble), hc[i] = b->valueint;
    }
    cJSON_Delete(j);
    if (!ok) { ESP_LOGW(TAG, "the weather made no sense"); return false; }
    ui_lock();
    settings_set_weather(temp, code, hum, wind, ht, hc, 4);
    ui_unlock();
    return true;
}

static bool fetch(void)
{
    enum { MOST = 8192 };
    esp_http_client_config_t cfg = {.url = URL, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 10000};
    esp_http_client_handle_t h = esp_http_client_init(&cfg);
    char *text = heap_caps_malloc(MOST, MALLOC_CAP_SPIRAM);
    int n = 0, got = 0;
    bool ok = false;
    if (h && text && !esp_http_client_open(h, 0)) {
        esp_http_client_fetch_headers(h);
        int status = esp_http_client_get_status_code(h);
        while (n < MOST - 1 && (got = esp_http_client_read(h, text + n, MOST - 1 - n)) > 0) n += got;
        text[n] = 0;
        ok = status == 200 && got >= 0 && n < MOST - 1 && understand(text);
        if (!ok) ESP_LOGW(TAG, "weather: status %d, %d bytes", status, n);
    } else ESP_LOGW(TAG, "the weather site did not answer");
    if (h) esp_http_client_cleanup(h);
    free(text);
    return ok;
}

static bool load(void) /* the link is up */
{
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    bool ntp = esp_netif_sntp_init(&cfg) == ESP_OK, ok = false;
    for (int i = 0; i < 2 && !ok; i++) ok = fetch();
    if (ntp) esp_netif_sntp_sync_wait(pdMS_TO_TICKS(3000)), esp_netif_sntp_deinit();
    return ok;
}

static void loaded(bool ok)
{
    static const uint8_t wait_min[] = {5, 15, 60};
    next_try = ok ? 0 : esp_timer_get_time() + wait_min[fails < 2 ? fails : 2] * 60000000LL;
    fails = ok ? 0 : fails + 1;
    trace(ok ? "weather" : "no weather", why);
    tell(ok ? NET_SAVED : NET_FAILED, NULL);
}

/* ---------- the page the iPhone sees ---------- */
static int escaped(char *out, int n, const char *s) /* a network's name is a stranger's text */
{
    int k = 0;
    for (; *s && k < n - 7; s++) {
        const char *e = *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : *s == '&' ? "&amp;" : *s == '"' ? "&quot;" : *s == '\'' ? "&#39;" : NULL;
        if (e) k += (int)strlcpy(out + k, e, (size_t)(n - k));
        else if ((unsigned char)*s >= 32) out[k++] = *s;
    }
    out[k] = 0;
    return k;
}

static void look_round(void) /* channel by channel: the driver keeps what it hears in internal memory */
{
    enum { MOST = 24, PER = 12, ROW = 420 };
    wifi_ap_record_t *r = heap_caps_calloc(PER, sizeof *r, MALLOC_CAP_SPIRAM);
    struct { char ssid[33]; int8_t rssi; } *all = heap_caps_calloc(MOST, sizeof *all, MALLOC_CAP_SPIRAM), t;
    int n = 0;
    options = heap_caps_calloc(1, MOST * ROW, MALLOC_CAP_SPIRAM);
    for (int ch = 1; r && all && options && ch <= 13 && !(xEventGroupGetBits(ev) & STOP); ch++) {
        uint16_t got = PER;
        wifi_scan_config_t c = {.channel = (uint8_t)ch};
        if (esp_wifi_scan_start(&c, true) || esp_wifi_scan_get_ap_records(&got, r)) { esp_wifi_clear_ap_list(); continue; }
        for (int i = 0; i < got; i++) {
            int k = 0;
            const char *name = (const char *)r[i].ssid;
            while (k < n && strcmp(all[k].ssid, name)) k++;
            if (!name[0] || k == MOST) continue;
            if (k == n) n++, strlcpy(all[k].ssid, name, sizeof all[k].ssid), all[k].rssi = r[i].rssi;
            else if (r[i].rssi > all[k].rssi) all[k].rssi = r[i].rssi;
        }
    }
    for (int i = 1; i < n; i++) /* the nearest first */
        for (int k = i; k && all[k].rssi > all[k - 1].rssi; k--) t = all[k], all[k] = all[k - 1], all[k - 1] = t;
    for (int i = 0, k = 0; i < n; i++) {
        char name[200];
        escaped(name, sizeof name, all[i].ssid);
        k += snprintf(options + k, ROW, "<option value=\"%s\">%s</option>", name, name);
    }
    ESP_LOGI(TAG, "%d networks around, memory: %u, least %u", n, room(), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
    free(r), free(all);
}

static const char HEAD[] =
    "<!DOCTYPE html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>CyberFob</title><style>"
    "body{font:17px system-ui;background:#111;color:#eee;max-width:26em;margin:auto;padding:24px}label{display:block;margin:18px 0 6px}"
    "select,input:not([type=checkbox]),button{font:inherit;width:100%;box-sizing:border-box;padding:13px;border-radius:12px;border:1px solid #555;background:#222;color:#eee}"
    "button{margin-top:24px;background:#ff8a00;color:#111;border:0;font-weight:600}.e{color:#ff8a80}</style><h1>CyberFob</h1>";

static esp_err_t page(httpd_req_t *q)
{
    httpd_resp_set_type(q, "text/html");
    httpd_resp_set_hdr(q, "Cache-Control", "no-store");
    httpd_resp_sendstr_chunk(q, HEAD);
    httpd_resp_sendstr_chunk(q, wrong ? "<p class=e role=alert>The watch could not connect. Check the password.</p>" : "<p>Choose your Wi-Fi. The watch uses it for the weather and the time.</p>");
    httpd_resp_sendstr_chunk(q, "<form method=post action=/save><label for=s>Network</label><select id=s name=s>");
    if (options && options[0]) httpd_resp_sendstr_chunk(q, options);
    httpd_resp_sendstr_chunk(q, "<option value=''>Another one</option></select><label for=o>Another name, if it is not in the list</label><input id=o name=o maxlength=32 autocapitalize=off autocorrect=off>"
                                "<label for=p>Password</label><input id=p name=p type=password maxlength=63 autocapitalize=off autocorrect=off>"
                                "<label><input type=checkbox onchange=\"p.type=checked?'text':'password'\"> Show the password</label><button>Connect</button></form>");
    return httpd_resp_sendstr_chunk(q, NULL);
}

static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

static bool field(const char *body, const char *key, char *out, size_t n) /* false: too long */
{
    size_t k = 0, len = strlen(key);
    out[0] = 0;
    for (const char *p = body; p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL) {
        if (strncmp(p, key, len) || p[len] != '=') continue;
        for (p += len + 1; *p && *p != '&'; p++) {
            char c = *p == '+' ? ' ' : *p;
            if (c == '%') {
                if (hex(p[1]) < 0 || hex(p[2]) < 0) return false;
                c = (char)(hex(p[1]) << 4 | hex(p[2])), p += 2;
            }
            if (!c || k + 1 >= n) return false;
            out[k++] = c;
        }
        out[k] = 0;
        return true;
    }
    return true;
}

static esp_err_t save(httpd_req_t *q)
{
    char body[512], other[33];
    home_t h = {0};
    int n = 0, got = 1;
    if (q->content_len >= sizeof body) return httpd_resp_send_err(q, HTTPD_400_BAD_REQUEST, "Too long");
    while (n < (int)q->content_len && (got = httpd_req_recv(q, body + n, q->content_len - (size_t)n)) > 0) n += got;
    if (got <= 0) return ESP_FAIL;
    body[n] = 0;
    bool ok = field(body, "s", h.ssid, sizeof h.ssid) && field(body, "o", other, sizeof other) && field(body, "p", h.pass, 64);
    memset(body, 0, sizeof body);
    if (ok && other[0]) strlcpy(h.ssid, other, sizeof h.ssid);
    size_t len = strlen(h.pass);
    if (!ok || !h.ssid[0] || (len && len < 8)) return httpd_resp_send_err(q, HTTPD_400_BAD_REQUEST, "Go back: the network needs a name, and a password has 8 to 63 characters");
    httpd_resp_set_type(q, "text/html");
    httpd_resp_sendstr_chunk(q, HEAD);
    httpd_resp_sendstr_chunk(q, "<p role=status>Thank you. Now look at the watch: it connects to your Wi-Fi.</p>");
    httpd_resp_sendstr_chunk(q, NULL);
    if (!(xEventGroupGetBits(ev) & SENT)) typed = h, xEventGroupSetBits(ev, SENT);
    return ESP_OK;
}

static httpd_handle_t serve(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 6144, cfg.max_open_sockets = 4, cfg.lru_purge_enable = true, cfg.uri_match_fn = httpd_uri_match_wildcard, cfg.task_caps = MALLOC_CAP_SPIRAM;
    httpd_handle_t s = NULL;
    if (httpd_start(&s, &cfg)) return NULL;
    httpd_register_uri_handler(s, &(httpd_uri_t){.uri = "/save", .method = HTTP_POST, .handler = save});
    httpd_register_uri_handler(s, &(httpd_uri_t){.uri = "/*", .method = HTTP_GET, .handler = page}); /* iOS asks for its own page, gets ours and shows it */
    return s;
}

static int names_open(void) /* a name server that answers every name with the watch */
{
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    struct timeval t = {.tv_usec = 200000};
    if (s < 0) return -1;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    if (bind(s, (struct sockaddr *)&a, sizeof a)) { close(s); return -1; }
    return s;
}

static void names_answer(int s) /* waits 0.2 s for a question */
{
    uint8_t m[512];
    struct sockaddr_in from;
    socklen_t fl = sizeof from;
    if (s < 0) { vTaskDelay(pdMS_TO_TICKS(200)); return; }
    int n = recvfrom(s, m, sizeof m - 16, 0, (struct sockaddr *)&from, &fl), p = 12;
    if (n < 17 || m[2] & 0x80 || m[4] || m[5] != 1) return; /* one question, and not an answer */
    while (p < n && m[p]) p += m[p] + 1;
    if (p + 5 > n) return;
    bool a = !m[p + 1] && m[p + 2] == 1; /* an IPv4 address is asked for */
    p += 5;
    m[2] = 0x81, m[3] = 0x80, m[6] = 0, m[7] = a, memset(m + 8, 0, 4);
    static const uint8_t reply[16] = {0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 30, 0, 4, 192, 168, 4, 1};
    if (a) memcpy(m + p, reply, 16), p += 16;
    sendto(s, m, (size_t)p, 0, (struct sockaddr *)&from, fl);
}

static void setup(void)
{
    static const char abc[] = "abcdefghjkmnpqrstuvwxyz23456789";
    char pass[11], code[96];
    for (int i = 0; i < 10; i++) pass[i] = abc[esp_random() % (sizeof abc - 1)];
    pass[10] = 0;
    wrong = false;
    if (!radio_on(WIFI_MODE_STA)) { tell(NET_FAILED, NULL); return; }
    look_round(); /* before our own network: both at once take all the internal memory */
    wifi_config_t c = {.ap = {.ssid = AP_NAME, .ssid_len = sizeof AP_NAME - 1, .channel = 1, .max_connection = 2, .authmode = WIFI_AUTH_WPA2_PSK}};
    strlcpy((char *)c.ap.password, pass, sizeof c.ap.password);
    httpd_handle_t web = NULL;
    int dns = -1;
    if (esp_wifi_set_mode(WIFI_MODE_APSTA) || esp_wifi_set_config(WIFI_IF_AP, &c)) { tell(NET_FAILED, NULL); goto out; }
    web = serve(), dns = names_open();
    if (!web || dns < 0) { ESP_LOGW(TAG, "the page did not start"); tell(NET_FAILED, NULL); goto out; }
    snprintf(code, sizeof code, "WIFI:T:WPA;S:" AP_NAME ";P:%s;;", pass);
    if (!(xEventGroupGetBits(ev) & STOP)) tell(NET_QR, code);
    ESP_LOGI(TAG, "setup is open, %u bytes of internal memory left", room());
    int64_t end = esp_timer_get_time() + SETUP_MS * 1000LL;
    while (esp_timer_get_time() < end) {
        names_answer(dns);
        EventBits_t b = xEventGroupGetBits(ev);
        if (b & STOP) goto out;
        if (!(b & SENT)) continue;
        vTaskDelay(pdMS_TO_TICKS(800)); /* the page's answer leaves first */
        tell(NET_JOINING, typed.ssid);
        if (join(&typed)) {
            ui_lock();
            home = typed;
            ui_unlock();
            net_keep_later();
            trace("wifi set", 1);
            httpd_stop(web), web = NULL;
            esp_wifi_set_mode(WIFI_MODE_STA);
            tell(NET_LOADING, NULL);
            loaded(load());
            goto out;
        }
        wrong = true;
        trace("wifi no", why);
        xEventGroupClearBits(ev, SENT);
        if (!(xEventGroupGetBits(ev) & STOP)) tell(NET_WRONG, NULL);
    }
    tell(home.ssid[0] ? NET_SAVED : NET_NONE, NULL);
out:
    if (web) httpd_stop(web);
    if (dns >= 0) close(dns);
    radio_off();
    free(options), options = NULL;
    memset(&typed, 0, sizeof typed), memset(pass, 0, sizeof pass), memset(code, 0, sizeof code);
}

/* ---------- one job at a time ---------- */
static void job(void *arg)
{
    for (int what = (int)(intptr_t)arg; what >= 0;) {
        int64_t from = esp_timer_get_time();
        xEventGroupClearBits(ev, GOT | LOST | SENT | STOP);
        if (what == NET_DO_SETUP) setup();
        else {
            tell(NET_LOADING, NULL);
            bool on = radio_on(WIFI_MODE_STA), ok = on && join(&home) && load();
            if (on) radio_off();
            if (!(xEventGroupGetBits(ev) & STOP)) loaded(ok);
        }
        ESP_LOGI(TAG, "Wi-Fi was on for %lld ms", (esp_timer_get_time() - from) / 1000);
        ui_lock(); /* the UI asks under this lock */
        what = next, next = -1;
        if (what < 0) busy = false;
        ui_unlock();
    }
    vTaskDeleteWithCaps(NULL);
}

static void run(int what) /* under ui_lock */
{
    if (what == NET_DO_STOP) {
        next = -1;
        if (busy) xEventGroupSetBits(ev, STOP);
        weather_net(home.ssid[0] ? NET_SAVED : NET_NONE, NULL);
        return;
    }
    if (what == NET_DO_LOAD && !home.ssid[0]) return;
    if (busy) { if (what == NET_DO_SETUP) next = what, xEventGroupSetBits(ev, STOP); return; }
    busy = true;
    if (xTaskCreatePinnedToCoreWithCaps(job, "net", 12288, (void *)(intptr_t)what, 4, NULL, 1, MALLOC_CAP_SPIRAM) != pdPASS) busy = false, weather_net(NET_FAILED, NULL);
}

void net_poll(void) /* now and then while the screen is lit, under ui_lock */
{
    int age = weather_age_min();
    if (busy || !home.ssid[0] || (age >= 0 && age < EVERY_MIN) || esp_timer_get_time() < next_try) return;
    run(NET_DO_LOAD);
}

void net_command(const char *what) /* from the debug link, under ui_lock */
{
    if (!strcmp(what, "load")) run(NET_DO_LOAD);
    else if (!strcmp(what, "setup")) run(NET_DO_SETUP);
    else if (!strcmp(what, "stop")) run(NET_DO_STOP);
    ESP_LOGI(TAG, "network saved: %d, busy: %d, failed: %d, weather: %d min old, memory: %u, least %u", home.ssid[0] != 0, busy, fails, weather_age_min(),
             room(), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
}

void net_keep(nvs_handle_t h) { nvs_set_blob(h, "wifi", &home, sizeof home); }

void net_start(void)
{
    nvs_handle_t h;
    size_t n = sizeof home;
    ev = xEventGroupCreate();
    esp_log_level_set("wifi", ESP_LOG_WARN), esp_log_level_set("wifi_init", ESP_LOG_WARN);
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_blob(h, "wifi", &home, &n) != ESP_OK || n != sizeof home) memset(&home, 0, sizeof home);
        home.ssid[32] = home.pass[64] = 0;
        nvs_close(h);
    }
    ui_lock();
    weather_on_net(run);
    weather_net(home.ssid[0] ? NET_SAVED : NET_NONE, NULL);
    ui_unlock();
}
