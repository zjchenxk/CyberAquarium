#include "net.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <time.h>

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "config.h"

namespace {

enum { MODE_AP = 0, MODE_STA = 1, MODE_OFF = 2 };

portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
NetStatus s_st;
ApiSnapshot s_snap;
QueueHandle_t s_q = nullptr;

DNSServer *s_dns = nullptr;
WebServer *s_web = nullptr;
Preferences s_prefs;

char s_ssid[33] = "";
char s_pass[65] = "";
char s_city[24] = "北京";

// ---------------------------------------------------------------- 城市表（Open-Meteo 免 key）

struct City {
    const char *name;
    float lat, lon;
};
const City CITIES[] = {
    {"北京", 39.90, 116.41},   {"上海", 31.23, 121.47},  {"广州", 23.13, 113.26},
    {"深圳", 22.55, 114.06},   {"杭州", 30.27, 120.16},  {"南京", 32.06, 118.80},
    {"成都", 30.57, 104.07},   {"重庆", 29.56, 106.55},  {"武汉", 30.59, 114.31},
    {"西安", 34.34, 108.94},   {"苏州", 31.30, 120.59},  {"天津", 39.08, 117.20},
    {"长沙", 28.23, 112.94},   {"郑州", 34.75, 113.63},  {"厦门", 24.48, 118.09},
    {"青岛", 36.07, 120.38},   {"合肥", 31.82, 117.23},  {"福州", 26.07, 119.30},
    {"昆明", 25.04, 102.71},   {"贵阳", 26.65, 106.63},  {"济南", 36.65, 117.12},
    {"太原", 37.87, 112.55},   {"南昌", 28.68, 115.86},  {"南宁", 22.82, 108.32},
    {"哈尔滨", 45.80, 126.53}, {"长春", 43.88, 125.32},  {"沈阳", 41.80, 123.43},
    {"大连", 38.91, 121.61},   {"兰州", 36.06, 103.83},  {"乌鲁木齐", 43.83, 87.62},
    {"海口", 20.04, 110.35},   {"拉萨", 29.65, 91.14},
};

const City *find_city(const char *name) {
    for (const City &c : CITIES)
        if (!strcmp(c.name, name)) return &c;
    return &CITIES[0];
}

// Open-Meteo weather_code → 中文短词（字库内字符）
const char *wx_text(int code) {
    if (code == 0) return "晴";
    if (code == 1 || code == 2) return "多云";
    if (code == 3) return "阴";
    if (code == 45 || code == 48) return "雾";
    if (code == 51 || code == 53 || code == 55 || code == 56 || code == 57) return "小雨";
    if (code == 61) return "小雨";
    if (code == 63) return "中雨";
    if (code == 65 || code == 66 || code == 67) return "大雨";
    if (code == 71) return "小雪";
    if (code == 73) return "中雪";
    if (code == 75 || code == 77) return "大雪";
    if (code == 80 || code == 81) return "阵雨";
    if (code == 82) return "大雨";
    if (code == 85 || code == 86) return "阵雪";
    if (code >= 95) return "雷雨";
    return "多云";
}

void push_cmd(uint8_t cmd, int v = 0) {
    if (!s_q) return;
    NetCmdMsg m = {cmd, v};
    xQueueSend(s_q, &m, 0);
}

// ---------------------------------------------------------------- 配网页面（AP 模式）

const char PROVISION_HTML[] PROGMEM = R"HTML(<!doctype html><html><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>赛博鱼缸 · 配网</title><style>
body{font-family:system-ui,sans-serif;background:#04141a;color:#c9fbf6;max-width:420px;margin:0 auto;padding:16px}
h2{color:#63f7e8;font-weight:600}label{display:block;margin:14px 0 4px;color:#8fd6d2}
select,input{width:100%;padding:10px;font-size:16px;border:1px solid #2dbea8;border-radius:8px;
box-sizing:border-box;background:#0c2a30;color:#eafff9}
button{width:100%;margin-top:18px;padding:12px;font-size:17px;background:#1b6f5a;color:#fff;border:0;border-radius:10px}
.hint{color:#5ea9ab;font-size:13px;margin-top:14px;line-height:1.6}</style></head><body>
<h2>🐟 赛博鱼缸 · 配网</h2><form method="POST" action="/save">
<label>WiFi 网络（自动扫描）</label><select name="net" id="net"><option value="">— 扫描中… —</option></select>
<label>或手动输入名称</label><input name="ssid" id="ssid" placeholder="隐藏网络时填写，留空用上面选择的">
<label>WiFi 密码</label><input name="pass" type="password" placeholder="家庭 WiFi 密码">
<label>天气城市</label><select name="city">%CITIES%</select>
<button type="submit">保存并重启</button>
<p class="hint">保存后鱼缸会重启并连接你家的 WiFi。之后在同一 WiFi 下，用手机或电脑浏览器打开鱼缸的 IP 即可远程投喂、切页、改设置。</p>
</form><script>
function scan(){fetch('/scan').then(r=>r.json()).then(l=>{const s=document.getElementById('net');
if(!l.length){setTimeout(scan,800);return;}
s.innerHTML='<option value="">— 选择网络 —</option>'+l.map(n=>`<option>${n}</option>`).join('');
s.onchange=()=>{document.getElementById('ssid').value=''}})}
scan();
document.getElementById('ssid').oninput=e=>{if(e.target.value)document.getElementById('net').value=''};
</script></body></html>)HTML";

void handle_root() {
    String html = PROVISION_HTML;
    String opts;
    for (const City &c : CITIES) {
        opts += "<option";
        if (!strcmp(c.name, s_city)) opts += " selected";
        opts += ">";
        opts += c.name;
        opts += "</option>";
    }
    html.replace("%CITIES%", opts);
    s_web->send(200, "text/html", html);
}

void handle_scan() {
    const int n = WiFi.scanComplete();
    String json = "[";
    if (n == WIFI_SCAN_RUNNING || n == WIFI_SCAN_FAILED) {
        json += "]";
        s_web->send(200, "application/json", json);
        return;
    }
    // 去重、去掉隐藏网络
    String seen[16];
    int cnt = 0;
    for (int i = 0; i < n && cnt < 14; i++) {
        const String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue;
        bool dup = false;
        for (int k = 0; k < cnt; k++)
            if (seen[k] == ssid) dup = true;
        if (dup) continue;
        seen[cnt] = ssid;
        String esc = ssid;
        esc.replace("\\", "\\\\");
        esc.replace("\"", "\\\"");
        if (cnt) json += ",";
        json += "\"" + esc + "\"";
        cnt++;
    }
    json += "]";
    WiFi.scanDelete();
    WiFi.scanNetworks(true);  // 为下次请求预扫描
    s_web->send(200, "application/json", json);
}

void handle_save() {
    String ssid = s_web->arg("ssid");
    const String net = s_web->arg("net");
    if (ssid.length() == 0 && net.length()) ssid = net;
    const String pass = s_web->arg("pass");
    const String city = s_web->arg("city");

    const char *ok_page =
        "<!doctype html><meta charset='utf-8'><body style='background:#04141a;color:#c9fbf6;"
        "font-family:sans-serif;text-align:center;padding-top:60px'><h2>✅ 已保存</h2>"
        "<p>鱼缸正在重启并连接 WiFi…</p></body>";
    if (ssid.length() && ssid.length() < 33 && pass.length() < 65) {
        s_prefs.begin("net", false);
        s_prefs.putString("ssid", ssid);
        s_prefs.putString("pass", pass);
        if (city.length() >= 2 && city.length() < 24) s_prefs.putString("city", city);
        s_prefs.end();
        s_web->send(200, "text/html", ok_page);
        delay(1200);
        ESP.restart();
    } else {
        s_web->send(400, "text/html", "<meta charset='utf-8'><body>参数无效</body>");
    }
}

void start_ap() {
    uint64_t id = ESP.getEfuseMac();
    char name[24];
    snprintf(name, sizeof(name), "%s%04X", cfg::kApPrefix, (uint16_t)(id >> 32));
    WiFi.mode(WIFI_AP);
    WiFi.softAP(name, cfg::kApPass);

    portENTER_CRITICAL(&s_mux);
    s_st.mode = MODE_AP;
    s_st.connected = false;
    strlcpy(s_st.ap_name, name, sizeof(s_st.ap_name));
    strlcpy(s_st.ip, "192.168.4.1", sizeof(s_st.ip));
    s_st.rssi = 0;
    portEXIT_CRITICAL(&s_mux);

    s_dns = new DNSServer();
    s_dns->start(53, "*", WiFi.softAPIP());  // 强制门户：所有域名都指到鱼缸
    s_web->on("/", handle_root);
    s_web->on("/scan", handle_scan);
    s_web->on("/save", HTTP_POST, handle_save);
    s_web->onNotFound([]() {
        s_web->sendHeader("Location", "http://" + WiFi.softAPIP().toString(), true);
        s_web->send(302);
    });
    s_web->begin();
    WiFi.scanNetworks(true);  // 后台预扫描，配网页打开就快了
    Serial.printf("[net] 配网热点 %s 密码 %s → http://%s/\n", name, cfg::kApPass,
                  WiFi.softAPIP().toString().c_str());
}

// ---------------------------------------------------------------- 控制页面（STA 模式）

const char CONTROL_HTML[] PROGMEM = R"HTML(<!doctype html><html><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>赛博鱼缸</title><style>
body{font-family:system-ui,sans-serif;background:#04141a;color:#c9fbf6;max-width:440px;margin:0 auto;padding:14px}
h2{color:#63f7e8;margin:6px 0 10px;font-weight:600}
.st{color:#5ea9ab;font-size:13px;line-height:1.7;margin-bottom:12px;white-space:pre-line}
button{padding:11px 14px;margin:4px 6px 4px 0;font-size:15px;background:#0e3a40;color:#9ffcff;
border:1px solid #2dbea8;border-radius:10px}
button.g{background:#1b6f5a;color:#eafff9;border-color:#63f7e8}
label{display:block;margin:14px 0 4px;color:#8fd6d2}
input[type=range]{width:100%;accent-color:#2dbea8}
.row{display:flex;align-items:center;gap:4px;flex-wrap:wrap}
.sec{margin-top:16px;padding-top:10px;border-top:1px solid #12383e}
</style></head><body>
<h2>🐟 赛博鱼缸</h2><div class="st" id="st">连接中…</div>
<div class="row"><button class="g" onclick="a('feed')">投喂一把</button><button onclick="a('stir')">搅水</button>
<button onclick="a('clear')">换水</button><button onclick="a('rescape')">换景</button></div>
<div class="row"><button onclick="a('prev')">◀ 上一页</button><button onclick="a('next')">下一页 ▶</button>
<button onclick="a('page',0)">鱼缸</button><button onclick="a('page',1)">天气</button>
<button onclick="a('page',2)">时间</button><button onclick="a('page',3)">电量</button></div>
<div class="row"><button onclick="a('fishplus')">＋鱼</button><button onclick="a('fishminus')">－鱼</button>
<button onclick="a('transform')">画面翻转</button><button onclick="a('sound')">声音 开/关</button></div>
<label>亮度 <span id=bv></span></label><input id=br type=range min=10 max=100 step=5 oninput="s('bright',this.value)">
<label>音量 <span id=vv></span></label><input id=vo type=range min=0 max=100 step=5 oninput="s('vol',this.value)">
<div class="sec"><button onclick="if(confirm('清除已保存的 WiFi 并重启进入配网？'))a('resetwifi')">重新配网</button></div>
<script>
let S={},timers={};
const PAGE=['鱼缸','天气','时间','电量'],TR=['正常','左右镜像','上下翻转','旋转180°'];
function ui(){
st.textContent=`页面: ${PAGE[S.page]||S.page} ｜ 鱼: ${S.fish} 条 ｜ 饱食度: ${S.sat}%\n`
+`电量: ${S.bat}% ${S.chg?'（充电中）':''} ｜ 时间: ${S.time||'未同步'}\n`
+`天气: ${S.wx||'暂无'} ${S.city||''} ｜ 翻转: ${TR[S.tr]||S.tr} ｜ 声音: ${S.snd?'开':'关'}\n`
+`IP: ${S.ip||'—'}`;
bv.textContent=S.br+'%';br.value=S.br;vv.textContent=S.vo+'%';vo.value=S.vo;}
function a(c,v){fetch('/api?cmd='+c+(v!==undefined?'&v='+v:'')).then(r=>r.json()).then(j=>{S=j;ui()})}
function s(c,v){clearTimeout(timers[c]);timers[c]=setTimeout(()=>a(c,v),300)}
fetch('/api').then(r=>r.json()).then(j=>{S=j;ui()});
setInterval(()=>fetch('/api').then(r=>r.json()).then(j=>{S=j;ui()}),5000);
</script></body></html>)HTML";

void handle_api() {
    const String cmd = s_web->arg("cmd");
    const int v = s_web->arg("v").toInt();
    if (cmd == "feed") {
        push_cmd(NCMD_FEED);
    } else if (cmd == "next") {
        push_cmd(NCMD_PAGE_NEXT);
    } else if (cmd == "prev") {
        push_cmd(NCMD_PAGE_PREV);
    } else if (cmd == "page") {
        push_cmd(NCMD_PAGE_SET, v);
    } else if (cmd == "fishplus") {
        push_cmd(NCMD_FISH_PLUS);
    } else if (cmd == "fishminus") {
        push_cmd(NCMD_FISH_MINUS);
    } else if (cmd == "clear") {
        push_cmd(NCMD_CLEAR_WATER);
    } else if (cmd == "rescape") {
        push_cmd(NCMD_RESCAPE);
    } else if (cmd == "stir") {
        push_cmd(NCMD_STIR);
    } else if (cmd == "bright") {
        push_cmd(NCMD_BRIGHT, v);
    } else if (cmd == "vol") {
        push_cmd(NCMD_VOL, v);
    } else if (cmd == "sound") {
        push_cmd(NCMD_SOUND_TOGGLE);
    } else if (cmd == "transform") {
        push_cmd(NCMD_TRANSFORM_NEXT);
    } else if (cmd == "resetwifi") {
        s_prefs.begin("net", false);
        s_prefs.remove("ssid");
        s_prefs.remove("pass");
        s_prefs.end();
        s_web->send(200, "application/json", "{\"ok\":1}");
        delay(400);
        ESP.restart();
    }

    ApiSnapshot sn;
    portENTER_CRITICAL(&s_mux);
    sn = s_snap;
    const int mode = s_st.mode;
    const bool conn = s_st.connected;
    const bool time_ok = s_st.time_ok;
    const bool wx_ok = s_st.wx_ok;
    const float wx_temp = s_st.wx_temp;
    const int wx_code = s_st.wx_code;
    char wx_text_buf[16], city_buf[24], ip_buf[16];
    strlcpy(wx_text_buf, s_st.wx_text, sizeof(wx_text_buf));
    strlcpy(city_buf, s_st.city, sizeof(city_buf));
    strlcpy(ip_buf, s_st.ip, sizeof(ip_buf));
    portEXIT_CRITICAL(&s_mux);

    char tbuf[8] = "--:--";
    if (time_ok) {
        const time_t t = time(nullptr);
        const tm *lt = localtime(&t);
        snprintf(tbuf, sizeof(tbuf), "%02d:%02d", lt->tm_hour, lt->tm_min);
    }
    String wxstr = "";
    if (wx_ok) {
        char wb[40];
        snprintf(wb, sizeof(wb), "%s %d°", wx_text_buf, (int)lroundf(wx_temp));
        wxstr = wb;
    }
    char buf[320];
    snprintf(buf, sizeof(buf),
             "{\"page\":%d,\"fish\":%d,\"sat\":%d,\"br\":%d,\"vo\":%d,\"snd\":%d,\"tr\":%d,"
             "\"bat\":%d,\"chg\":%d,\"time\":\"%s\",\"timeok\":%d,\"wx\":\"%s\",\"city\":\"%s\","
             "\"ip\":\"%s\",\"mode\":%d,\"conn\":%d,\"wcode\":%d}",
             sn.page, sn.fish, sn.sat, sn.bright, sn.vol, sn.sound_on, sn.transform, sn.bat_pct,
             sn.charging, tbuf, time_ok ? 1 : 0, wxstr.c_str(), wx_ok ? city_buf : "", ip_buf,
             mode, conn ? 1 : 0, wx_code);
    s_web->send(200, "application/json", buf);
}

void start_sta_server() {
    s_web->on("/", []() { s_web->send(200, "text/html", CONTROL_HTML); });
    s_web->on("/api", handle_api);
    s_web->onNotFound([]() { s_web->send(404, "text/plain", "not found"); });
    s_web->begin();
}

// ---------------------------------------------------------------- 天气

bool jnum(const String &body, const char *key, float &out) {
    const String pat = String("\"") + key + "\":";
    const int p = body.indexOf(pat);
    if (p < 0) return false;
    const int q = p + pat.length();
    const char *start = body.c_str() + q;
    char *end = nullptr;
    const float v = strtof(start, &end);
    if (end == start) return false;
    out = v;
    return true;
}

void fetch_weather() {
    const City *c = find_city(s_city);
    char url[224];
    snprintf(url, sizeof(url),
             "%s/v1/forecast?latitude=%.2f&longitude=%.2f"
             "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,"
             "weather_code,wind_speed_10m&timezone=auto",
             cfg::kWxHost, c->lat, c->lon);
    HTTPClient http;
    http.setConnectTimeout(4000);
    http.setTimeout(4000);
    float temp = 0, feels = 0, hum = 0, wind = 0, code = 0, isday = 1;
    bool ok = false;
    if (http.begin(url)) {
        const int rc = http.GET();
        if (rc == 200) {
            const String body = http.getString();
            // current_units 段里有同名的字符串字段（"temperature_2m":"°C"），
            // 只在 "current":{...} 段内解析，否则会命中单位段导致解析失败
            int cp = body.indexOf("\"current\":");
            const String cur = cp >= 0 ? body.substring(cp) : body;
            ok = jnum(cur, "temperature_2m", temp) && jnum(cur, "weather_code", code);
            if (!jnum(cur, "apparent_temperature", feels)) feels = temp;
            jnum(cur, "relative_humidity_2m", hum);
            jnum(cur, "wind_speed_10m", wind);
            jnum(cur, "is_day", isday);
            if (!ok) Serial.println("[net] 天气数据解析失败");
        } else {
            Serial.printf("[net] 天气 HTTP %d\n", rc);
        }
        http.end();
    }
    if (ok) {
        portENTER_CRITICAL(&s_mux);
        s_st.wx_ok = true;
        s_st.wx_temp = temp;
        s_st.wx_feels = feels;
        s_st.wx_humidity = (int)lroundf(hum);
        s_st.wx_wind = wind;
        s_st.wx_code = (int)code;
        s_st.wx_is_day = isday >= 0.5f ? 1 : 0;
        strlcpy(s_st.wx_text, wx_text((int)code), sizeof(s_st.wx_text));
        strlcpy(s_st.city, s_city, sizeof(s_st.city));
        s_st.wx_ms = millis();
        portEXIT_CRITICAL(&s_mux);
        Serial.printf("[net] 天气 %.1f℃ 体感 %.1f 湿度 %d%% 风 %.1f %s\n", temp, feels, (int)hum,
                      wind, wx_text((int)code));
    }
}

// ---------------------------------------------------------------- 任务

void net_task(void *) {
    // 读取保存的配网信息
    s_prefs.begin("net", true);
    const String ssid = s_prefs.getString("ssid", "");
    const String pass = s_prefs.getString("pass", "");
    const String city = s_prefs.getString("city", "北京");
    s_prefs.end();
    strlcpy(s_ssid, ssid.c_str(), sizeof(s_ssid));
    strlcpy(s_pass, pass.c_str(), sizeof(s_pass));
    if (city.length() >= 2) strlcpy(s_city, city.c_str(), sizeof(s_city));

    s_web = new WebServer(80);

    // WiFi 启动后连续失败 3 次（例如连接时崩溃/掉电重启）则自动放弃已存 WiFi 回到配网
    if (s_ssid[0]) {
        s_prefs.begin("net", false);
        const uint8_t tries = s_prefs.getUChar("boottry", 0);
        if (tries >= 3) {
            s_prefs.remove("ssid");
            s_prefs.remove("pass");
            s_prefs.putUChar("boottry", 0);
            s_prefs.end();
            s_ssid[0] = 0;
            s_pass[0] = 0;
            Serial.println("[net] WiFi 连续启动失败，已清除配置并回到配网模式");
        } else {
            s_prefs.putUChar("boottry", tries + 1);
            s_prefs.end();
        }
    }

    bool sta = false;
    if (s_ssid[0]) {
        Serial.printf("[net] 连接 %s …\n", s_ssid);
        WiFi.mode(WIFI_STA);
        Serial.println("[net] mode STA ok");
        WiFi.setHostname("cybertank");
        WiFi.setTxPower(WIFI_POWER_8_5dBm);  // 降低发射峰值电流，避免电池/USB 供电不足 brownout 复位
        WiFi.setAutoReconnect(true);
        Serial.println("[net] config ok, begin...");
        WiFi.begin(s_ssid, s_pass);
        Serial.printf("[net] begin called, status=%d\n", (int)WiFi.status());
        const uint32_t t0 = millis();
        uint32_t last_wait_log = 0;
        while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) {
            if (millis() - last_wait_log >= 1000) {
                last_wait_log = millis();
                Serial.printf("[net] wait %lums status=%d stack=%u\n", (unsigned long)(millis() - t0),
                              (int)WiFi.status(), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
            }
            delay(80);
        }
        if (WiFi.status() == WL_CONNECTED) {
            sta = true;
        } else {
            Serial.println("[net] 连不上，转入配网模式");
            WiFi.disconnect(true);
            s_prefs.begin("net", false);
            s_prefs.putUChar("boottry", 0);
            s_prefs.end();
        }
    } else {
        Serial.println("[net] 没有存 WiFi，进入配网模式");
    }

    if (sta) {
        s_prefs.begin("net", false);
        s_prefs.putUChar("boottry", 0);
        s_prefs.end();
        // 必须用 configTzTime：configTime() 内部会重新 setenv(TZ) 把时区覆盖成 UTC
        configTzTime("CST-8", "ntp.aliyun.com", "ntp1.aliyun.com", "time.cloudflare.com");
        const String ip = WiFi.localIP().toString();
        const int rssi = WiFi.RSSI();
        portENTER_CRITICAL(&s_mux);
        s_st.mode = MODE_STA;
        s_st.connected = true;
        strlcpy(s_st.ip, ip.c_str(), sizeof(s_st.ip));
        s_st.rssi = rssi;
        portEXIT_CRITICAL(&s_mux);
        start_sta_server();
        Serial.printf("[net] 已连接，IP %s\n", ip.c_str());
    } else {
        start_ap();
    }

    uint32_t last_sec = 0, last_ntp = 0, wx_due = 0, lost_t = 0;
    bool wx_seen = false;

    for (;;) {
        if (s_dns) s_dns->processNextRequest();
        if (s_web) s_web->handleClient();

        const uint32_t now = millis();
        if (now - last_sec < 500) {
            vTaskDelay(pdMS_TO_TICKS(2));
            continue;
        }
        last_sec = now;

        if (s_st.mode == MODE_STA) {
            const bool conn = WiFi.status() == WL_CONNECTED;
            if (conn) {
                lost_t = 0;
                const String ip = WiFi.localIP().toString();
                const int rssi = WiFi.RSSI();
                portENTER_CRITICAL(&s_mux);
                s_st.connected = true;
                strlcpy(s_st.ip, ip.c_str(), sizeof(s_st.ip));
                s_st.rssi = rssi;
                portEXIT_CRITICAL(&s_mux);
            } else {
                portENTER_CRITICAL(&s_mux);
                s_st.connected = false;
                portEXIT_CRITICAL(&s_mux);
                if (lost_t == 0) lost_t = now;
                if (now - lost_t > 8000) {
                    lost_t = now;
                    WiFi.reconnect();
                }
            }

            // NTP：拿到可信时间就置位
            if (!s_st.time_ok && now - last_ntp > 1000) {
                last_ntp = now;
                const time_t t = time(nullptr);
                if (t > 1700000000) {
                    portENTER_CRITICAL(&s_mux);
                    s_st.time_ok = true;
                    s_st.sync_ms = millis() ? millis() : 1;
                    portEXIT_CRITICAL(&s_mux);
                    Serial.println("[net] NTP 对时成功");
                }
            }

            // 天气：联网稳定 2.5 秒后取第一次，之后每 30 分钟；失败 20 秒后重试
            if (conn) {
                if (!wx_seen) {
                    wx_seen = true;
                    wx_due = now + 2500;
                }
                if ((int32_t)(now - wx_due) >= 0) {
                    fetch_weather();
                    wx_due = now + (s_st.wx_ok ? 30u * 60u * 1000u : 20000u);
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

}  // namespace

void net_init() {
    if (!s_q) s_q = xQueueCreate(12, sizeof(NetCmdMsg));
    portENTER_CRITICAL(&s_mux);
    s_st.mode = MODE_OFF;
    portEXIT_CRITICAL(&s_mux);
    // 网络任务：核心 0 低优先级，阻塞的 HTTP/NTP 不卡渲染
    xTaskCreatePinnedToCore(net_task, "net", 16384, nullptr, 1, nullptr, 0);
}

NetStatus net_status() {
    NetStatus copy;
    portENTER_CRITICAL(&s_mux);
    copy = s_st;
    portEXIT_CRITICAL(&s_mux);
    return copy;
}

bool net_poll_cmd(NetCmdMsg &out) {
    if (!s_q) return false;
    return xQueueReceive(s_q, &out, 0) == pdTRUE;
}

void net_set_snapshot(const ApiSnapshot &s) {
    portENTER_CRITICAL(&s_mux);
    s_snap = s;
    portEXIT_CRITICAL(&s_mux);
}
