#include "net.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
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
#include "core/ascii_tank.h"
#include "core/console_icons.h"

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

void push_cmd(uint8_t cmd, int v = 0, int v2 = 0) {
    if (!s_q) return;
    NetCmdMsg m = {cmd, v, v2};
    xQueueSend(s_q, &m, 0);
}

String city_options() {
    String opts;
    for (const City &c : CITIES) {
        opts += "<option";
        if (!strcmp(c.name, s_city)) opts += " selected";
        opts += ">";
        opts += c.name;
        opts += "</option>";
    }
    return opts;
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
s.innerHTML='<option value="">— 选择网络 —</option>';
l.forEach(n=>{const o=document.createElement('option');o.textContent=n.ssid;s.appendChild(o);});
s.onchange=()=>{document.getElementById('ssid').value=''}})}
scan();
document.getElementById('ssid').oninput=e=>{if(e.target.value)document.getElementById('net').value=''};
</script></body></html>)HTML";

void handle_root() {
    String html = PROVISION_HTML;
    html.replace("%CITIES%", city_options());
    s_web->send(200, "text/html", html);
}

void handle_scan() {
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) {
        s_web->send(200, "application/json", "[]");
        return;
    }
    if (n == WIFI_SCAN_FAILED) {
        WiFi.scanNetworks(true);
        s_web->send(200, "application/json", "[]");
        return;
    }
    // 去重（保留最强信号）、去掉隐藏网络，按信号从强到弱排序
    struct NetItem {
        String ssid;
        int rssi;
        bool sec;
    };
    NetItem items[16];
    int cnt = 0;
    for (int i = 0; i < n && cnt < 16; i++) {
        const String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue;
        const int rssi = WiFi.RSSI(i);
        const bool sec = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
        int found = -1;
        for (int k = 0; k < cnt; k++)
            if (items[k].ssid == ssid) {
                found = k;
                break;
            }
        if (found >= 0) {
            if (rssi > items[found].rssi) {
                items[found].rssi = rssi;
                items[found].sec = sec;
            }
            continue;
        }
        items[cnt].ssid = ssid;
        items[cnt].rssi = rssi;
        items[cnt].sec = sec;
        cnt++;
    }
    for (int i = 1; i < cnt; i++) {
        NetItem t = items[i];
        int j = i - 1;
        while (j >= 0 && items[j].rssi < t.rssi) {
            items[j + 1] = items[j];
            j--;
        }
        items[j + 1] = t;
    }
    String json = "[";
    for (int i = 0; i < cnt; i++) {
        if (i) json += ",";
        String esc = items[i].ssid;
        esc.replace("\\", "\\\\");
        esc.replace("\"", "\\\"");
        json += "{\"ssid\":\"" + esc + "\",\"rssi\":" + String(items[i].rssi) +
                ",\"sec\":" + (items[i].sec ? "1" : "0") + "}";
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
    String pass = s_web->arg("pass");
    const String city = s_web->arg("city");
    // 同名网络且密码留空：沿用已保存的密码（只改城市或重新提交时不用重输）
    if (ssid.length() && pass.length() == 0 && ssid == String(s_ssid)) pass = String(s_pass);

    const char *ok_page =
        "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<body style='background:#04141a;color:#c9fbf6;font-family:sans-serif;text-align:center;padding-top:60px'>"
        "<h2>✅ 已保存</h2><p>鱼缸正在重启并连接 WiFi…</p></body>";
    if (ssid.length() && ssid.length() < 33 && pass.length() < 65) {
        s_prefs.begin("net", false);
        s_prefs.putString("ssid", ssid);
        s_prefs.putString("pass", pass);
        s_prefs.putUChar("boottry", 0);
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

const char CONTROL_HTML[] PROGMEM = R"HTML(<!doctype html><html lang="zh-CN"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#04141a">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-title" content="赛博鱼缸">
<title>赛博鱼缸 · 手机控制台</title>
<style>
:root{--card:rgba(10,42,50,.78);--line:rgba(60,220,200,.22);--acc:#3cf0dc;--txt:#dcfffa;--dim:#7ab3b5;--warn:#ffc15e;--bad:#ff6e6e;--ok:#5cf2a3;--mono:ui-monospace,Consolas,"Courier New",monospace}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html{background:radial-gradient(140% 70% at 50% -10%,#0c3c47 0%,#05191f 45%,#020a0e 100%) fixed;min-height:100%}
body{margin:0 auto;max-width:520px;padding:0 14px calc(88px + env(safe-area-inset-bottom));color:var(--txt);font-family:system-ui,-apple-system,"PingFang SC","Microsoft YaHei",sans-serif;font-size:15px;line-height:1.45}
header{position:sticky;top:0;z-index:30;display:flex;align-items:center;justify-content:space-between;gap:8px;padding:12px 0 10px;background:linear-gradient(#04141af5,#04141ae0 72%,#04141a00);backdrop-filter:blur(6px)}
.brand{font-size:19px;font-weight:800;letter-spacing:.4px;white-space:nowrap}
.brand span{color:var(--acc);text-shadow:0 0 14px rgba(60,240,220,.45)}
.pill{display:inline-flex;align-items:center;gap:6px;font-size:12px;padding:5px 10px;border-radius:999px;background:rgba(9,42,50,.92);border:1px solid var(--line);color:var(--dim);max-width:62%;overflow:hidden;white-space:nowrap;text-overflow:ellipsis;font-variant-numeric:tabular-nums}
.dot{flex:none;width:7px;height:7px;border-radius:50%;background:var(--bad);box-shadow:0 0 8px var(--bad)}
.dot.on{background:var(--ok);box-shadow:0 0 8px var(--ok)}
.tab{display:none}
.tab.on{display:block;animation:fade .22s ease}
@keyframes fade{from{opacity:0;transform:translateY(4px)}to{opacity:1;transform:none}}
.card{background:linear-gradient(160deg,rgba(13,50,60,.88),rgba(5,26,33,.9));border:1px solid var(--line);border-radius:16px;padding:14px;margin:12px 0;box-shadow:0 10px 26px rgba(0,0,0,.28)}
.card h3{margin:0 0 12px;font-size:13px;font-weight:700;letter-spacing:1px;color:var(--acc);display:flex;align-items:center;justify-content:space-between;gap:8px}
.card h3 small{font-weight:400;color:var(--dim);letter-spacing:0;font-size:12px}
.hint{color:var(--dim);font-size:12px;line-height:1.6}
.hint b{white-space:nowrap;color:#b8f3ee}
#ovCrab img{height:22px;width:auto;vertical-align:-6px;display:inline-block}
.row{display:flex;align-items:center;gap:10px}
.between{justify-content:space-between}
.grow{flex:1;min-width:0}
button{font:inherit;color:inherit;cursor:pointer;border:0;background:none;padding:0}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:6px;min-height:42px;padding:8px 14px;border-radius:12px;background:rgba(18,66,74,.75);border:1px solid rgba(60,220,200,.3);color:#c8fffa;font-size:14px;font-weight:600;transition:transform .08s,background .15s,border-color .15s}
.btn:active{transform:scale(.96)}
.btn.primary{background:linear-gradient(135deg,#1fb8a3,#1a8d80);border-color:rgba(120,255,235,.55);color:#02191c;box-shadow:0 6px 18px rgba(30,200,180,.25)}
.btn.danger{background:rgba(90,24,28,.6);border-color:rgba(255,110,110,.45);color:#ffc4c4}
.btn.ghost{background:rgba(9,40,48,.5)}
.btn:disabled{opacity:.4;pointer-events:none}
.btn.wide{width:100%}
.btn.sm{min-height:34px;padding:4px 10px;font-size:12px;border-radius:9px}
.grp{display:flex;gap:8px;flex-wrap:wrap}
.grp>.btn{flex:1 1 0;min-width:0;padding:8px 6px}
.seg{display:grid;grid-template-columns:repeat(4,1fr);gap:6px}
#pgSeg{grid-template-columns:repeat(3,1fr)}
.seg .btn{padding:8px 2px;font-size:12px;min-height:48px;font-weight:500;line-height:1.3}
.seg .btn.on{background:linear-gradient(135deg,#1d9d8d,#166e66);border-color:var(--acc);color:#fff;box-shadow:0 0 14px rgba(60,240,220,.25)}
.bar{height:8px;border-radius:99px;background:rgba(120,180,180,.16);overflow:hidden}
.bar i{display:block;height:100%;border-radius:99px;background:linear-gradient(90deg,#1fa896,#4cf3df);transition:width .35s ease}
.bar.warn i{background:linear-gradient(90deg,#d98a22,#ffc15e)}
.bar.bad i{background:linear-gradient(90deg,#c74040,#ff7b7b)}
.statgrid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.stat{background:rgba(5,28,35,.65);border:1px solid rgba(60,220,200,.13);border-radius:12px;padding:9px 11px;min-width:0}
.stat .k{font-size:11px;color:var(--dim);letter-spacing:.4px}
.stat .v{font-size:15px;font-weight:650;margin-top:2px;word-break:break-all}
.hero{display:flex;align-items:center;gap:14px}
.hero .pct{font-size:34px;font-weight:800;line-height:1;font-variant-numeric:tabular-nums}
.hero .pct small{font-size:15px;font-weight:600;color:var(--dim)}
.spgrid{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
.sp{position:relative;display:flex;flex-direction:column;align-items:center;gap:3px;padding:9px 4px 7px;border-radius:12px;background:rgba(5,30,37,.72);border:1px solid rgba(60,220,200,.14);transition:border-color .15s,background .15s,transform .08s}
.sp:active{transform:scale(.96)}
.sp.sel{border-color:var(--acc);background:rgba(17,74,76,.72);box-shadow:0 0 0 1px rgba(60,240,220,.35),0 0 16px rgba(60,240,220,.18)}
.sp .g{font-family:var(--mono);font-size:13px;font-weight:700;letter-spacing:-.3px;white-space:nowrap;min-height:18px;display:flex;align-items:center}
.sp .g.cart,.invitem .g.cart{font-weight:400;letter-spacing:0;line-height:0}
.sp .g.cart{width:86px;height:54px;justify-content:center}
.sp .g.cart img,.invitem .g.cart img{max-width:100%;max-height:100%;width:auto;height:auto;object-fit:contain;display:block;pointer-events:none;filter:drop-shadow(0 2px 5px rgba(0,0,0,.35))}
.sp .n{font-size:12px;color:#c8f5f0}
.sp .cnt{position:absolute;top:4px;right:5px;font-size:10px;padding:1px 5px;border-radius:99px;background:rgba(60,240,220,.16);color:var(--acc)}
.sp .cnt.zero{display:none}
.qty{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-top:12px;padding:8px 10px;border-radius:12px;background:rgba(4,22,28,.65);border:1px solid rgba(60,220,200,.14)}
.step{display:flex;align-items:center;gap:2px}
.step button{width:38px;height:38px;border-radius:10px;background:rgba(18,66,74,.8);border:1px solid rgba(60,220,200,.3);font-size:20px;line-height:1;color:var(--acc);font-weight:700}
.step b{min-width:34px;text-align:center;font-size:19px;font-variant-numeric:tabular-nums}
.invitem{padding:10px 0;border-top:1px dashed rgba(90,190,180,.16)}
.invitem:first-child{border-top:0;padding-top:0}
.invitem .g{font-family:var(--mono);font-size:13px;font-weight:700;width:64px;flex:none;letter-spacing:-.3px;white-space:nowrap}
.invitem .g.cart{width:64px;height:46px;display:flex;align-items:center;justify-content:center;border-radius:11px;background:rgba(5,30,37,.55);border:1px solid rgba(60,220,200,.12);padding:2px}
.invitem .info{flex:1;min-width:0}
.invitem .nm{font-size:13px;display:flex;justify-content:space-between;gap:6px;align-items:baseline}
.invitem .nm em{font-style:normal;color:var(--dim);font-size:11px;flex:none}
.invitem .bar{margin-top:5px;height:5px}
.tglabel{position:relative;display:block;width:46px;height:26px;flex:none}
input[type=checkbox].tg{position:absolute;inset:0;opacity:0;width:100%;height:100%;margin:0;cursor:pointer;z-index:2}
.toggle{position:absolute;inset:0;border-radius:99px;background:rgba(120,180,180,.22);border:1px solid rgba(60,220,200,.25);transition:background .18s;pointer-events:none}
.toggle::after{content:"";position:absolute;top:2px;left:2px;width:20px;height:20px;border-radius:50%;background:#9fd8d4;transition:transform .18s,background .18s}
.toggle.on{background:linear-gradient(135deg,#1fb8a3,#178a7d);border-color:rgba(120,255,235,.5)}
.toggle.on::after{transform:translateX(20px);background:#02191c}
.slwrap{display:flex;align-items:center;gap:10px;margin-top:6px}
.slwrap .btn{min-height:38px;padding:0 12px;font-size:18px;font-weight:700;color:var(--acc);min-width:42px}
input[type=range]{-webkit-appearance:none;appearance:none;flex:1;min-width:0;height:28px;background:transparent;margin:0}
input[type=range]::-webkit-slider-runnable-track{height:8px;border-radius:99px;background:linear-gradient(90deg,var(--acc) var(--p,50%),rgba(120,180,180,.18) var(--p,50%))}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:22px;height:22px;border-radius:50%;background:#eafffb;border:3px solid var(--acc);margin-top:-7px;box-shadow:0 2px 8px rgba(0,0,0,.4)}
input[type=range]::-moz-range-track{height:8px;border-radius:99px;background:rgba(120,180,180,.18)}
input[type=range]::-moz-range-progress{height:8px;border-radius:99px;background:var(--acc)}
input[type=range]::-moz-range-thumb{width:18px;height:18px;border-radius:50%;background:#eafffb;border:3px solid var(--acc)}
.val{font-size:22px;font-weight:800;font-variant-numeric:tabular-nums;color:var(--acc);letter-spacing:0}
input[type=text],input[type=password],select{width:100%;min-height:44px;padding:9px 11px;font-size:16px;border-radius:11px;border:1px solid rgba(60,220,200,.28);background:rgba(4,24,30,.85);color:var(--txt);outline:none}
input:focus,select:focus{border-color:var(--acc)}
label.f{display:block;font-size:12px;color:var(--dim);margin:12px 0 5px}
.net{display:flex;align-items:center;gap:10px;width:100%;padding:9px 10px;margin-top:6px;border-radius:11px;background:rgba(5,30,37,.7);border:1px solid rgba(60,220,200,.12);text-align:left}
.net.sel{border-color:var(--acc);background:rgba(17,74,76,.7)}
.net .nm{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-size:14px}
.sig{display:inline-flex;align-items:flex-end;gap:2px;height:14px;flex:none}
.sig i{width:3px;border-radius:1px;background:rgba(120,180,180,.22)}
.sig i:nth-child(1){height:4px}.sig i:nth-child(2){height:7px}.sig i:nth-child(3){height:10px}.sig i:nth-child(4){height:14px}
.sig.q1 i:nth-child(1),.sig.q2 i:nth-child(-n+2),.sig.q3 i:nth-child(-n+3),.sig.q4 i:nth-child(-n+4){background:var(--acc)}
.lock{font-size:11px;color:var(--dim);flex:none}
nav{position:fixed;left:50%;transform:translateX(-50%);bottom:0;width:100%;max-width:520px;z-index:40;display:grid;grid-template-columns:repeat(4,1fr);gap:4px;padding:8px 14px calc(8px + env(safe-area-inset-bottom));background:linear-gradient(#04141a00,#04141af2 35%,#04141a);backdrop-filter:blur(8px)}
nav button{display:flex;flex-direction:column;align-items:center;gap:2px;padding:7px 0 5px;border-radius:12px;color:var(--dim);font-size:11px;font-weight:600;transition:color .15s,background .15s}
nav button svg{width:22px;height:22px;stroke:currentColor;fill:none;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
nav button.on{color:var(--acc);background:rgba(40,190,175,.12)}
#snack{position:fixed;left:50%;bottom:calc(86px + env(safe-area-inset-bottom));transform:translate(-50%,10px);z-index:60;padding:9px 16px;border-radius:99px;background:rgba(8,40,46,.96);border:1px solid var(--line);color:var(--txt);font-size:13px;opacity:0;pointer-events:none;transition:opacity .2s,transform .2s;max-width:86vw;text-align:center}
#snack.on{opacity:1;transform:translate(-50%,0)}
#snack.bad{border-color:rgba(255,110,110,.5);color:#ffc9c9}
#ov{position:fixed;inset:0;z-index:80;display:none;align-items:center;justify-content:center;padding:24px;background:rgba(2,10,14,.88);backdrop-filter:blur(4px);text-align:center}
#ov.on{display:flex}
#ov .box{max-width:340px;padding:24px 20px;border-radius:18px;background:linear-gradient(160deg,#0c343e,#061c23);border:1px solid var(--line)}
.spin{width:34px;height:34px;margin:0 auto 14px;border-radius:50%;border:3px solid rgba(60,240,220,.2);border-top-color:var(--acc);animation:sp .9s linear infinite}
@keyframes sp{to{transform:rotate(360deg)}}
#ov .box small{display:block;color:var(--dim);font-size:12px;margin-top:8px;line-height:1.7}
</style></head><body>
<header>
<div class="brand">🐟 <span>赛博鱼缸</span></div>
<div class="pill"><i class="dot" id="hdot"></i><span id="hst">连接中…</span></div>
</header>
<main>
<section id="tab-tank" class="tab on">
<div class="card">
<h3>鱼缸 <small><span id="tkCnt">-/-</span> 条</small></h3>
<div class="row between" style="margin-bottom:8px"><span class="hint">平均饱食度</span><b id="tkSat" style="font-size:14px">--%</b></div>
<div class="bar" id="tkSatBar"><i style="width:0%"></i></div>
<div class="row between" style="margin-top:8px"><span class="hint" id="tkTip">—</span><span class="hint">最低 <b id="tkLow">--%</b></span></div>
<div class="row between" style="margin-top:6px"><span class="hint">常驻居民</span><span class="hint"><b id="ovCrab" style="color:#ff9a5c;font-family:var(--mono)">(_^_)</b> 螃蟹 ×1</span></div>
</div>
<div class="card">
<h3>喂食与互动</h3>
<div class="grp">
<button class="btn primary" data-act="feed">🍤 投喂一把</button>
<button class="btn" data-act="stir">🌀 搅水</button>
</div>
<div class="grp" style="margin-top:8px">
<button class="btn ghost" data-act="clear">💧 换水</button>
<button class="btn ghost" data-act="rescape">🪸 换景</button>
</div>
</div>
<div class="card">
<h3>投放小鱼 <small>选择品种与数量</small></h3>
<div class="spgrid" id="spgrid"></div>
<div class="qty">
<div><div class="hint">投放数量</div><div class="hint" id="qHint">剩余空间 — 条</div></div>
<div class="step"><button id="qMinus">−</button><b id="qVal">1</b><button id="qPlus">＋</button></div>
</div>
<button class="btn primary wide" id="btnAdd" style="margin-top:10px">投放小鱼</button>
</div>
<div class="card">
<h3>放生小鱼 <small id="invHint">至少保留 1 条鱼</small></h3>
<div id="inv"></div>
</div>
</section>
<section id="tab-ctl" class="tab">
<div class="card">
<h3>音量 <small><span id="volVal" class="val">--%</span></small></h3>
<div class="slwrap">
<button class="btn" id="volMinus">−</button>
<input type="range" id="volSlider" min="0" max="100" step="5">
<button class="btn" id="volPlus">＋</button>
</div>
<div class="row between" style="margin-top:12px">
<div><b style="font-size:14px">声音</b><div class="hint">开启环境水声与音效</div></div>
<label class="tglabel"><input type="checkbox" class="tg" id="sndChk"><i class="toggle" id="sndTg"></i></label>
</div>
</div>
<div class="card">
<h3>屏幕亮度 <small><span id="brVal" class="val">--%</span></small></h3>
<div class="slwrap"><input type="range" id="brSlider" min="10" max="100" step="5"></div>
<div class="hint" style="margin-top:6px">夜间 22:00–07:00 自动降至 55%</div>
</div>
<div class="card">
<h3>棱镜模式 <small>30mm 分光棱镜</small></h3>
<div class="row between">
<div><b style="font-size:14px">开启棱镜模式</b><div class="hint" id="prismDesc">上下翻转画面，适配棱镜</div></div>
<label class="tglabel"><input type="checkbox" class="tg" id="prismChk"><i class="toggle" id="prismTg"></i></label>
</div>
<div class="seg" id="trSeg" style="margin-top:12px">
<button class="btn" data-tr="0">正常<br>直看</button>
<button class="btn" data-tr="1">左右<br>镜像</button>
<button class="btn" data-tr="2">上下<br>翻转</button>
<button class="btn" data-tr="3">旋转<br>180°</button>
</div>
<div class="hint" style="margin-top:8px">不放棱镜选「正常直看」；放上 30mm 棱镜通常选「上下翻转」。触摸坐标会自动跟随方向。</div>
</div>
<div class="card">
<h3>画面风格 <small>鱼缸页显示</small></h3>
<div class="seg" id="stSeg">
<button class="btn" data-st="0">ASCII<br>字符画</button>
<button class="btn" data-st="1">卡通<br>精灵</button>
</div>
<div class="hint" style="margin-top:8px">ASCII 字符画是经典细线风格；卡通精灵为彩色插画风格（摇头摆尾、水母脉动、螃蟹爬行）。切换立即生效、自动保存，手机控制台「鱼缸」页的品种与图标同步切换：ASCII 显示 17 种字符鱼，卡通精灵直接显示 `assets/cartoon` 素材原图（小丑鱼、斑马鱼、黄天使、蓝天使、青天使等 13 种卡通鱼）。</div>
</div>
<div class="card">
<h3>屏幕页面 <small>当前：<b id="pgNow">—</b></small></h3>
<div class="seg" id="pgSeg">
<button class="btn" data-pg="0">🐟<br>鱼缸</button>
<button class="btn" data-pg="1">📊<br>状态</button>
<button class="btn" data-pg="2">⛅<br>天气</button>
<button class="btn" data-pg="3">🕒<br>时间</button>
<button class="btn" data-pg="4">🔋<br>电量</button>
<button class="btn" data-pg="5">📶<br>网络</button>
</div>
<div class="grp" style="margin-top:8px">
<button class="btn ghost" data-act="prev">◀ 上一页</button>
<button class="btn ghost" data-act="next">下一页 ▶</button>
</div>
</div>
</section>
<section id="tab-net" class="tab">
<div class="card">
<h3>当前网络 <small id="netMode">—</small></h3>
<div class="row between">
<div class="grow">
<div style="font-size:16px;font-weight:700" id="netSsid">—</div>
<div class="hint" id="netIp">IP —</div>
</div>
<div style="text-align:right">
<span class="sig" id="netSig"><i></i><i></i><i></i><i></i></span>
<div class="hint" id="netRssi">—</div>
</div>
</div>
<div class="statgrid" style="margin-top:12px">
<div class="stat"><div class="k">天气城市</div><div class="v" id="netCity">—</div></div>
<div class="stat"><div class="k">局域网域名</div><div class="v" style="font-size:12px">cybertank.local</div></div>
</div>
</div>
<div class="card">
<h3>设置 WiFi <small>保存后自动重启</small></h3>
<button class="btn wide" id="scanBtn">📡 扫描附近 WiFi</button>
<div id="netlist"></div>
<form id="wifiForm" autocomplete="off">
<label class="f">WiFi 名称</label>
<input type="text" id="wssid" placeholder="选择上方网络或手动输入" maxlength="32">
<label class="f">WiFi 密码 <span id="wpassTip"></span></label>
<input type="password" id="wpass" placeholder="WiFi 密码（开放网络留空）" maxlength="64">
<label class="f">天气城市</label>
<select id="wcity">%CITIES%</select>
<button type="submit" class="btn primary wide" style="margin-top:14px">保存并连接</button>
</form>
<div class="hint" style="margin-top:10px">保存后鱼缸会重启并连接新网络；连不上会自动开启配网热点 <b>%APPREFIX%XXXX</b>。若更换了 WiFi，请让手机连到同一个 WiFi，再访问 <b>http://cybertank.local</b> 或鱼缸的新 IP。</div>
</div>
<div class="card">
<h3>重新配网</h3>
<div class="hint">清除已保存的 WiFi 并重启，鱼缸会开启配网热点 <b>%APPREFIX%XXXX</b>（密码 <b>%APPASS%</b>），手机连接该热点后打开 <b>http://192.168.4.1</b>。</div>
<button class="btn danger wide" id="btnReset" style="margin-top:10px">清除 WiFi 并进入配网</button>
</div>
</section>
<section id="tab-sys" class="tab">
<div class="card">
<h3>电源 <small id="sysBatTxt">—</small></h3>
<div class="hero">
<div class="pct"><span id="sysBatPct">--</span><small>%</small></div>
<div class="grow">
<div class="bar" id="sysBatBar"><i style="width:0%"></i></div>
<div class="hint" style="margin-top:6px"><span id="sysBatV">—</span></div>
</div>
</div>
</div>
<div class="card">
<h3>鱼缸状态</h3>
<div class="statgrid">
<div class="stat"><div class="k">小鱼数量</div><div class="v" id="sysFish">—</div></div>
<div class="stat"><div class="k">平均饱食度</div><div class="v" id="sysSat">—</div></div>
<div class="stat"><div class="k">最饿的一条</div><div class="v" id="sysLow">—</div></div>
<div class="stat"><div class="k">屏幕当前页面</div><div class="v" id="sysPage">—</div></div>
</div>
</div>
<div class="card">
<h3>环境</h3>
<div class="statgrid">
<div class="stat"><div class="k">时间</div><div class="v" id="sysTime">—</div></div>
<div class="stat"><div class="k">天气 · 城市</div><div class="v" id="sysWx">—</div></div>
</div>
</div>
<div class="card">
<h3>固件与硬件</h3>
<div class="statgrid">
<div class="stat"><div class="k">固件版本</div><div class="v" id="sysFw">—</div></div>
<div class="stat"><div class="k">本次重启原因</div><div class="v" id="sysRr">—</div></div>
<div class="stat"><div class="k">运行时间</div><div class="v" id="sysUp">—</div></div>
<div class="stat"><div class="k">芯片</div><div class="v" id="sysChip">—</div></div>
<div class="stat"><div class="k">空闲内存</div><div class="v" id="sysHeap">—</div></div>
<div class="stat"><div class="k">PSRAM</div><div class="v" id="sysPsram">—</div></div>
<div class="stat"><div class="k">Flash</div><div class="v" id="sysFlash">—</div></div>
<div class="stat"><div class="k">MAC 地址</div><div class="v" style="font-size:12px" id="sysMac">—</div></div>
</div>
</div>
</section>
</main>
<nav>
<button data-tab="tank" class="on"><svg viewBox="0 0 24 24"><path d="M2 12c3-5 8-7 12-4l5-3v14l-5-3c-4 3-9 1-12-4z"/><circle cx="8" cy="11" r=".8" fill="currentColor" stroke="none"/></svg>鱼缸</button>
<button data-tab="ctl"><svg viewBox="0 0 24 24"><path d="M4 7h9M18 7h2M4 17h2M11 17h9"/><circle cx="15.5" cy="7" r="2.3"/><circle cx="8.5" cy="17" r="2.3"/></svg>控制</button>
<button data-tab="net"><svg viewBox="0 0 24 24"><path d="M2.5 9.5a15 15 0 0 1 19 0M5.5 13a10.5 10.5 0 0 1 13 0M8.8 16.3a5.5 5.5 0 0 1 6.4 0"/><circle cx="12" cy="19.5" r="1" fill="currentColor" stroke="none"/></svg>网络</button>
<button data-tab="sys"><svg viewBox="0 0 24 24"><rect x="6" y="6" width="12" height="12" rx="2"/><path d="M9 2v2M15 2v2M9 20v2M15 20v2M2 9h2M2 15h2M20 9h2M20 15h2"/><circle cx="12" cy="12" r="2"/></svg>系统</button>
</nav>
<div id="snack"></div>
<div id="ov"><div class="box"><div class="spin" id="ovspin"></div><div id="ovt">设备重启中…</div><small id="ovs"></small><button class="btn ghost sm" id="ovBtn" style="display:none;margin-top:14px">关闭</button></div></div>
<script>
const $=id=>document.getElementById(id);
const SP=[
{k:'green',n:'绿宝石',g:'><>',c:'#50c878'},
{k:'dart',n:'蓝飞镖',g:">))'>",c:'#2aa8ff'},
{k:'puff',n:'粉河豚',g:'oO0',c:'#ff7fc0'},
{k:'emperor',n:'皇帝鱼',g:"><(('>",c:'#ffb800'},
{k:'violet',n:'紫罗兰',g:'~~{o}',c:'#b06cff'},
{k:'snapper',n:'红鲷',g:'><((o>',c:'#ff4a3c'},
{k:'wrasse',n:'橙隆头',g:'><(((>`',c:'#ff8c1a'},
{k:'glider',n:'青滑翔',g:"><(('>",c:'#18c9b8'},
{k:'indigo',n:'靛蓝鱼',g:'}>{{{*>',c:'#8f7cff'},
{k:'lilac',n:'紫丁香',g:'><((*>',c:'#c878ff'},
{k:'tetra',n:'霓虹灯',g:">(')>",c:'#ff9ec8'},
{k:'minnow',n:'黄金鲦',g:">'>",c:'#ffe14a'},
{k:'jelly',n:'发光水母',g:'{~o~}',c:'#7df9ff'},
{k:'angel',n:'热带神仙鱼',g:'><{o}>',c:'#ffd166'},
{k:'lantern',n:'发光灯笼鱼',g:'*~o>',c:'#b8ff5c'},
{k:'butterfly',n:'蝴蝶鱼',g:'><}o}>',c:'#ff80b5'},
{k:'seahorse',n:'小海马',g:'~@>',c:'#ffb86b'}
];
// 卡通精灵品种：名称与 assets/cartoon/*.png 一致；img 为 /icon?i= 图标下标；mem 为映射到的字符画品种下标，rep 为投放时使用的默认品种
const CS=[
{n:'小丑鱼',c:'#ff8a3c',rep:5,mem:[5]},
{n:'斑马鱼',c:'#4fd1ff',rep:0,mem:[0]},
{n:'黄天使',c:'#ffb347',rep:3,mem:[3]},
{n:'蓝天使',c:'#7cc8e8',rep:1,mem:[1]},
{n:'青天使',c:'#86dcb0',rep:14,mem:[14]},
{n:'神仙鱼',c:'#ffd166',rep:13,mem:[8,13]},
{n:'紫灯鱼',c:'#b06cff',rep:4,mem:[4,9,10]},
{n:'蓝灯鱼',c:'#2aa8ff',rep:11,mem:[11]},
{n:'蝴蝶鱼',c:'#ff80b5',rep:15,mem:[15]},
{n:'金鱼',c:'#ffb86b',rep:2,mem:[2,6]},
{n:'魔鬼鱼',c:'#18c9b8',rep:7,mem:[7]},
{n:'水母',c:'#7df9ff',rep:12,mem:[12]},
{n:'海马',c:'#ffc46b',rep:16,mem:[16]}
];
const CRAB={n:'螃蟹',ic:'(_^_)',c:'#ff8a4a',img:13};
const RAND=-1,PAGE=['鱼缸','状态','天气','时间','电量','网络'],TR=['正常直看','左右镜像','上下翻转','旋转180°'];
const RR=['未知','上电启动','外部复位','软件重启','程序崩溃','中断看门狗','任务看门狗','看门狗','深睡唤醒','欠压复位','SDIO'];
let S={},selSp=0,qty=1,hold={},ovActive=false,ssidInit=false,cityInit=false,scanning=false,ovTimer=null,spMode=null;
function catList(cart){
return cart?CS.map((s,i)=>({n:s.n,img:i,c:s.c,rep:s.rep,mem:s.mem})):SP.map((s,i)=>({n:s.n,ic:s.g,c:s.c,rep:i,mem:[i]}));
}
function paintGlyph(el,s,cart){
el.className='g'+(cart?' cart':'');
el.style.color=s.c;el.textContent='';
if(cart){const im=document.createElement('img');im.src='/icon?i='+s.img+'&v=2';im.alt=s.n;im.draggable=false;el.appendChild(im);}
else el.textContent=s.ic;
}
function snack(msg,cls){const t=$('snack');t.textContent=msg;t.className='on'+(cls==='bad'?' bad':'');clearTimeout(t._h);t._h=setTimeout(()=>{t.className=''},1800);}
function sigQ(r){return r>=-55?4:r>=-67?3:r>=-78?2:1;}
function satCls(v){return v<25?'bad':v<50?'warn':'';}
function fmtUp(s){s=Math.floor(s||0);const d=Math.floor(s/86400);s%=86400;const h=Math.floor(s/3600),m=Math.floor(s/60)%60,x=s%60;const p=n=>String(n).padStart(2,'0');return (d?d+'天 ':'')+p(h)+':'+p(m)+':'+p(x);}
function setSlider(el,v,isHold){if(v==null)return;if(!isHold)el.value=v;const mn=+el.min,mx=+el.max;el.style.setProperty('--p',((el.value-mn)/(mx-mn)*100)+'%');}
function buildSp(list,cart){
const box=$('spgrid');box.innerHTML='';
list.forEach((s,i)=>{
const b=document.createElement('button');b.className='sp';b.type='button';b.dataset.i=i;
const c=document.createElement('span');c.className='cnt zero';c.id='spc'+i;
const g=document.createElement('span');g.id='spg'+i;paintGlyph(g,s,cart);
const n=document.createElement('span');n.className='n';n.textContent=s.n;
b.appendChild(c);b.appendChild(g);b.appendChild(n);
b.onclick=()=>{selSp=i;render();};
box.appendChild(b);
});
const b=document.createElement('button');b.className='sp';b.type='button';b.dataset.i=RAND;
const g=document.createElement('span');g.className='g';g.style.color='#9fd8d4';g.textContent='✦ 随机';
const n=document.createElement('span');n.className='n';n.textContent='惊喜鱼';
b.appendChild(g);b.appendChild(n);
b.onclick=()=>{selSp=RAND;render();};
box.appendChild(b);
}
async function api(cmd,params,msg,opt){
const p=Object.assign({cmd},params||{});
const q=new URLSearchParams(p).toString();
try{
const r=await fetch('/api?'+q,{cache:'no-store'});
if(!r.ok)throw new Error('http');
S=await r.json();
if(opt&&opt.patch)Object.assign(S,opt.patch);
render();
if(msg)snack(msg);
clearTimeout(window._post);window._post=setTimeout(refresh,450);
}catch(e){snack('请求失败，设备可能离线','bad');}
}
async function refresh(){
if(ovActive)return;
try{
const r=await fetch('/api',{cache:'no-store'});
if(!r.ok)throw new Error('http');
S=await r.json();render();
}catch(e){$('hdot').className='dot';$('hst').textContent='离线 / 重连中…';}
}
async function releaseGroup(s,all){
const mem=s.mem.filter(m=>(S.counts&&S.counts[m]||0)>0);
if(!mem.length)return;
if(!all){await api('fishrelease',{v:mem[0],n:1},'已放生 1 条 · '+s.n);return;}
for(let k=0;k<mem.length;k++){
const c=(S.counts&&S.counts[mem[k]])||0;if(!c)continue;
await api('fishrelease',{v:mem[k],n:c},k===mem.length-1?('已放生 · '+s.n):null);
}
}
function renderInv(){
const box=$('inv');box.innerHTML='';
const counts=S.counts||[],fl=S.flist||[],cart=(S.stl|0)===1,list=catList(cart);
let any=false;
list.forEach((s)=>{
let c=0;s.mem.forEach(m=>c+=counts[m]||0);if(!c)return;any=true;
const sats=fl.filter(f=>s.mem.indexOf(f[0])>=0).map(f=>f[1]);
const avg=sats.length?Math.round(sats.reduce((a,b)=>a+b,0)/sats.length):0;
const item=document.createElement('div');item.className='invitem';
const row=document.createElement('div');row.className='row';
const g=document.createElement('span');paintGlyph(g,s,cart);
const info=document.createElement('div');info.className='info';
const nm=document.createElement('div');nm.className='nm';
const nl=document.createElement('span');nl.textContent=s.n+' ×'+c;
const nr=document.createElement('em');nr.textContent='饱食 '+avg+'%';
nm.appendChild(nl);nm.appendChild(nr);
const bar=document.createElement('div');bar.className='bar '+satCls(avg);
const bi=document.createElement('i');bi.style.width=Math.max(0,Math.min(100,avg))+'%';bar.appendChild(bi);
info.appendChild(nm);info.appendChild(bar);
row.appendChild(g);row.appendChild(info);item.appendChild(row);
const act=document.createElement('div');act.className='grp';act.style.marginTop='7px';
const b1=document.createElement('button');b1.className='btn sm';b1.textContent='放生 1 条';
b1.onclick=()=>releaseGroup(s,false);
const b2=document.createElement('button');b2.className='btn sm danger';b2.textContent='放生全部';
b2.onclick=()=>{if(confirm('放生全部 '+c+' 条「'+s.n+'」？'))releaseGroup(s,true);};
act.appendChild(b1);act.appendChild(b2);item.appendChild(act);
box.appendChild(item);
});
if(!any){const d=document.createElement('div');d.className='hint';d.textContent='鱼缸里还没有鱼';box.appendChild(d);}
const crab=document.createElement('div');crab.className='invitem';
const crow=document.createElement('div');crow.className='row';
const cg=document.createElement('span');paintGlyph(cg,CRAB,cart);
const cinfo=document.createElement('div');cinfo.className='info';
const cnm=document.createElement('div');cnm.className='nm';
const cnl=document.createElement('span');cnl.textContent='螃蟹 ×1';
const cnr=document.createElement('em');cnr.textContent='常驻 · 不可放生';
cnm.appendChild(cnl);cnm.appendChild(cnr);
const chint=document.createElement('div');chint.className='hint';chint.textContent='底栖清道夫，偶尔会夹手';
cinfo.appendChild(cnm);cinfo.appendChild(chint);
crow.appendChild(cg);crow.appendChild(cinfo);crab.appendChild(crow);box.appendChild(crab);
$('invHint').textContent=(S.fish>=7)?'鱼缸较挤，建议放生几条':'至少保留 1 条鱼';
}
function render(){
if(!S||S.conn===undefined)return;
const fish=S.fish||0,maxF=S.maxfish||8,sat=S.sat||0,low=(S.satlow==null?100:S.satlow),cart=(S.stl|0)===1;
$('hdot').className='dot'+(S.conn?' on':'');
$('hst').textContent=S.conn?('在线 · '+(S.ip||'')):(S.mode===1?'网络未连接':'未连接');
// 鱼缸
$('tkCnt').textContent=fish+' / '+maxF;
$('tkSat').textContent=sat+'%';
const sb=$('tkSatBar');sb.className='bar '+satCls(sat);sb.firstElementChild.style.width=Math.max(0,Math.min(100,sat))+'%';
$('tkLow').textContent=low+'%';
const hungry=(S.flist||[]).filter(f=>f[1]<40).length;
let tip='状态良好';if(fish>=maxF)tip='鱼缸已满，可先放生一些';else if(hungry>0)tip=hungry+' 条鱼饿了，快投喂吧';else if(sat<50)tip='鱼儿有点饿，快投喂吧';else if(fish>5)tip='鱼群热闹，注意别太挤';
$('tkTip').textContent=tip;
const counts=S.counts||[],list=catList(cart);
if(spMode!==cart){spMode=cart;selSp=0;buildSp(list,cart);}
const oc=$('ovCrab');oc.textContent='';
if(cart){const im=document.createElement('img');im.src='/icon?i='+CRAB.img+'&v=2';im.alt='螃蟹';oc.appendChild(im);oc.style.fontFamily='';oc.style.fontSize='';}
else{oc.textContent='(_^_)';oc.style.fontFamily='var(--mono)';oc.style.fontSize='';}
list.forEach((s,i)=>{
let c=0;s.mem.forEach(m=>c+=counts[m]||0);
const el=$('spc'+i);el.textContent=c;el.className='cnt'+(c?'':' zero');
const ge=$('spg'+i);if(ge)paintGlyph(ge,s,cart);
});
document.querySelectorAll('#spgrid .sp').forEach(el=>{el.classList.toggle('sel',+el.dataset.i===selSp);});
const rem=Math.max(0,maxF-fish);
const qn=rem>0?Math.min(qty,rem):0;
$('qVal').textContent=rem>0?qn:0;
$('qHint').textContent=rem>0?('剩余空间 '+rem+' 条'):'鱼缸已满，先放生一些';
$('btnAdd').disabled=rem<=0;
const selName=selSp===RAND?'随机':(list[selSp]?list[selSp].n:'随机');
$('btnAdd').textContent=rem>0?('投放 '+qn+' 条 · '+selName):'鱼缸已满';
renderInv();
// 控制
setSlider($('volSlider'),S.vo,hold.vol);$('volVal').textContent=(S.vo||0)+'%';
setSlider($('brSlider'),S.br,hold.br);$('brVal').textContent=(S.br||0)+'%';
$('sndChk').checked=!!S.snd;$('sndTg').className='toggle'+(S.snd?' on':'');
const tr=S.tr|0;
$('prismChk').checked=tr===2;$('prismTg').className='toggle'+(tr===2?' on':'');
document.querySelectorAll('#trSeg .btn').forEach(el=>el.classList.toggle('on',+el.dataset.tr===tr));
$('prismDesc').textContent=['正常直看（不放棱镜）','左右镜像画面','上下翻转 · 适配 30mm 棱镜','旋转 180°'][tr]||'';
const st=S.stl|0;
document.querySelectorAll('#stSeg .btn').forEach(el=>el.classList.toggle('on',+el.dataset.st===st));
$('pgNow').textContent=PAGE[S.page]||'—';
document.querySelectorAll('#pgSeg .btn').forEach(el=>el.classList.toggle('on',+el.dataset.pg===S.page));
// 网络
$('netSsid').textContent=S.ssid||'—';
$('netIp').textContent='IP '+(S.ip||'—');
const rssi=S.rssi||0,q=sigQ(rssi);
$('netSig').className='sig'+(rssi?' q'+q:'');
$('netRssi').textContent=rssi?(rssi+' dBm · '+['','弱','中','好','强'][q]):'—';
$('netMode').textContent=S.conn?'STA 已连接':'未连接';
$('netCity').textContent=S.city||'—';
if(!ssidInit&&S.ssid){$('wssid').value=S.ssid;ssidInit=true;}
if(!cityInit&&S.city){const sel=$('wcity');if([...sel.options].some(o=>o.value===S.city))sel.value=S.city;cityInit=true;}
const same=S.ssid&&$('wssid').value.trim()===S.ssid;
$('wpassTip').textContent=same?'（当前网络可留空）':'';
$('wpass').placeholder=same?'留空保持当前密码':'WiFi 密码（开放网络留空）';
// 系统
$('sysBatPct').textContent=S.bat||0;
const bb=$('sysBatBar');bb.className='bar '+((S.bat||0)<15?'bad':(S.bat||0)<35?'warn':'');bb.firstElementChild.style.width=Math.max(0,Math.min(100,S.bat||0))+'%';
$('sysBatTxt').textContent=S.chg?'充电中':(S.batp?'电池供电':'外接电源');
$('sysBatV').textContent=(S.batv?S.batv.toFixed(2)+' V':'—')+' · 鱼缸 '+fish+'/'+maxF+' 条';
$('sysFish').textContent=fish+' / '+maxF+' 条';
$('sysSat').textContent=sat+'%';
$('sysLow').textContent=low+'%';
$('sysPage').textContent=PAGE[S.page]||'—';
$('sysTime').textContent=S.timeok?S.time:'未同步（'+(S.time||'--:--')+'）';
$('sysWx').textContent=(S.wx||'暂无')+(S.city?' · '+S.city:'');
$('sysFw').textContent='v'+(S.fw||'—');
$('sysRr').textContent=RR[S.rr]||('#'+S.rr);
$('sysUp').textContent=fmtUp(S.up);
$('sysChip').textContent=(S.chip||'ESP32')+' @ '+(S.cpu||'')+'MHz';
$('sysHeap').textContent=(S.heap!=null?S.heap+' KB':'—');
$('sysPsram').textContent=(S.psram_total!=null?(S.psram_free+' / '+S.psram_total+' KB'):'—');
$('sysFlash').textContent=S.flash?S.flash+' MB':'—';
$('sysMac').textContent=S.mac||'—';
}
function showOv(title,sub,spin){
ovActive=true;$('ov').className='on';
$('ovspin').style.display=spin===false?'none':'block';
$('ovt').textContent=title;$('ovs').innerHTML=sub||'';
$('ovBtn').style.display='none';
}
function hideOv(){ovActive=false;$('ov').className='';clearInterval(ovTimer);}
async function waitBack(tries){
clearInterval(ovTimer);let n=0;
ovTimer=setInterval(async()=>{
n++;
try{
const r=await fetch('/api',{cache:'no-store'});
if(r.ok){const j=await r.json();hideOv();S=j;render();snack('已重新连接');return;}
}catch(e){}
if(n>=tries){clearInterval(ovTimer);showOv('暂时无法连接鱼缸','若更换了 WiFi，鱼缸 IP 可能已变化：请让手机连接同一 WiFi，访问 <b>http://cybertank.local</b>，或重新配网（热点 %APPREFIX%XXXX）。',false);$('ovBtn').style.display='inline-flex';$('ovBtn').onclick=hideOv;}
},2000);
}
function bindSlider(el,key,cmd,onVal){
let t=null;
const fire=()=>{t=null;api(cmd,{v:+el.value},null,{patch:{[key==='vol'?'vo':'br']:+el.value}});};
el.addEventListener('pointerdown',()=>{hold[key]=true;});
const rel=()=>{hold[key]=false;};
el.addEventListener('pointerup',rel);el.addEventListener('pointercancel',rel);
el.addEventListener('input',()=>{onVal(+el.value);clearTimeout(t);t=setTimeout(fire,220);});
el.addEventListener('change',()=>{if(t){clearTimeout(t);fire();}});
}
async function doScan(){
if(scanning)return;scanning=true;
$('scanBtn').textContent='扫描中…';
const list=$('netlist');list.innerHTML='<div class="hint" style="margin-top:8px">正在扫描附近 WiFi…</div>';
for(let i=0;i<24;i++){
try{
const r=await fetch('/scan',{cache:'no-store'});
const l=await r.json();
if(l.length){renderNets(l);scanning=false;$('scanBtn').textContent='📡 重新扫描';return;}
}catch(e){}
await new Promise(x=>setTimeout(x,700));
}
scanning=false;$('scanBtn').textContent='📡 重新扫描';
list.innerHTML='<div class="hint" style="margin-top:8px">没有扫描到网络，请重试或手动输入名称</div>';
}
function renderNets(l){
const box=$('netlist');box.innerHTML='';
l.forEach(n=>{
const b=document.createElement('button');b.type='button';b.className='net';
const q=sigQ(n.rssi);
const sig=document.createElement('span');sig.className='sig q'+q;sig.innerHTML='<i></i><i></i><i></i><i></i>';
const nm=document.createElement('span');nm.className='nm';nm.textContent=n.ssid;
const lk=document.createElement('span');lk.className='lock';lk.textContent=n.sec?'🔒':'🔓';
b.appendChild(sig);b.appendChild(nm);b.appendChild(lk);
b.onclick=()=>{
$('wssid').value=n.ssid;$('wpass').value='';$('wpass').focus();
box.querySelectorAll('.net').forEach(x=>x.classList.remove('sel'));b.classList.add('sel');
const same=S.ssid===n.ssid;$('wpassTip').textContent=same?'（当前网络可留空）':'';
$('wpass').placeholder=same?'留空保持当前密码':'WiFi 密码（开放网络留空）';
};
box.appendChild(b);
});
}
function initUI(){
spMode=false;buildSp(catList(false),false);
document.querySelectorAll('[data-act]').forEach(b=>{
b.onclick=()=>{
const a=b.dataset.act;
if(a==='feed')api('feed',{},'已投喂');
else if(a==='stir')api('stir',{},'搅动水流');
else if(a==='clear')api('clear',{},'换水完成');
else if(a==='rescape')api('rescape',{},'换景完成');
else if(a==='prev')api('prev',{},null,{patch:{}});
else if(a==='next')api('next');
};
});
$('qMinus').onclick=()=>{qty=Math.max(1,qty-1);render();};
$('qPlus').onclick=()=>{qty=Math.min(8,qty+1);render();};
$('btnAdd').onclick=()=>{
const rem=Math.max(0,(S.maxfish||8)-(S.fish||0));
if(rem<=0){snack('鱼缸已满，先放生一些','bad');return;}
const n=Math.min(qty,rem),list=catList((S.stl|0)===1);
const it=selSp===RAND?null:list[selSp];
const sp=it?it.rep:-1,nm=it?it.n:'随机';
api('fishadd',{v:sp,n},'已投放 '+n+' 条 · '+nm);
};
$('volMinus').onclick=()=>{const v=Math.max(0,(S.vo||0)-5);api('vol',{v},null,{patch:{vo:v}});};
$('volPlus').onclick=()=>{const v=Math.min(100,(S.vo||0)+5);api('vol',{v},null,{patch:{vo:v}});};
bindSlider($('volSlider'),'vol','vol',v=>{$('volVal').textContent=v+'%';});
bindSlider($('brSlider'),'br','bright',v=>{$('brVal').textContent=v+'%';});
$('sndChk').onchange=e=>{const v=e.target.checked?1:0;api('snd',{v},v?'声音已打开':'声音已关闭',{patch:{snd:v}});};
$('prismChk').onchange=e=>{const v=e.target.checked?2:0;api('tr',{v},v?'已开启棱镜模式':'已关闭棱镜模式',{patch:{tr:v}});};
document.querySelectorAll('#trSeg .btn').forEach(b=>{
b.onclick=()=>{const v=+b.dataset.tr;api('tr',{v},'画面 · '+TR[v],{patch:{tr:v}});};
});
document.querySelectorAll('#stSeg .btn').forEach(b=>{
b.onclick=()=>{const v=+b.dataset.st;api('style',{v},'画面风格 · '+(v?'卡通精灵':'ASCII 字符画'),{patch:{stl:v}});};
});
document.querySelectorAll('#pgSeg .btn').forEach(b=>{
b.onclick=()=>{const v=+b.dataset.pg;api('page',{v},'切换页面 · '+PAGE[v],{patch:{page:v}});};
});
document.querySelectorAll('nav button').forEach(b=>{
b.onclick=()=>{
document.querySelectorAll('nav button').forEach(x=>x.classList.toggle('on',x===b));
document.querySelectorAll('.tab').forEach(t=>t.classList.toggle('on',t.id==='tab-'+b.dataset.tab));
try{localStorage.setItem('ca_tab',b.dataset.tab);}catch(e){}
window.scrollTo(0,0);
};
});
try{const lt=localStorage.getItem('ca_tab');const nb=document.querySelector('nav button[data-tab="'+lt+'"]');if(nb)nb.click();}catch(e){}
$('scanBtn').onclick=doScan;
$('wifiForm').onsubmit=async e=>{
e.preventDefault();
const ssid=$('wssid').value.trim();
if(!ssid){snack('请填写 WiFi 名称','bad');return;}
const body=new URLSearchParams({ssid,pass:$('wpass').value,city:$('wcity').value}).toString();
showOv('正在保存并重启…','鱼缸会自动重连网络');
try{await fetch('/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});}catch(err){}
showOv('鱼缸正在重启并连接 WiFi…','若更换了网络，请让手机连接同一 WiFi 后访问 <b>http://cybertank.local</b> 或鱼缸新 IP');
waitBack(25);
};
$('btnReset').onclick=async()=>{
if(!confirm('清除已保存的 WiFi 并重启进入配网模式？'))return;
showOv('正在进入配网模式…','');
try{await fetch('/api?cmd=resetwifi',{cache:'no-store'});}catch(e){}
setTimeout(()=>{
showOv('已进入配网模式','手机连接热点 <b>%APPREFIX%XXXX</b>（密码 <b>%APPASS%</b>），打开 <b>http://192.168.4.1</b> 重新配网。',false);
$('ovBtn').style.display='inline-flex';$('ovBtn').onclick=hideOv;
},2200);
};
refresh();
setInterval(()=>{if(document.visibilityState==='visible')refresh();},2000);
}
initUI();
</script></body></html>)HTML";

void handle_control() {
    String html = CONTROL_HTML;
    html.replace("%CITIES%", city_options());
    html.replace("%APPREFIX%", cfg::kApPrefix);
    html.replace("%APPASS%", cfg::kApPass);
    s_web->sendHeader("Cache-Control", "no-cache");
    s_web->send(200, "text/html", html);
}

void handle_icon() {
    const int i = s_web->arg("i").toInt();
    if (i < 0 || i >= console_icons::COUNT) {
        s_web->send(404, "text/plain", "not found");
        return;
    }
    const console_icons::Icon &ic = console_icons::get((uint8_t)i);
    s_web->sendHeader("Cache-Control", "public, max-age=86400");
    s_web->send_P(200, PSTR("image/png"), (PGM_P)ic.data, ic.len);
}

void handle_api() {
    const String cmd = s_web->arg("cmd");
    const int v = s_web->arg("v").toInt();
    const int n = s_web->arg("n").toInt();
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
    } else if (cmd == "fishadd") {
        const int sp = (v >= 0 && v < tank::SP_COUNT) ? v : -1;
        int cnt = n > 0 ? n : 1;
        if (cnt > tank::Tank::MAX_FISH) cnt = tank::Tank::MAX_FISH;
        push_cmd(NCMD_FISH_ADD, sp, cnt);
    } else if (cmd == "fishrelease") {
        const int sp = (v >= 0 && v < tank::SP_COUNT) ? v : -1;
        int cnt = n > 0 ? n : 1;
        if (cnt > tank::Tank::MAX_FISH) cnt = tank::Tank::MAX_FISH;
        push_cmd(NCMD_FISH_RELEASE, sp, cnt);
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
    } else if (cmd == "snd") {
        push_cmd(NCMD_SOUND_SET, v ? 1 : 0);
    } else if (cmd == "sound") {
        push_cmd(NCMD_SOUND_TOGGLE);
    } else if (cmd == "tr") {
        push_cmd(NCMD_TRANSFORM_SET, v & 3);
    } else if (cmd == "style") {
        push_cmd(NCMD_STYLE_SET, v ? 1 : 0);
    } else if (cmd == "transform") {
        push_cmd(NCMD_TRANSFORM_NEXT);
    } else if (cmd == "resetwifi") {
        s_prefs.begin("net", false);
        s_prefs.remove("ssid");
        s_prefs.remove("pass");
        s_prefs.putUChar("boottry", 0);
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
    const int rssi = s_st.rssi;
    char wx_text_buf[16], ip_buf[16];
    strlcpy(wx_text_buf, s_st.wx_text, sizeof(wx_text_buf));
    strlcpy(ip_buf, s_st.ip, sizeof(ip_buf));
    portEXIT_CRITICAL(&s_mux);

    char tbuf[8] = "--:--";
    if (time_ok) {
        const time_t t = time(nullptr);
        const tm *lt = localtime(&t);
        snprintf(tbuf, sizeof(tbuf), "%02d:%02d", lt->tm_hour, lt->tm_min);
    }
    String wxstr;
    if (wx_ok) {
        char wb[40];
        snprintf(wb, sizeof(wb), "%s %d°", wx_text_buf, (int)lroundf(wx_temp));
        wxstr = wb;
    }
    String ssid_esc = s_ssid;
    ssid_esc.replace("\\", "\\\\");
    ssid_esc.replace("\"", "\\\"");
    String city_esc = s_city;
    city_esc.replace("\\", "\\\\");
    city_esc.replace("\"", "\\\"");

    const uint64_t mac = ESP.getEfuseMac();
    char mac_buf[18];
    snprintf(mac_buf, sizeof(mac_buf), "%02X:%02X:%02X:%02X:%02X:%02X",
             (unsigned)(mac & 0xFF), (unsigned)((mac >> 8) & 0xFF),
             (unsigned)((mac >> 16) & 0xFF), (unsigned)((mac >> 24) & 0xFF),
             (unsigned)((mac >> 32) & 0xFF), (unsigned)((mac >> 40) & 0xFF));

    String j;
    j.reserve(1100);
    j += "{\"page\":";
    j += sn.page;
    j += ",\"fish\":";
    j += sn.fish;
    j += ",\"maxfish\":";
    j += tank::Tank::MAX_FISH;
    j += ",\"sat\":";
    j += sn.sat;
    j += ",\"satlow\":";
    j += sn.sat_low;
    j += ",\"br\":";
    j += sn.bright;
    j += ",\"vo\":";
    j += sn.vol;
    j += ",\"snd\":";
    j += sn.sound_on;
    j += ",\"tr\":";
    j += sn.transform;
    j += ",\"stl\":";
    j += sn.style;
    j += ",\"bat\":";
    j += sn.bat_pct;
    j += ",\"chg\":";
    j += sn.charging;
    j += ",\"batp\":";
    j += sn.bat_present;
    j += ",\"batv\":";
    j += String(sn.bat_v > 0 ? sn.bat_v : 0.0f, 2);
    j += ",\"up\":";
    j += (unsigned long)sn.uptime_s;
    j += ",\"heap\":";
    j += (unsigned long)sn.heap_kb;
    j += ",\"psram_free\":";
    j += (unsigned long)sn.psram_free_kb;
    j += ",\"psram_total\":";
    j += (unsigned long)sn.psram_total_kb;
    j += ",\"rr\":";
    j += sn.reset_reason;
    j += ",\"time\":\"";
    j += tbuf;
    j += "\",\"timeok\":";
    j += time_ok ? 1 : 0;
    j += ",\"wx\":\"";
    j += wxstr;
    j += "\",\"wxok\":";
    j += wx_ok ? 1 : 0;
    j += ",\"wcode\":";
    j += wx_code;
    j += ",\"city\":\"";
    j += city_esc;
    j += "\",\"ssid\":\"";
    j += ssid_esc;
    j += "\",\"ip\":\"";
    j += ip_buf;
    j += "\",\"rssi\":";
    j += rssi;
    j += ",\"mode\":";
    j += mode;
    j += ",\"conn\":";
    j += conn ? 1 : 0;
    j += ",\"fw\":\"";
    j += cfg::kFwVersion;
    j += "\",\"chip\":\"";
    j += ESP.getChipModel();
    j += "\",\"cpu\":";
    j += (unsigned long)ESP.getCpuFreqMHz();
    j += ",\"flash\":";
    j += (unsigned)(ESP.getFlashChipSize() / (1024 * 1024));
    j += ",\"mac\":\"";
    j += mac_buf;
    j += "\",\"flist\":[";
    for (int i = 0; i < sn.fish && i < tank::Tank::MAX_FISH; i++) {
        if (i) j += ",";
        j += "[";
        j += (int)sn.fish_sp[i];
        j += ",";
        j += (int)sn.fish_sat[i];
        j += "]";
    }
    j += "],\"counts\":[";
    for (int sp = 0; sp < tank::SP_COUNT; sp++) {
        if (sp) j += ",";
        int c = 0;
        for (int i = 0; i < sn.fish && i < tank::Tank::MAX_FISH; i++)
            if (sn.fish_sp[i] == sp) c++;
        j += c;
    }
    j += "]}";
    s_web->send(200, "application/json", j);
}

void start_sta_server() {
    MDNS.begin("cybertank");  // 局域网可用 http://cybertank.local 访问
    MDNS.addService("http", "tcp", 80);
    s_web->on("/", handle_control);
    s_web->on("/icon", handle_icon);
    s_web->on("/api", handle_api);
    s_web->on("/scan", handle_scan);
    s_web->on("/save", HTTP_POST, handle_save);
    s_web->onNotFound([]() { s_web->send(404, "text/plain", "not found"); });
    s_web->begin();
    WiFi.scanNetworks(true);  // 后台预扫描，配网页打开就快了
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
    portENTER_CRITICAL(&s_mux);
    strlcpy(s_st.ssid, s_ssid, sizeof(s_st.ssid));
    portEXIT_CRITICAL(&s_mux);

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
