#include "ui/web_ui_server.h"
#include "psram_allocator.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include <Esp.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <pgmspace.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#endif

namespace {

#if !defined(UNIT_TEST) && defined(ARDUINO)
struct PinMeta {
    const char* signal;
    const char* role;
};

constexpr PinMeta kPinMetaTable[] = {
    {"spi2Mosi", "SPI2 MOSI"},     {"spi2Sck", "SPI2 SCK"},      {"spi2Miso", "SPI2 MISO"},
    {"tftCs", "TFT CS"},           {"tftDc", "TFT DC"},          {"tftRst", "TFT RST"},
    {"tftBl", "TFT Backlight"},    {"sdCs", "MicroSD CS"},       {"touchCs", "Touch CS"},
    {"spi3Miso", "SPI3 MISO"},     {"spi3Sck", "SPI3 SCK"},      {"spi3Mosi", "SPI3 MOSI"},
    {"cc1101Cs", "CC1101 CS"},     {"cc1101Gdo0", "CC1101 GDO0"},{"cc1101Gdo2", "CC1101 GDO2"},
    {"nrf24Csn", "nRF24 CSN"},     {"nrf24Ce", "nRF24 CE"},      {"i2cSda", "I2C0 SDA"},
    {"i2cScl", "I2C0 SCL"},        {"gpsTx", "UART1 TX"},        {"gpsRx", "UART1 RX"},
    {"irRx", "RMT IR RX"},         {"irTx", "RMT IR TX"},        {"rgbLed", "WS2812 RGB"},
    {"batAdc", "ADC1 Battery"},    {"btnSel", "BTN Select"},     {"btnUp", "BTN Up"},
    {"btnDown", "BTN Down"},       {"encA", "Encoder A"},        {"encB", "Encoder B"},
    {"nfcSpiCs", "PN532 SPI CS"},  {"nfcIrq", "PN532 IRQ"},      {"nfcRst", "PN532 RST"},
};

constexpr size_t MAX_JSON_BODY_BYTES = 49152;
constexpr size_t MAX_FS_READ_BYTES = 32768;

const char kFallbackIndexHtml[] PROGMEM = R"SENTINEL_UI(<!DOCTYPE html>
<html lang="en" data-theme="cyan">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>BOBO-S3</title>
<style>
:root{
  --bg:#060a0f;--bezel:#101720;--edge:#223042;--text:#e6edf5;--muted:#7f90a6;
  --accent:#22d3ee;--oled-bg:#041318;--oled-fg:#22d3ee;--oled-dim:#0c3844;
  --oled-inv-bg:#22d3ee;--oled-inv-fg:#031216;--ok:#22c55e;--warn:#f59e0b;
  --sans:system-ui,-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;
  --mono:ui-monospace,"SFMono-Regular",Menlo,Consolas,monospace;
}
html[data-theme="flipper"]{
  --accent:#ff8200;--oled-bg:#ff8200;--oled-fg:#120800;--oled-dim:#8f4700;
  --oled-inv-bg:#120800;--oled-inv-fg:#ff8200;--bezel:#1c150e;--edge:#422d18;
}
html[data-theme="bruce"]{
  --accent:#02de02;--oled-bg:#021104;--oled-fg:#02de02;--oled-dim:#0a4010;
  --oled-inv-bg:#02de02;--oled-inv-fg:#021104;--bezel:#0d160f;--edge:#1f3d23;
}
*,*::before,*::after{box-sizing:border-box}
html,body{
  margin:0;padding:12px;min-height:100vh;background:var(--bg);color:var(--text);
  font-family:var(--sans);display:flex;align-items:center;justify-content:center;
}
.device{
  width:min(100%,520px);background:var(--bezel);border:1px solid var(--edge);
  border-radius:18px;padding:14px;box-shadow:0 20px 50px rgba(0,0,0,.6);
}
.hdr{
  display:flex;align-items:center;justify-content:space-between;gap:8px;
  margin-bottom:10px;font-family:var(--mono);font-size:.76rem;color:var(--muted);
}
.brand{display:flex;align-items:center;gap:8px;color:var(--text);font-weight:750;letter-spacing:.05em}
.dot{width:8px;height:8px;border-radius:50%;background:var(--warn);display:inline-block}
.dot.live{background:var(--ok);box-shadow:0 0 8px var(--ok)}
.dots{display:flex;align-items:center;gap:6px}
.th-dot{
  width:14px;height:14px;border-radius:50%;border:2px solid rgba(255,255,255,.22);
  cursor:pointer;padding:0;background:transparent;
}
.th-dot.active{border-color:#fff;transform:scale(1.12)}
.oled{
  position:relative;aspect-ratio:2/1;width:100%;background:var(--oled-bg);
  border:2px solid var(--edge);border-radius:10px;overflow:hidden;
  display:flex;flex-direction:column;color:var(--oled-fg);font-family:var(--mono);
  box-shadow:inset 0 0 24px rgba(0,0,0,.35);
}
.oled.is-home .menu-view{display:none}
.oled:not(.is-home) .home-view{display:none}
.home-view{width:100%;height:100%;display:flex;cursor:pointer}
.home-cv{width:100%;height:100%;display:block;image-rendering:pixelated}
.menu-view{
  flex:1;display:flex;flex-direction:column;justify-content:space-between;
  padding:8px 10px;min-height:0;
}
.oled-top{
  display:flex;justify-content:space-between;align-items:center;gap:8px;
  padding-bottom:4px;border-bottom:1px solid var(--oled-dim);
  font-size:.82rem;font-weight:750;
}
.oled-body{
  flex:1;display:grid;grid-template-columns:1fr auto;gap:8px;
  align-items:center;min-height:0;padding:4px 0;
}
.oled-lines{display:flex;flex-direction:column;gap:3px;min-width:0}
.oled-row{
  font-size:.84rem;line-height:1.25;padding:2px 6px;border-radius:4px;
  white-space:nowrap;overflow:hidden;text-overflow:ellipsis;
}
.oled-row.sel{background:var(--oled-inv-bg);color:var(--oled-inv-fg);font-weight:750}
.side-cv{
  width:112px;height:84px;border-radius:6px;image-rendering:pixelated;
  background:var(--oled-bg);flex-shrink:0;
}
.oled-fb{
  position:absolute;left:0;right:0;bottom:0;padding:3px 8px;
  font-size:.76rem;font-weight:700;background:var(--oled-inv-bg);
  color:var(--oled-inv-fg);white-space:nowrap;overflow:hidden;text-overflow:ellipsis;
}
.controls{margin-top:12px;display:flex;flex-direction:column;gap:8px}
.row3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
.row2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.btn{
  appearance:none;border:1px solid var(--edge);background:#17202c;color:var(--text);
  border-radius:10px;padding:12px 10px;font-family:var(--mono);font-size:.84rem;
  font-weight:700;cursor:pointer;display:flex;align-items:center;justify-content:center;
  gap:6px;user-select:none;-webkit-tap-highlight-color:transparent;
  transition:transform .06s ease,border-color .12s ease;
}
.btn:active{transform:scale(.97);border-color:var(--accent)}
.btn-ok{border-color:var(--accent);color:var(--accent)}
@media(max-width:440px){
  .side-cv{width:88px;height:66px}
  .oled-row{font-size:.76rem}
}
</style>
</head>
<body>
<main class="device">
  <header class="hdr">
    <div class="brand">
      <span class="dot" id="wsDot"></span>
      <span>BOBO-S3</span>
      <span id="stateTag">BOBO IDLE</span>
    </div>
    <div class="dots" role="group" aria-label="OLED Theme">
      <button class="th-dot active" data-th="cyan" type="button" style="background:#22d3ee" title="Cyan" onclick="setTheme('cyan')"></button>
      <button class="th-dot" data-th="flipper" type="button" style="background:#ff8200" title="Flipper" onclick="setTheme('flipper')"></button>
      <button class="th-dot" data-th="bruce" type="button" style="background:#02de02" title="Bruce" onclick="setTheme('bruce')"></button>
    </div>
  </header>

  <section class="oled is-home" id="oled">
    <div class="home-view" onclick="sendNav('select')" title="Click to open menu">
      <canvas class="home-cv" id="homeCv" width="384" height="192"></canvas>
    </div>
    <div class="menu-view">
      <div class="oled-top">
        <span id="mTitle">MENU</span>
        <span id="mTag"></span>
      </div>
      <div class="oled-body">
        <div class="oled-lines" id="mLines"></div>
        <canvas class="side-cv" id="sideCv" width="128" height="96"></canvas>
      </div>
    </div>
    <div class="oled-fb" id="fbBar" style="display:none"></div>
  </section>

  <section class="controls" aria-label="Device Navigation">
    <div class="row3">
      <button class="btn" type="button" onclick="sendNav('up')">&#9650; UP</button>
      <button class="btn btn-ok" type="button" onclick="sendNav('select')">&#9679; OK</button>
      <button class="btn" type="button" onclick="sendNav('down')">&#9660; DOWN</button>
    </div>
    <div class="row2">
      <button class="btn" type="button" onclick="sendNav('back')">&#9664; BACK</button>
      <button class="btn" type="button" onclick="sendNav('long_select')">&#9632; LONG PRESS</button>
    </div>
  </section>
</main>

<script>
const scCache={};
const scPending={};
let curSc='BOOT_SPLASH',curFrame=0,curOneShot=true,nextSc='IDLE_CHILL',lastTickMs=0;
let lastHex='',curScreen=null,ws=null,wsLive=false;

function esc(s){
  return String(s==null?'':s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;');
}
function hexRgb(h){
  const s=h.trim().replace('#','');
  if(s.length===3)return [parseInt(s[0]+s[0],16),parseInt(s[1]+s[1],16),parseInt(s[2]+s[2],16)];
  return [parseInt(s.slice(0,2),16)||0,parseInt(s.slice(2,4),16)||0,parseInt(s.slice(4,6),16)||0];
}
function oledPalette(){
  const cs=getComputedStyle(document.documentElement);
  return {
    fg:cs.getPropertyValue('--oled-fg').trim()||'#22d3ee',
    bg:cs.getPropertyValue('--oled-bg').trim()||'#041318'
  };
}
function drawHex(cv,hex){
  if(!cv||!hex||hex.length<768)return;
  const pal=oledPalette(),fg=hexRgb(pal.fg),bg=hexRgb(pal.bg);
  const w=64,h=48,ctx=cv.getContext('2d');
  if(!cv._off){
    cv._off=document.createElement('canvas');
    cv._off.width=w;cv._off.height=h;
    cv._octx=cv._off.getContext('2d');
    cv._img=cv._octx.createImageData(w,h);
  }
  const d=cv._img.data;
  for(let r=0;r<h;r++){
    for(let c=0;c<8;c++){
      const o=(r*8+c)*2,v=parseInt(hex.slice(o,o+2),16)||0;
      for(let b=0;b<8;b++){
        const on=(v>>b)&1,p=(r*w+c*8+b)*4,col=on?fg:bg;
        d[p]=col[0];d[p+1]=col[1];d[p+2]=col[2];d[p+3]=255;
      }
    }
  }
  cv._octx.putImageData(cv._img,0,0);
  ctx.imageSmoothingEnabled=false;
  ctx.clearRect(0,0,cv.width,cv.height);
  ctx.drawImage(cv._off,0,0,cv.width,cv.height);
}
function paintFrame(hex){
  if(!hex||hex.length<768)return;
  lastHex=hex;
  drawHex(document.getElementById('homeCv'),hex);
  drawHex(document.getElementById('sideCv'),hex);
}
async function ensureScenario(name){
  if(!name||scCache[name]||scPending[name])return;
  scPending[name]=true;
  try{
    const r=await fetch('/api/mascot/scenario?name='+encodeURIComponent(name));
    if(r.ok){
      const d=await r.json();
      if(d&&d.ok&&Array.isArray(d.frames)&&d.frames.length){
        scCache[name]=d;
      }
    }
  }catch(_){}
  delete scPending[name];
}
function renderState(d){
  if(!d)return;
  if(d.screen)curScreen=d.screen;
  if(d.mascot){
    const m=d.mascot;
    document.getElementById('stateTag').textContent=m.sleeping?'SLEEPING':(m.statusLine||m.scenario||'BOBO');
    curOneShot=!!m.oneShot;
    nextSc=m.nextScenario||'';
    if(m.scenario&&m.scenario!==curSc){
      curSc=m.scenario;
      curFrame=m.frame||0;
      lastTickMs=0;
      ensureScenario(curSc);
      if(nextSc)ensureScenario(nextSc);
    }
    const cached=scCache[curSc];
    if(cached&&cached.frames&&cached.frames.length){
      paintFrame(cached.frames[curFrame%cached.frames.length]);
    }else if(m.frameHex){
      paintFrame(m.frameHex);
    }
  }
  const sc=curScreen;
  const oled=document.getElementById('oled');
  const fb=document.getElementById('fbBar');
  const isHome=!sc||sc.screen==='HOME'||!sc.lines||sc.lines.length===0;
  oled.classList.toggle('is-home',isHome);
  fb.style.display=(sc&&sc.feedback)?'block':'none';
  fb.textContent=(sc&&sc.feedback)||'';
  if(!isHome&&sc){
    document.getElementById('mTitle').textContent=sc.title||'MENU';
    document.getElementById('mTag').textContent=sc.rightTag||'';
    document.getElementById('mLines').innerHTML=(sc.lines||[]).map((ln,i)=>
      `<div class="oled-row ${i===sc.selectedRow?'sel':''}">${esc(ln)}</div>`
    ).join('');
  }
}
function animTick(ts){
  const cached=scCache[curSc];
  if(cached&&cached.frames&&cached.frames.length){
    const iv=Math.max(40,Math.floor(1000/(cached.fps||6)));
    if(ts-lastTickMs>=iv){
      lastTickMs=ts;
      if(curFrame+1>=cached.frames.length){
        if(curOneShot&&nextSc&&scCache[nextSc]){
          curSc=nextSc;curOneShot=false;curFrame=0;
        }else{
          curFrame=0;
        }
      }else{
        curFrame++;
      }
      const act=scCache[curSc];
      if(act&&act.frames&&act.frames.length){
        paintFrame(act.frames[curFrame%act.frames.length]);
      }
    }
  }
  requestAnimationFrame(animTick);
}
async function sendNav(ev){
  try{
    const r=await fetch('/api/nav',{
      method:'POST',headers:{'Content-Type':'application/json'},
      body:JSON.stringify({event:ev})
    });
    if(r.ok)renderState(await r.json());
  }catch(_){}
}
async function syncScreen(){
  try{
    const r=await fetch('/api/screen');
    if(r.ok)renderState(await r.json());
  }catch(_){}
}
function setTheme(name){
  document.documentElement.setAttribute('data-theme',name);
  try{localStorage.setItem('bobo_theme',name)}catch(_){}
  document.querySelectorAll('.th-dot').forEach(b=>b.classList.toggle('active',b.dataset.th===name));
  if(lastHex)paintFrame(lastHex);
}
function connectWs(){
  const proto=location.protocol==='https:'?'wss:':'ws:';
  ws=new WebSocket(proto+'//'+location.host+'/ws');
  ws.onopen=()=>{wsLive=true;document.getElementById('wsDot').classList.add('live');};
  ws.onmessage=ev=>{try{const d=JSON.parse(ev.data);if(d.type==='status')renderState(d)}catch(_){}};
  ws.onclose=()=>{wsLive=false;document.getElementById('wsDot').classList.remove('live');setTimeout(connectWs,2000);};
}
document.addEventListener('keydown',ev=>{
  const map={ArrowUp:'up',ArrowDown:'down',ArrowLeft:'back',Escape:'back',Backspace:'back',ArrowRight:'select'};
  if(ev.key==='Enter'){ev.preventDefault();sendNav(ev.shiftKey?'long_select':'select');return}
  if(ev.key==='l'||ev.key==='L'){ev.preventDefault();sendNav('long_select');return}
  if(map[ev.key]){ev.preventDefault();sendNav(map[ev.key])}
});
try{const th=localStorage.getItem('bobo_theme');if(th==='flipper'||th==='bruce'||th==='cyan')setTheme(th)}catch(_){}
ensureScenario('BOOT_SPLASH');
ensureScenario('IDLE_CHILL');
syncScreen();
connectWs();
setInterval(()=>{if(!wsLive)syncScreen();},650);
requestAnimationFrame(animTick);
</script>
</body>
</html>
)SENTINEL_UI";

struct UploadState {
    bool ok;
    bool targetSd;
    char path[192];
    size_t bytes;
    char error[64];
};

struct SdDownloadState {
    StorageDriver* storage = nullptr;
    char path[192] = {};
    uint64_t offset = 0;
    bool eof = false;
};

void sendJsonDoc(AsyncWebServerRequest* request, int code, const JsonDocument& doc) {
    String out;
    serializeJson(doc, out);
    request->send(code, "application/json; charset=utf-8", out);
}

void collectRequestBody(AsyncWebServerRequest* request,
                        uint8_t* data,
                        size_t len,
                        size_t index,
                        size_t total) {
    if (request == nullptr || total == 0 || total >= MAX_JSON_BODY_BYTES) {
        return;
    }
    if (index == 0) {
        if (request->_tempObject != nullptr) {
            std::free(request->_tempObject);
            request->_tempObject = nullptr;
        }
        request->_tempObject = std::malloc(total + 1);
        if (request->_tempObject != nullptr) {
            static_cast<char*>(request->_tempObject)[total] = '\0';
        }
    }
    if (request->_tempObject != nullptr && (index + len) <= total) {
        std::memcpy(static_cast<char*>(request->_tempObject) + index, data, len);
    }
}

bool parseRequestJsonBody(AsyncWebServerRequest* request, JsonDocument& doc) {
    if (request == nullptr || request->_tempObject == nullptr) {
        return false;
    }
    const char* raw = static_cast<const char*>(request->_tempObject);
    return deserializeJson(doc, raw) == DeserializationError::Ok;
}

bool equalsIgnoreCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (std::tolower(static_cast<unsigned char>(*a)) !=
            std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return (*a == '\0' && *b == '\0');
}

bool endsWithIgnoreCase(const char* str, const char* suffix) {
    if (str == nullptr || suffix == nullptr) {
        return false;
    }
    const size_t sl = std::strlen(str);
    const size_t xl = std::strlen(suffix);
    if (sl < xl) {
        return false;
    }
    return equalsIgnoreCase(str + (sl - xl), suffix);
}

bool parseStorageTarget(const char* fsStr, StorageTarget& out) {
    if (fsStr == nullptr || fsStr[0] == '\0' ||
        equalsIgnoreCase(fsStr, "littlefs") || equalsIgnoreCase(fsStr, "lfs")) {
        out = StorageTarget::LITTLEFS;
        return true;
    }
    if (equalsIgnoreCase(fsStr, "sd")) {
        out = StorageTarget::SD;
        return true;
    }
    return false;
}

bool isStorageMounted(const StorageDriver* storage, StorageTarget target) {
    if (storage == nullptr) {
        return false;
    }
    return (target == StorageTarget::LITTLEFS) ? storage->isLittleFsMounted() : storage->isSdMounted();
}

bool isSafeFsPath(const char* raw, char* out, size_t outLen, bool allowRoot) {
    if (raw == nullptr || out == nullptr || outLen < 4) {
        return false;
    }
    if (raw[0] == '\0') {
        if (!allowRoot) {
            return false;
        }
        out[0] = '/';
        out[1] = '\0';
        return true;
    }
    if (std::strstr(raw, "..") != nullptr || std::strchr(raw, '\\') != nullptr) {
        return false;
    }
    for (const char* p = raw; *p != '\0'; ++p) {
        if (static_cast<unsigned char>(*p) < 0x20) {
            return false;
        }
    }

    size_t pos = 0;
    out[pos++] = '/';
    bool prevSlash = true;
    for (const char* p = raw; *p != '\0'; ++p) {
        const char c = *p;
        if (c == '/') {
            if (!prevSlash) {
                if (pos + 1 >= outLen) {
                    return false;
                }
                out[pos++] = '/';
                prevSlash = true;
            }
        } else {
            if (pos + 1 >= outLen) {
                return false;
            }
            out[pos++] = c;
            prevSlash = false;
        }
    }
    if (pos > 1 && out[pos - 1] == '/') {
        --pos;
    }
    out[pos] = '\0';

    if (!allowRoot && std::strcmp(out, "/") == 0) {
        return false;
    }
    return true;
}

const char* extractBasename(const char* raw) {
    if (raw == nullptr) {
        return "";
    }
    const char* s1 = std::strrchr(raw, '/');
    const char* s2 = std::strrchr(raw, '\\');
    const char* best = (s1 > s2) ? s1 : s2;
    return (best != nullptr) ? (best + 1) : raw;
}

void ensureParentDirs(StorageDriver* storage, StorageTarget target, const char* cleanPath) {
    if (storage == nullptr || cleanPath == nullptr) {
        return;
    }
    char buf[192] = {};
    std::snprintf(buf, sizeof(buf), "%s", cleanPath);
    char* lastSlash = std::strrchr(buf, '/');
    if (lastSlash == nullptr || lastSlash == buf) {
        return;
    }
    *lastSlash = '\0';
    for (char* p = buf + 1; *p != '\0'; ++p) {
        if (*p == '/') {
            *p = '\0';
            storage->mkdir(target, buf);
            *p = '/';
        }
    }
    storage->mkdir(target, buf);
}

bool parseNavEvent(const char* raw, NavEvent& out) {
    if (raw == nullptr || raw[0] == '\0') {
        return false;
    }
    if (equalsIgnoreCase(raw, "up")) {
        out = NavEvent::UP;
        return true;
    }
    if (equalsIgnoreCase(raw, "down")) {
        out = NavEvent::DOWN;
        return true;
    }
    if (equalsIgnoreCase(raw, "select") || equalsIgnoreCase(raw, "ok") ||
        equalsIgnoreCase(raw, "right") || equalsIgnoreCase(raw, "enter")) {
        out = NavEvent::SELECT;
        return true;
    }
    if (equalsIgnoreCase(raw, "back") || equalsIgnoreCase(raw, "left")) {
        out = NavEvent::BACK;
        return true;
    }
    if (equalsIgnoreCase(raw, "long_select") || equalsIgnoreCase(raw, "long")) {
        out = NavEvent::LONG_SELECT;
        return true;
    }
    return false;
}

bool encodeProgmemFrameHex(const uint8_t* frameData, char* outHex, size_t outCap) {
    if (frameData == nullptr || outHex == nullptr ||
        outCap < (MASCOT_FRAME_BYTES * 2U + 1U)) {
        return false;
    }
    static constexpr char kHex[] = "0123456789abcdef";
    size_t outPos = 0;
    for (size_t b = 0; b < MASCOT_FRAME_BYTES; ++b) {
        const uint8_t v = pgm_read_byte(&frameData[b]);
        outHex[outPos++] = kHex[(v >> 4) & 0x0F];
        outHex[outPos++] = kHex[v & 0x0F];
    }
    outHex[outPos] = '\0';
    return true;
}

void appendMascotJson(JsonObject mObj, MascotAnimator* mascot, bool includeFrameHex = false) {
    if (mascot == nullptr) {
        return;
    }
    const MascotScenarioMeta& meta = mascot->scenarioMeta();
    const MascotScenario nextSc = mascot->nextScenario();
    const MascotScenarioMeta& nextMeta = MascotAnimator::scenarioMeta(nextSc);
    mObj["scenario"] = String(meta.name);
    mObj["statusLine"] = String(mascot->statusLine());
    mObj["frame"] = mascot->currentFrameIndex();
    mObj["fps"] = meta.fps;
    mObj["oneShot"] = mascot->isOneShot();
    mObj["sleeping"] = mascot->isSleeping();
    mObj["nextScenario"] = String(nextMeta.name);
    mObj["nextStatusLine"] = String(nextMeta.statusText);
    if (includeFrameHex) {
        char hexBuf[MASCOT_FRAME_BYTES * 2U + 1U] = {};
        if (encodeProgmemFrameHex(mascot->currentFrameBitmap(), hexBuf, sizeof(hexBuf))) {
            mObj["frameHex"] = String(hexBuf);
        }
    }
}

void appendScreenSnapshot(JsonObject obj, const DisplayScreenSnapshot& snap) {
    obj["screen"] = String(snap.screen);
    obj["title"] = String(snap.title);
    obj["rightTag"] = String(snap.rightTag);
    obj["selectedRow"] = snap.selectedRow;
    obj["feedback"] = String(snap.feedback);
    JsonArray lines = obj["lines"].to<JsonArray>();
    const size_t n = (snap.lineCount <= 8U) ? snap.lineCount : 8U;
    for (size_t i = 0; i < n; ++i) {
        lines.add(String(snap.lines[i]));
    }
}

void writeJsonEscapedBuf(char* buf, size_t cap, size_t& pos, const char* s) {
    auto pushCh = [&](char c) {
        if (pos + 1 < cap) {
            buf[pos++] = c;
        }
    };
    pushCh('"');
    if (s != nullptr) {
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p != '\0'; ++p) {
            const unsigned char ch = *p;
            if (ch == '"' || ch == '\\') {
                pushCh('\\');
                pushCh(static_cast<char>(ch));
            } else if (ch >= 0x20) {
                pushCh(static_cast<char>(ch));
            }
        }
    }
    pushCh('"');
}

void appendFmtBuf(char* buf, size_t cap, size_t& pos, const char* fmt, ...) {
    if (pos >= cap) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    const int n = std::vsnprintf(buf + pos, cap - pos, fmt, ap);
    va_end(ap);
    if (n > 0) {
        const size_t avail = cap - 1 - pos;
        pos += (static_cast<size_t>(n) < avail) ? static_cast<size_t>(n) : avail;
    }
}

void appendScenarioMetaFields(char* buf,
                              size_t cap,
                              size_t& pos,
                              const MascotScenarioMeta& m,
                              bool includeOk) {
    appendFmtBuf(buf, cap, pos, "{");
    if (includeOk) {
        appendFmtBuf(buf, cap, pos, "\"ok\":true,");
    }
    appendFmtBuf(buf, cap, pos, "\"id\":%u,\"name\":", static_cast<unsigned>(m.id));
    writeJsonEscapedBuf(buf, cap, pos, m.name);
    appendFmtBuf(buf, cap, pos, ",\"statusText\":");
    writeJsonEscapedBuf(buf, cap, pos, m.statusText);
    appendFmtBuf(buf, cap, pos, ",\"fps\":%u,\"defaultOneShot\":%s,\"frames\":[",
                 static_cast<unsigned>(m.fps),
                 m.defaultOneShot ? "true" : "false");

    const uint8_t* const* frameTable = m.frames;
    for (uint8_t f = 0; f < m.frameCount; ++f) {
        if (f > 0) {
            appendFmtBuf(buf, cap, pos, ",");
        }
        const uint8_t* frameData =
            reinterpret_cast<const uint8_t*>(pgm_read_ptr(&frameTable[f]));
        if (pos + 1 < cap) buf[pos++] = '"';
        if (encodeProgmemFrameHex(frameData, buf + pos, (pos < cap) ? (cap - pos) : 0U)) {
            pos += MASCOT_FRAME_BYTES * 2U;
        }
        if (pos + 1 < cap) buf[pos++] = '"';
    }
    appendFmtBuf(buf, cap, pos, "]}");
}

bool buildMascotScenarioJsonInPsram(const MascotScenarioMeta& m, char*& outBuf, size_t& outLen) {
    const size_t cap =
        512U + static_cast<size_t>(m.frameCount) * (MASCOT_FRAME_BYTES * 2U + 4U);
    char* buf = static_cast<char*>(PsramAllocator::alloc(cap, true));
    if (buf == nullptr) {
        return false;
    }
    size_t pos = 0;
    appendScenarioMetaFields(buf, cap, pos, m, true);
    buf[pos] = '\0';
    outBuf = buf;
    outLen = pos;
    return true;
}

bool buildMascotAtlasJsonInPsram(char*& outBuf, size_t& outLen) {
    const size_t scCount = MascotAnimator::scenarioCount();
    size_t totalFrames = 0;
    for (size_t i = 0; i < scCount; ++i) {
        totalFrames += MascotAnimator::scenarioMeta(i).frameCount;
    }
    const size_t cap =
        256U + scCount * 256U + totalFrames * (MASCOT_FRAME_BYTES * 2U + 4U);

    char* buf = static_cast<char*>(PsramAllocator::alloc(cap, true));
    if (buf == nullptr) {
        return false;
    }

    size_t pos = 0;
    appendFmtBuf(buf, cap, pos, "{\"width\":%u,\"height\":%u,\"scenarios\":[",
                 static_cast<unsigned>(MASCOT_WIDTH),
                 static_cast<unsigned>(MASCOT_HEIGHT));

    for (size_t i = 0; i < scCount; ++i) {
        if (i > 0) {
            appendFmtBuf(buf, cap, pos, ",");
        }
        appendScenarioMetaFields(buf, cap, pos, MascotAnimator::scenarioMeta(i), false);
    }
    appendFmtBuf(buf, cap, pos, "]}");
    buf[pos] = '\0';
    outBuf = buf;
    outLen = pos;
    return true;
}

void sendChunkedJson(AsyncWebServerRequest* request,
                     std::shared_ptr<char> owner,
                     const char* dataPtr,
                     size_t totalLen) {
    AsyncWebServerResponse* resp = request->beginChunkedResponse(
        "application/json; charset=utf-8",
        [owner, dataPtr, totalLen](uint8_t* buffer, size_t maxLen, size_t index) -> size_t {
            if (dataPtr == nullptr || index >= totalLen || maxLen == 0) {
                return 0;
            }
            const size_t rem = totalLen - index;
            const size_t n = (rem < maxLen) ? rem : maxLen;
            std::memcpy(buffer, dataPtr + index, n);
            return n;
        });
    if (resp == nullptr) {
        request->send(503, "application/json; charset=utf-8",
                      "{\"ok\":false,\"message\":\"Chunk response unavailable\"}");
        return;
    }
    resp->addHeader("Cache-Control", "public, max-age=3600");
    request->send(resp);
}

bool isSelfLockingCliCommand(const char* line) {
    if (line == nullptr) {
        return false;
    }
    while (*line != '\0' && std::isspace(static_cast<unsigned char>(*line))) {
        ++line;
    }
    char tok1[24] = {};
    size_t i = 0;
    while (*line != '\0' && !std::isspace(static_cast<unsigned char>(*line))) {
        if (i + 1 < sizeof(tok1)) {
            tok1[i++] = *line;
        }
        ++line;
    }
    tok1[i] = '\0';

    if (equalsIgnoreCase(tok1, "mod") || equalsIgnoreCase(tok1, "pin") ||
        equalsIgnoreCase(tok1, "save") || equalsIgnoreCase(tok1, "webui")) {
        return true;
    }
    if (equalsIgnoreCase(tok1, "mascot")) {
        while (*line != '\0' && std::isspace(static_cast<unsigned char>(*line))) {
            ++line;
        }
        char tok2[16] = {};
        size_t j = 0;
        while (*line != '\0' && !std::isspace(static_cast<unsigned char>(*line))) {
            if (j + 1 < sizeof(tok2)) {
                tok2[j++] = *line;
            }
            ++line;
        }
        tok2[j] = '\0';
        return equalsIgnoreCase(tok2, "play") || equalsIgnoreCase(tok2, "auto");
    }
    return false;
}
#endif

}  // namespace

struct WebUiServer::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    AsyncWebServer* server = nullptr;
    AsyncWebSocket* ws = nullptr;
    bool littleFsReady = false;
    bool apStartedByWebUi = false;
    bool apSuspendedForWifi = false;
    char* atlasBuf = nullptr;
    size_t atlasLen = 0;
#else
    uint8_t unused = 0;
#endif
};

WebUiServer::WebUiServer() = default;

WebUiServer::~WebUiServer() {
    shutdown();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr && _impl->atlasBuf != nullptr) {
        PsramAllocator::free(_impl->atlasBuf);
        _impl->atlasBuf = nullptr;
        _impl->atlasLen = 0;
    }
#endif
    delete _impl;
    _impl = nullptr;
}

void WebUiServer::init(ModuleRegistry& registry,
                       ConfigManager& config,
                       WebUiLifecycle& lifecycle,
                       MascotAnimator& mascot,
                       const UiModuleControl* controls,
                       size_t controlCount,
                       uint16_t port) {
    _registry = &registry;
    _config = &config;
    _lifecycle = &lifecycle;
    _mascot = &mascot;
    _port = (port == 0) ? DEFAULT_PORT : port;
    setControls(controls, controlCount);
    if (_impl == nullptr) {
        _impl = new Impl();
    }
    _initialized = true;
}

void WebUiServer::setControls(const UiModuleControl* controls, size_t controlCount) {
    _controlCount = 0;
    if (controls == nullptr) {
        return;
    }
    const size_t limit = (controlCount < MAX_CONTROLS) ? controlCount : MAX_CONTROLS;
    for (size_t i = 0; i < limit; ++i) {
        if (controls[i].module != nullptr) {
            _controls[_controlCount++] = controls[i];
        }
    }
}

void WebUiServer::setTelemetry(const SystemTelemetry& telemetry) {
    _telemetry = telemetry;
}

void WebUiServer::setStateMutex(void* mutexHandle) {
    _stateMutex = mutexHandle;
}

void WebUiServer::setBusManager(BusManager* bus) {
    _bus = bus;
}

void WebUiServer::setStorageDriver(StorageDriver* storage) {
    _storage = storage;
}

void WebUiServer::setDisplayMenu(DisplayMenu* menu) {
    _displayMenu = menu;
}

void WebUiServer::setSerialCli(SerialCli* cli) {
    _serialCli = cli;
}

void WebUiServer::setWifiModule(WifiModule* wifi) {
    _wifiMod = wifi;
}

void WebUiServer::onWifiCoexSuspend(bool suspendSoftAp) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        return;
    }
    if (suspendSoftAp) {
        if (!_impl->apSuspendedForWifi) {
            _impl->apSuspendedForWifi = true;
            WiFi.softAPdisconnect(true);
            WiFi.mode(WIFI_MODE_STA);
        }
    } else if (_impl->apSuspendedForWifi) {
        _impl->apSuspendedForWifi = false;
        if (_running) {
            WiFi.mode(WiFi.status() == WL_CONNECTED ? WIFI_AP_STA : WIFI_AP);
            if (WiFi.softAP("BOBO-S3", "bobo1234")) {
                _impl->apStartedByWebUi = true;
            }
            const IPAddress ip = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP() : WiFi.softAPIP();
            std::snprintf(_ipStr, sizeof(_ipStr), "%s", ip.toString().c_str());
        }
    }
#else
    (void)suspendSoftAp;
#endif
}

void WebUiServer::scheduleReboot(uint32_t delayMs) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    _rebootAtMs = millis() + delayMs;
#else
    _rebootAtMs = delayMs;
#endif
    _rebootPending = true;
}

bool WebUiServer::lockState() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_stateMutex != nullptr) {
        return xSemaphoreTake(static_cast<SemaphoreHandle_t>(_stateMutex),
                              pdMS_TO_TICKS(150)) == pdTRUE;
    }
#endif
    return true;
}

void WebUiServer::unlockState() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_stateMutex != nullptr) {
        xSemaphoreGive(static_cast<SemaphoreHandle_t>(_stateMutex));
    }
#endif
}

const UiModuleControl* WebUiServer::findControl(const char* id) const {
    if (id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (size_t i = 0; i < _controlCount; ++i) {
        if (_controls[i].module != nullptr && _controls[i].module->id() != nullptr &&
            std::strcmp(_controls[i].module->id(), id) == 0) {
            return &_controls[i];
        }
    }
    return nullptr;
}

void WebUiServer::noteHttpActivity() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    _lastHttpActivityMs = millis();
#endif
    _hasHttpActivity = true;
}

uint32_t WebUiServer::computeActiveClients(uint32_t nowMs) const {
    uint32_t wsClients = 0;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr && _impl->ws != nullptr) {
        wsClients = static_cast<uint32_t>(_impl->ws->count());
    }
#endif
    uint32_t httpClients = 0;
    if (_hasHttpActivity) {
        const uint32_t sinceHttp = static_cast<uint32_t>(nowMs - _lastHttpActivityMs);
        if (sinceHttp < HTTP_SESSION_WINDOW_MS) {
            httpClients = 1;
        }
    }
    return wsClients + httpClients;
}

void WebUiServer::tick(uint32_t nowMs) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_rebootPending && static_cast<int32_t>(nowMs - _rebootAtMs) >= 0) {
        _rebootPending = false;
        ESP.restart();
        return;
    }
#endif

    if (!_initialized || _lifecycle == nullptr) {
        return;
    }

    const bool wifiExclusiveSta = (_wifiMod != nullptr) && _wifiMod->needsExclusiveSta();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (wifiExclusiveSta) {
        noteHttpActivity();
    } else if (_running && _impl != nullptr && _impl->apSuspendedForWifi) {
        onWifiCoexSuspend(false);
    }
    if (_running && !_impl->apSuspendedForWifi) {
        const IPAddress curIp = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP() : WiFi.softAPIP();
        if (curIp[0] != 0) {
            std::snprintf(_ipStr, sizeof(_ipStr), "%s", curIp.toString().c_str());
        }
    }
#endif

    bool shouldBeActive = false;
    if (lockState()) {
        if (_running) {
            const uint32_t clients = computeActiveClients(nowMs);
            _lastClientCount = clients;
            _lifecycle->onClientCountChanged(clients);
        }
        _lifecycle->tick(nowMs);
        shouldBeActive = _lifecycle->isActive();
        unlockState();
    }

    if (shouldBeActive && !_running && !wifiExclusiveSta) {
        if (!startServer(nowMs)) {
            if (lockState()) {
                _lifecycle->requestDisable();
                unlockState();
            }
        }
    } else if (!shouldBeActive && _running) {
        stopServer();
    } else if (_running && !wifiExclusiveSta) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
        if (_impl != nullptr && _impl->ws != nullptr) {
            _impl->ws->cleanupClients();
        }
#endif
        broadcastStatusIfReady(nowMs);
    }
}

void WebUiServer::shutdown() {
    stopServer();
}

bool WebUiServer::startServer(uint32_t nowMs) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        _impl = new Impl();
    }
    if (_running) {
        return true;
    }

    if (!_impl->littleFsReady) {
        _impl->littleFsReady = LittleFS.begin(false, "/littlefs", 10,
                                              SentinelConfig::CONFIG_FS_PARTITION);
    }

    const wifi_mode_t curMode = WiFi.getMode();
    if (curMode == WIFI_MODE_NULL || curMode == WIFI_MODE_STA) {
        WiFi.mode(curMode == WIFI_MODE_STA ? WIFI_AP_STA : WIFI_AP);
        if (WiFi.softAP("BOBO-S3", "bobo1234")) {
            _impl->apStartedByWebUi = true;
        }
    } else {
        _impl->apStartedByWebUi = false;
    }

    const IPAddress ip = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP() : WiFi.softAPIP();
    std::snprintf(_ipStr, sizeof(_ipStr), "%s", ip.toString().c_str());

    _impl->server = new AsyncWebServer(_port);
    if (_impl->server == nullptr) {
        return false;
    }
    _impl->ws = new AsyncWebSocket("/ws");
    if (_impl->ws == nullptr) {
        delete _impl->server;
        _impl->server = nullptr;
        return false;
    }

    _impl->ws->onEvent([this](AsyncWebSocket* server,
                              AsyncWebSocketClient* client,
                              AwsEventType type,
                              void* arg,
                              uint8_t* data,
                              size_t len) {
        (void)server;
        (void)client;
        (void)arg;
        (void)data;
        (void)len;
        if (type == WS_EVT_CONNECT || type == WS_EVT_DATA || type == WS_EVT_PONG) {
            noteHttpActivity();
        }
    });
    _impl->server->addHandler(_impl->ws);

    auto serveIndex = [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        if (_impl != nullptr && _impl->littleFsReady && LittleFS.exists("/webui/index.html")) {
            request->send(LittleFS, "/webui/index.html", "text/html");
            return;
        }
        request->send(200, "text/html; charset=utf-8",
                      reinterpret_cast<const uint8_t*>(kFallbackIndexHtml),
                      strlen_P(kFallbackIndexHtml));
    };
    _impl->server->on("/", HTTP_GET, serveIndex);
    _impl->server->on("/index.html", HTTP_GET, serveIndex);
    _impl->server->on("/webui/index.html", HTTP_GET, serveIndex);

    _impl->server->on("/api/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        doc["ok"] = true;
        doc["name"] = SENTINEL_FW_NAME;
        doc["version"] = SENTINEL_FW_VERSION;
        doc["hardware"] = SENTINEL_HW_TARGET;
        doc["uptimeMs"] = millis();
        doc["ip"] = _ipStr;
        doc["chipModel"] = ESP.getChipModel();
        doc["cpuMhz"] = ESP.getCpuFreqMHz();
        doc["flashMb"] = ESP.getFlashChipSize() / (1024UL * 1024UL);
        doc["psramFreeKb"] = ESP.getFreePsram() / 1024UL;
        doc["psramTotalKb"] = ESP.getPsramSize() / 1024UL;
        doc["heapFreeKb"] = ESP.getFreeHeap() / 1024UL;
        doc["batteryMv"] = 0;
        doc["batteryPct"] = 0;
        doc["lowBattery"] = false;

        if (lockState()) {
            doc["sleepTimeoutSec"] = (_config != nullptr)
                                         ? _config->sleepTimeoutSec()
                                         : _telemetry.sleepTimeoutSec;
            doc["sleeping"] = (_mascot != nullptr) ? _mascot->isSleeping() : _telemetry.sleeping;
            doc["sleepRemainingSec"] = (_displayMenu != nullptr)
                                           ? _displayMenu->sleepRemainingSec()
                                           : _telemetry.sleepRemainingSec;
            doc["displayBrightness"] = (_config != nullptr)
                                           ? _config->displayBrightness()
                                           : SentinelConfig::DEFAULT_DISPLAY_BRIGHTNESS;
            doc["rgbLedEnabled"] = (_config != nullptr)
                                       ? _config->rgbLedEnabled()
                                       : SentinelConfig::DEFAULT_RGB_LED_ENABLED;
            doc["webUiActive"] = (_lifecycle != nullptr) && _lifecycle->isActive();
            doc["displayConnected"] = (_lifecycle != nullptr) && _lifecycle->isDisplayConnected();
            doc["activeClients"] = (_lifecycle != nullptr) ? _lifecycle->activeClients() : 0;

            appendMascotJson(doc["mascot"].to<JsonObject>(), _mascot);

            if (_displayMenu != nullptr) {
                DisplayScreenSnapshot snap;
                _displayMenu->exportSnapshot(snap);
                appendScreenSnapshot(doc["screen"].to<JsonObject>(), snap);
            }

            if (_registry != nullptr) {
                IModule* vis[ModuleRegistry::MAX_MODULES] = {nullptr};
                doc["visibleModules"] = _registry->getVisibleModules(vis, ModuleRegistry::MAX_MODULES);
                doc["totalModules"] = _registry->count();
            }
            unlockState();
        }

        if (_bus != nullptr) {
            JsonObject bObj = doc["buses"].to<JsonObject>();
            bObj["spi2"] = _bus->isInitialized(BusId::SPI2_FSPI);
            bObj["spi3"] = _bus->isInitialized(BusId::SPI3_HSPI);
            bObj["i2c0"] = _bus->isInitialized(BusId::I2C0_WIRE);
        }
        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on("/api/screen", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        doc["ok"] = true;
        if (lockState()) {
            appendMascotJson(doc["mascot"].to<JsonObject>(), _mascot, true);
            if (_displayMenu != nullptr) {
                DisplayScreenSnapshot snap;
                _displayMenu->exportSnapshot(snap);
                appendScreenSnapshot(doc["screen"].to<JsonObject>(), snap);
            }
            unlockState();
        }
        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on(
        "/api/nav", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            const char* evStr = hasBody ? (body["event"] | "") : "";
            NavEvent ev = NavEvent::NONE;
            JsonDocument resp;

            if (_displayMenu == nullptr) {
                resp["ok"] = false;
                resp["message"] = "DisplayMenu unavailable";
                sendJsonDoc(request, 503, resp);
                return;
            }
            if (!parseNavEvent(evStr, ev)) {
                resp["ok"] = false;
                resp["message"] = "Invalid nav event";
                sendJsonDoc(request, 400, resp);
                return;
            }
            if (!_displayMenu->injectEvent(ev)) {
                resp["ok"] = false;
                resp["message"] = "State busy";
                sendJsonDoc(request, 503, resp);
                return;
            }

            resp["ok"] = true;
            resp["event"] = String(evStr);
            if (lockState()) {
                DisplayScreenSnapshot snap;
                _displayMenu->exportSnapshot(snap);
                appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot, true);
                resp["webUiActive"] = (_lifecycle != nullptr) && _lifecycle->isActive();
                resp["sleeping"] = (_mascot != nullptr) && _mascot->isSleeping();
                resp["sleepTimeoutSec"] = (_config != nullptr) ? _config->sleepTimeoutSec() : 30;
                resp["sleepRemainingSec"] = _displayMenu->sleepRemainingSec();
                unlockState();
            }
            sendJsonDoc(request, 200, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on("/api/modules", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        doc["ok"] = true;
        JsonArray arr = doc["modules"].to<JsonArray>();
        if (_registry != nullptr && lockState()) {
            IModule* mods[ModuleRegistry::MAX_MODULES] = {nullptr};
            const size_t n = _registry->getAllModules(mods, ModuleRegistry::MAX_MODULES);
            for (size_t i = 0; i < n; ++i) {
                IModule* m = mods[i];
                const ModuleStatus st = m->status();
                const UiModuleControl* ctrl = findControl(m->id());
                JsonObject obj = arr.add<JsonObject>();
                obj["id"] = String(m->id());
                obj["name"] = String(m->name());
                obj["enabled"] = m->isEnabled();
                obj["connected"] = m->isConnected();
                obj["busy"] = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
                obj["summary"] = String(st.summary);
                JsonArray acts = obj["actions"].to<JsonArray>();
                if (ctrl != nullptr && ctrl->actionCount != nullptr && ctrl->actionLabel != nullptr) {
                    const size_t ac = ctrl->actionCount(ctrl->ctx);
                    for (size_t j = 0; j < ac; ++j) {
                        const char* lbl = ctrl->actionLabel(ctrl->ctx, j);
                        acts.add(String(lbl != nullptr ? lbl : "Action"));
                    }
                }
            }
            unlockState();
        }
        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on(
        "/api/module/toggle", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            const char* id = hasBody ? (body["id"] | "") : "";
            bool hasEnabled = hasBody && !body["enabled"].isNull();
            bool enabledVal = hasBody ? (body["enabled"] | false) : false;

            String idParam;
            if (id[0] == '\0' && request->hasParam("id", true)) {
                idParam = request->getParam("id", true)->value();
                id = idParam.c_str();
            } else if (id[0] == '\0' && request->hasParam("id", false)) {
                idParam = request->getParam("id", false)->value();
                id = idParam.c_str();
            }
            if (!hasEnabled && (request->hasParam("enabled", true) || request->hasParam("enabled", false))) {
                const String val = request->hasParam("enabled", true)
                                       ? request->getParam("enabled", true)->value()
                                       : request->getParam("enabled", false)->value();
                enabledVal = (val == "1" || val == "true");
                hasEnabled = true;
            }

            JsonDocument resp;
            if (_registry == nullptr || _config == nullptr || id[0] == '\0' || !hasEnabled) {
                resp["ok"] = false;
                resp["message"] = "Missing module id or enabled flag";
                sendJsonDoc(request, 400, resp);
                return;
            }

            if (lockState()) {
                const bool cfgOk = _config->setModuleEnabled(id, enabledVal);
                const bool regOk = _registry->setModuleEnabled(id, enabledVal);
                IModule* mod = _registry->findModule(id);
                if (enabledVal && mod != nullptr && mod->status().state == ModuleState::UNINITIALIZED) {
                    mod->init();
                }
                if (!enabledVal && _mascot != nullptr) {
                    _mascot->triggerFromModule(id, false);
                }
                const bool saved = _config->save();
                if (_displayMenu != nullptr) {
                    _displayMenu->forceRedraw();
                    DisplayScreenSnapshot snap;
                    _displayMenu->exportSnapshot(snap);
                    appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                }
                appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                resp["ok"] = cfgOk || regOk;
                resp["id"] = String(id);
                resp["enabled"] = enabledVal;
                resp["saved"] = saved;
                if (mod != nullptr) {
                    resp["connected"] = mod->isConnected();
                    resp["summary"] = String(mod->status().summary);
                }
                unlockState();
                sendJsonDoc(request, (cfgOk || regOk) ? 200 : 404, resp);
                return;
            }
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on(
        "/api/module/action", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            const char* id = hasBody ? (body["id"] | "") : "";
            const char* cmd = hasBody ? (body["cmd"] | "") : "";
            const bool hasIndex = hasBody && !body["index"].isNull();
            const size_t idx = hasIndex ? static_cast<size_t>(body["index"] | 0) : 0;

            JsonDocument resp;
            IModule* mod = (_registry != nullptr) ? _registry->findModule(id) : nullptr;
            const UiModuleControl* ctrl = findControl(id);
            if (mod == nullptr || ctrl == nullptr) {
                resp["ok"] = false;
                resp["message"] = "Unknown module";
                sendJsonDoc(request, 404, resp);
                return;
            }
            if (!mod->isEnabled() || !mod->isConnected()) {
                resp["ok"] = false;
                resp["message"] = "Module disabled or hardware absent";
                sendJsonDoc(request, 409, resp);
                return;
            }

            char msg[192] = {};
            bool ok = false;
            if (lockState()) {
                if (cmd[0] != '\0' && ctrl->executeCommand != nullptr) {
                    ok = ctrl->executeCommand(ctrl->ctx, cmd, msg, sizeof(msg));
                } else if (hasIndex && ctrl->triggerAction != nullptr) {
                    ok = ctrl->triggerAction(ctrl->ctx, idx, msg, sizeof(msg));
                }
                if (_displayMenu != nullptr) {
                    _displayMenu->forceRedraw();
                    DisplayScreenSnapshot snap;
                    _displayMenu->exportSnapshot(snap);
                    appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                }
                appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                resp["ok"] = ok;
                resp["id"] = String(id);
                resp["message"] = String(msg);
                resp["busy"] = (ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
                resp["summary"] = String(mod->status().summary);
                unlockState();
                sendJsonDoc(request, ok ? 200 : 400, resp);
                return;
            }
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on("/api/pins", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        doc["ok"] = true;
        JsonArray arr = doc["pins"].to<JsonArray>();
        if (_config != nullptr && lockState()) {
            for (const auto& meta : kPinMetaTable) {
                int8_t gpio = -1;
                _config->getSinglePin(meta.signal, gpio);
                JsonObject obj = arr.add<JsonObject>();
                obj["signal"] = meta.signal;
                obj["role"] = meta.role;
                obj["gpio"] = gpio;
            }
            unlockState();
        }
        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on(
        "/api/pins", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            JsonDocument resp;
            if (!hasBody || _config == nullptr) {
                resp["ok"] = false;
                resp["message"] = "Expected JSON payload";
                sendJsonDoc(request, 400, resp);
                return;
            }

            if (lockState()) {
                if (body["reset"] | false) {
                    _config->resetToDefaults();
                    const bool saved = _config->save();
                    unlockState();
                    resp["ok"] = true;
                    resp["saved"] = saved;
                    resp["message"] = "Pinout reset to safe N16R8 defaults (reboot to apply).";
                    sendJsonDoc(request, 200, resp);
                    return;
                }

                const char* signal = body["signal"] | "";
                if (signal[0] == '\0' || body["gpio"].isNull()) {
                    unlockState();
                    resp["ok"] = false;
                    resp["message"] = "Missing signal or gpio";
                    sendJsonDoc(request, 400, resp);
                    return;
                }

                const int gpioVal = body["gpio"] | -99;
                if (gpioVal < -128 || gpioVal > 127) {
                    unlockState();
                    resp["ok"] = false;
                    resp["message"] = "GPIO value out of int8 range";
                    sendJsonDoc(request, 400, resp);
                    return;
                }

                const PinValidationResult res =
                    _config->setSinglePin(signal, static_cast<int8_t>(gpioVal));
                if (!res.valid) {
                    unlockState();
                    resp["ok"] = false;
                    resp["code"] = static_cast<unsigned>(res.code);
                    resp["offendingPin"] = res.offendingPin;
                    resp["message"] = res.message;
                    sendJsonDoc(request, 400, resp);
                    return;
                }

                const bool saved = _config->save();
                unlockState();
                resp["ok"] = true;
                resp["saved"] = saved;
                resp["signal"] = String(signal);
                resp["gpio"] = gpioVal;
                resp["message"] = "Pin updated and saved (reboot to apply).";
                sendJsonDoc(request, 200, resp);
                return;
            }
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on("/api/mascot", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        doc["ok"] = true;
        if (_mascot != nullptr && lockState()) {
            appendMascotJson(doc["current"].to<JsonObject>(), _mascot);
            unlockState();
        }
        JsonArray arr = doc["scenarios"].to<JsonArray>();
        for (size_t i = 0; i < MascotAnimator::scenarioCount(); ++i) {
            const MascotScenarioMeta& m = MascotAnimator::scenarioMeta(i);
            JsonObject obj = arr.add<JsonObject>();
            obj["id"] = static_cast<unsigned>(m.id);
            obj["name"] = String(m.name);
            obj["statusText"] = String(m.statusText);
            obj["frames"] = m.frameCount;
            obj["fps"] = m.fps;
            obj["defaultOneShot"] = m.defaultOneShot;
        }
        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on("/api/mascot/scenario", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        String nameArg;
        if (request->hasParam("name")) {
            nameArg = request->getParam("name")->value();
        } else {
            nameArg = "IDLE_CHILL";
        }
        const MascotScenarioMeta* meta = MascotAnimator::findScenario(nameArg.c_str());
        if (meta == nullptr) {
            request->send(404, "application/json; charset=utf-8",
                          "{\"ok\":false,\"message\":\"Unknown BOBO scenario\"}");
            return;
        }
        char* jsonBuf = nullptr;
        size_t jsonLen = 0;
        if (!buildMascotScenarioJsonInPsram(*meta, jsonBuf, jsonLen) || jsonBuf == nullptr) {
            request->send(503, "application/json; charset=utf-8",
                          "{\"ok\":false,\"message\":\"Scenario buffer allocation failed\"}");
            return;
        }
        std::shared_ptr<char> owner(jsonBuf, [](char* p) { PsramAllocator::free(p); });
        sendChunkedJson(request, owner, owner.get(), jsonLen);
    });

    _impl->server->on("/api/mascot/atlas", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        if (_impl->atlasBuf == nullptr || _impl->atlasLen == 0) {
            if (!buildMascotAtlasJsonInPsram(_impl->atlasBuf, _impl->atlasLen)) {
                request->send(503, "application/json; charset=utf-8",
                              "{\"ok\":false,\"message\":\"Atlas PSRAM allocation failed\"}");
                return;
            }
        }
        sendChunkedJson(request, std::shared_ptr<char>(), _impl->atlasBuf, _impl->atlasLen);
    });

    _impl->server->on(
        "/api/mascot/play", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            JsonDocument resp;
            if (_mascot == nullptr) {
                resp["ok"] = false;
                resp["message"] = "Mascot unavailable";
                sendJsonDoc(request, 503, resp);
                return;
            }
            if (lockState()) {
                if (hasBody && (body["auto"] | false)) {
                    const bool webActive = (_lifecycle != nullptr) && _lifecycle->isActive();
                    if (_displayMenu != nullptr) {
                        _displayMenu->showHome();
                        _displayMenu->resetIdleTimer(millis());
                    }
                    _mascot->setMenuPreview(false);
                    _mascot->setSleeping(false);
                    _mascot->setSystemState(false, webActive);
                    resp["ok"] = true;
                    resp["sleeping"] = _mascot->isSleeping();
                    resp["sleepTimeoutSec"] = (_config != nullptr) ? _config->sleepTimeoutSec() : 30;
                    resp["sleepRemainingSec"] = (_displayMenu != nullptr) ? _displayMenu->sleepRemainingSec() : 0;
                    appendMascotJson(resp.as<JsonObject>(), _mascot);
                    appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                    if (_displayMenu != nullptr) {
                        DisplayScreenSnapshot snap;
                        _displayMenu->exportSnapshot(snap);
                        appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                    }
                    unlockState();
                    sendJsonDoc(request, 200, resp);
                    return;
                }
                const char* name = hasBody ? (body["name"] | "") : "";
                MascotScenario sc = MascotScenario::IDLE_CHILL;
                if (!MascotAnimator::findScenario(name, sc)) {
                    unlockState();
                    resp["ok"] = false;
                    resp["message"] = "Unknown BOBO scenario";
                    sendJsonDoc(request, 404, resp);
                    return;
                }
                if (_displayMenu != nullptr) {
                    _displayMenu->showHome();
                    if (sc != MascotScenario::SLEEP) {
                        _displayMenu->resetIdleTimer(millis());
                    }
                }
                _mascot->setMenuPreview(false);
                _mascot->setSleeping(sc == MascotScenario::SLEEP);
                _mascot->setScenario(sc);
                if (_displayMenu != nullptr) {
                    _displayMenu->forceRedraw();
                }
                resp["ok"] = true;
                resp["sleeping"] = _mascot->isSleeping();
                resp["sleepTimeoutSec"] = (_config != nullptr) ? _config->sleepTimeoutSec() : 30;
                resp["sleepRemainingSec"] = (_displayMenu != nullptr) ? _displayMenu->sleepRemainingSec() : 0;
                appendMascotJson(resp.as<JsonObject>(), _mascot);
                appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                if (_displayMenu != nullptr) {
                    DisplayScreenSnapshot snap;
                    _displayMenu->exportSnapshot(snap);
                    appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                }
                unlockState();
                sendJsonDoc(request, 200, resp);
                return;
            }
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on(
        "/api/settings/sleep", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            JsonDocument resp;
            if (!hasBody || _config == nullptr) {
                resp["ok"] = false;
                resp["message"] = "Expected JSON payload";
                sendJsonDoc(request, 400, resp);
                return;
            }

            if (lockState()) {
                const char* action = body["action"] | "";
                if (equalsIgnoreCase(action, "sleep")) {
                    if (_displayMenu != nullptr) {
                        _displayMenu->showHome();
                    }
                    if (_mascot != nullptr) {
                        _mascot->setMenuPreview(false);
                        _mascot->setSleeping(true);
                    }
                    if (_displayMenu != nullptr) {
                        _displayMenu->forceRedraw();
                    }
                    resp["ok"] = true;
                    resp["sleeping"] = (_mascot != nullptr) && _mascot->isSleeping();
                    resp["sleepTimeoutSec"] = _config->sleepTimeoutSec();
                    resp["sleepRemainingSec"] = (_displayMenu != nullptr) ? _displayMenu->sleepRemainingSec() : 0;
                    resp["message"] = "BOBO is now sleeping";
                    appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                    if (_displayMenu != nullptr) {
                        DisplayScreenSnapshot snap;
                        _displayMenu->exportSnapshot(snap);
                        appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                    }
                    unlockState();
                    sendJsonDoc(request, 200, resp);
                    return;
                }
                if (equalsIgnoreCase(action, "wake")) {
                    if (_displayMenu != nullptr) {
                        _displayMenu->showHome();
                        _displayMenu->resetIdleTimer(millis());
                    } else if (_mascot != nullptr) {
                        _mascot->setSleeping(false);
                    }
                    resp["ok"] = true;
                    resp["sleeping"] = (_mascot != nullptr) && _mascot->isSleeping();
                    resp["sleepTimeoutSec"] = _config->sleepTimeoutSec();
                    resp["sleepRemainingSec"] = (_displayMenu != nullptr) ? _displayMenu->sleepRemainingSec() : 0;
                    resp["message"] = "BOBO awakened";
                    appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                    if (_displayMenu != nullptr) {
                        DisplayScreenSnapshot snap;
                        _displayMenu->exportSnapshot(snap);
                        appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                    }
                    unlockState();
                    sendJsonDoc(request, 200, resp);
                    return;
                }

                if (body["sleepTimeoutSec"].isNull()) {
                    unlockState();
                    resp["ok"] = false;
                    resp["message"] = "Missing sleepTimeoutSec or action";
                    sendJsonDoc(request, 400, resp);
                    return;
                }

                const int secInt = body["sleepTimeoutSec"] | -1;
                if (secInt < 0 || secInt > static_cast<int>(SentinelConfig::MAX_SLEEP_TIMEOUT_SEC)) {
                    unlockState();
                    resp["ok"] = false;
                    resp["message"] = "Timeout out of range (0..3600s)";
                    sendJsonDoc(request, 400, resp);
                    return;
                }

                const bool setOk = _config->setSleepTimeoutSec(static_cast<uint16_t>(secInt));
                const bool saved = setOk && _config->save();
                if (_displayMenu != nullptr) {
                    _displayMenu->resetIdleTimer(millis());
                }
                resp["ok"] = setOk;
                resp["saved"] = saved;
                resp["sleepTimeoutSec"] = _config->sleepTimeoutSec();
                resp["sleeping"] = (_mascot != nullptr) && _mascot->isSleeping();
                resp["sleepRemainingSec"] = (_displayMenu != nullptr) ? _displayMenu->sleepRemainingSec() : 0;
                resp["message"] = saved ? "Sleep timeout saved" : "Updated in RAM";
                appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                if (_displayMenu != nullptr) {
                    DisplayScreenSnapshot snap;
                    _displayMenu->exportSnapshot(snap);
                    appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                }
                unlockState();
                sendJsonDoc(request, setOk ? 200 : 400, resp);
                return;
            }
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on("/api/fs/info", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        if (_storage == nullptr) {
            doc["ok"] = false;
            doc["message"] = "StorageDriver unavailable";
            sendJsonDoc(request, 503, doc);
            return;
        }
        if (request->hasParam("probe") && request->getParam("probe")->value() == "1") {
            _storage->probeSd();
        }
        doc["ok"] = true;

        JsonObject lfs = doc["littlefs"].to<JsonObject>();
        const bool lfsOk = _storage->isLittleFsMounted();
        lfs["mounted"] = lfsOk;
        lfs["totalBytes"] = lfsOk ? _storage->totalBytes(StorageTarget::LITTLEFS) : 0ULL;
        lfs["usedBytes"] = lfsOk ? _storage->usedBytes(StorageTarget::LITTLEFS) : 0ULL;
        lfs["freeBytes"] = lfsOk ? _storage->freeBytes(StorageTarget::LITTLEFS) : 0ULL;

        JsonObject sd = doc["sd"].to<JsonObject>();
        const bool sdOk = _storage->isSdMounted();
        sd["mounted"] = sdOk;
        sd["totalBytes"] = sdOk ? _storage->totalBytes(StorageTarget::SD) : 0ULL;
        sd["usedBytes"] = sdOk ? _storage->usedBytes(StorageTarget::SD) : 0ULL;
        sd["freeBytes"] = sdOk ? _storage->freeBytes(StorageTarget::SD) : 0ULL;

        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on("/api/fs/list", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        if (_storage == nullptr) {
            doc["ok"] = false;
            doc["message"] = "StorageDriver unavailable";
            sendJsonDoc(request, 503, doc);
            return;
        }

        const String fsParam = request->hasParam("fs") ? request->getParam("fs")->value() : String("littlefs");
        const String pathParam = request->hasParam("path") ? request->getParam("path")->value() : String("/");

        StorageTarget target = StorageTarget::LITTLEFS;
        char cleanPath[192] = {};
        if (!parseStorageTarget(fsParam.c_str(), target) ||
            !isSafeFsPath(pathParam.c_str(), cleanPath, sizeof(cleanPath), true)) {
            doc["ok"] = false;
            doc["message"] = "Invalid filesystem or path";
            sendJsonDoc(request, 400, doc);
            return;
        }
        if (!isStorageMounted(_storage, target)) {
            doc["ok"] = false;
            doc["message"] = "Filesystem not mounted";
            sendJsonDoc(request, 409, doc);
            return;
        }

        std::vector<StorageEntry> entries;
        if (!_storage->listDir(target, cleanPath, entries, 128)) {
            doc["ok"] = false;
            doc["message"] = "Directory not found";
            sendJsonDoc(request, 404, doc);
            return;
        }

        doc["ok"] = true;
        doc["fs"] = (target == StorageTarget::SD) ? "sd" : "littlefs";
        doc["path"] = cleanPath;
        JsonArray arr = doc["entries"].to<JsonArray>();
        for (const auto& item : entries) {
            const char* base = extractBasename(item.name);
            if (base[0] == '\0' || std::strcmp(base, ".") == 0 || std::strcmp(base, "..") == 0) {
                continue;
            }
            char full[256] = {};
            if (std::strcmp(cleanPath, "/") == 0) {
                std::snprintf(full, sizeof(full), "/%s", base);
            } else {
                std::snprintf(full, sizeof(full), "%s/%s", cleanPath, base);
            }
            JsonObject obj = arr.add<JsonObject>();
            obj["name"] = base;
            obj["path"] = full;
            obj["isDir"] = item.isDir;
            obj["size"] = item.size;
        }
        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on("/api/fs/read", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        if (_storage == nullptr) {
            doc["ok"] = false;
            doc["message"] = "StorageDriver unavailable";
            sendJsonDoc(request, 503, doc);
            return;
        }

        const String fsParam = request->hasParam("fs") ? request->getParam("fs")->value() : String("littlefs");
        const String pathParam = request->hasParam("path") ? request->getParam("path")->value() : String("");
        const bool download = request->hasParam("download") &&
                              (request->getParam("download")->value() == "1" ||
                               request->getParam("download")->value() == "true");

        StorageTarget target = StorageTarget::LITTLEFS;
        char cleanPath[192] = {};
        if (!parseStorageTarget(fsParam.c_str(), target) ||
            !isSafeFsPath(pathParam.c_str(), cleanPath, sizeof(cleanPath), false)) {
            doc["ok"] = false;
            doc["message"] = "Invalid filesystem or path";
            sendJsonDoc(request, 400, doc);
            return;
        }
        if (!isStorageMounted(_storage, target)) {
            doc["ok"] = false;
            doc["message"] = "Filesystem not mounted";
            sendJsonDoc(request, 409, doc);
            return;
        }

        if (download) {
            if (target == StorageTarget::LITTLEFS) {
                fs::File f = LittleFS.open(cleanPath, FILE_READ);
                if (!f || f.isDirectory()) {
                    if (f) {
                        f.close();
                    }
                    doc["ok"] = false;
                    doc["message"] = "File not found";
                    sendJsonDoc(request, 404, doc);
                    return;
                }
                request->send(f, String(cleanPath), "application/octet-stream", true);
                return;
            }

            if (!_storage->exists(StorageTarget::SD, cleanPath)) {
                doc["ok"] = false;
                doc["message"] = "File not found";
                sendJsonDoc(request, 404, doc);
                return;
            }
            auto state = std::make_shared<SdDownloadState>();
            state->storage = _storage;
            std::snprintf(state->path, sizeof(state->path), "%s", cleanPath);
            AsyncWebServerResponse* resp = request->beginChunkedResponse(
                "application/octet-stream",
                [state](uint8_t* buffer, size_t maxLen, size_t index) -> size_t {
                    (void)index;
                    if (state->eof || state->storage == nullptr || maxLen == 0) {
                        return 0;
                    }
                    size_t got = 0;
                    bool chunkEof = true;
                    if (!state->storage->readFileChunk(StorageTarget::SD, state->path, state->offset,
                                                       buffer, maxLen, &got, &chunkEof)) {
                        state->eof = true;
                        return 0;
                    }
                    state->offset += got;
                    state->eof = chunkEof || (got == 0);
                    return got;
                });
            if (resp == nullptr) {
                doc["ok"] = false;
                doc["message"] = "Allocation failed";
                sendJsonDoc(request, 503, doc);
                return;
            }
            const char* base = extractBasename(cleanPath);
            char disp[128] = {};
            std::snprintf(disp, sizeof(disp), "attachment; filename=\"%s\"",
                          (base != nullptr && base[0] != '\0') ? base : "download.bin");
            resp->addHeader("Content-Disposition", disp);
            request->send(resp);
            return;
        }

        std::string content;
        if (!_storage->readTextFile(target, cleanPath, content, MAX_FS_READ_BYTES + 1U)) {
            doc["ok"] = false;
            doc["message"] = "File not found";
            sendJsonDoc(request, 404, doc);
            return;
        }
        const bool truncated = content.size() > MAX_FS_READ_BYTES;
        if (truncated) {
            content.resize(MAX_FS_READ_BYTES);
        }

        doc["ok"] = true;
        doc["fs"] = (target == StorageTarget::SD) ? "sd" : "littlefs";
        doc["path"] = cleanPath;
        doc["size"] = content.size();
        doc["truncated"] = truncated;
        doc["content"] = content.c_str();
        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on(
        "/api/fs/write", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            JsonDocument resp;
            if (_storage == nullptr) {
                resp["ok"] = false;
                resp["message"] = "StorageDriver unavailable";
                sendJsonDoc(request, 503, resp);
                return;
            }
            if (!parseRequestJsonBody(request, body)) {
                resp["ok"] = false;
                resp["message"] = "Invalid or oversized JSON payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* fsStr = body["fs"] | "littlefs";
            const char* rawPath = body["path"] | "";
            const char* content = body["content"] | "";

            StorageTarget target = StorageTarget::LITTLEFS;
            char cleanPath[192] = {};
            if (!parseStorageTarget(fsStr, target) ||
                !isSafeFsPath(rawPath, cleanPath, sizeof(cleanPath), false)) {
                resp["ok"] = false;
                resp["message"] = "Invalid filesystem or path";
                sendJsonDoc(request, 400, resp);
                return;
            }
            if (!isStorageMounted(_storage, target)) {
                resp["ok"] = false;
                resp["message"] = "Filesystem not mounted";
                sendJsonDoc(request, 409, resp);
                return;
            }

            ensureParentDirs(_storage, target, cleanPath);
            const bool ok = _storage->writeTextFile(target, cleanPath, content, false);
            resp["ok"] = ok;
            resp["fs"] = (target == StorageTarget::SD) ? "sd" : "littlefs";
            resp["path"] = cleanPath;
            resp["bytes"] = std::strlen(content);
            resp["message"] = ok ? "File saved" : "Write failed";
            sendJsonDoc(request, ok ? 200 : 500, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on(
        "/api/fs/mkdir", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            JsonDocument resp;
            if (_storage == nullptr) {
                resp["ok"] = false;
                resp["message"] = "StorageDriver unavailable";
                sendJsonDoc(request, 503, resp);
                return;
            }
            if (!parseRequestJsonBody(request, body)) {
                resp["ok"] = false;
                resp["message"] = "Expected JSON payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* fsStr = body["fs"] | "littlefs";
            const char* rawPath = body["path"] | "";

            StorageTarget target = StorageTarget::LITTLEFS;
            char cleanPath[192] = {};
            if (!parseStorageTarget(fsStr, target) ||
                !isSafeFsPath(rawPath, cleanPath, sizeof(cleanPath), false)) {
                resp["ok"] = false;
                resp["message"] = "Invalid filesystem or path";
                sendJsonDoc(request, 400, resp);
                return;
            }
            if (!isStorageMounted(_storage, target)) {
                resp["ok"] = false;
                resp["message"] = "Filesystem not mounted";
                sendJsonDoc(request, 409, resp);
                return;
            }

            ensureParentDirs(_storage, target, cleanPath);
            const bool ok = _storage->mkdir(target, cleanPath);
            resp["ok"] = ok;
            resp["path"] = cleanPath;
            resp["message"] = ok ? "Directory created" : "mkdir failed";
            sendJsonDoc(request, ok ? 200 : 500, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on(
        "/api/fs/delete", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            JsonDocument resp;
            if (_storage == nullptr) {
                resp["ok"] = false;
                resp["message"] = "StorageDriver unavailable";
                sendJsonDoc(request, 503, resp);
                return;
            }
            if (!parseRequestJsonBody(request, body)) {
                resp["ok"] = false;
                resp["message"] = "Expected JSON payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* fsStr = body["fs"] | "littlefs";
            const char* rawPath = body["path"] | "";

            StorageTarget target = StorageTarget::LITTLEFS;
            char cleanPath[192] = {};
            if (!parseStorageTarget(fsStr, target) ||
                !isSafeFsPath(rawPath, cleanPath, sizeof(cleanPath), false)) {
                resp["ok"] = false;
                resp["message"] = "Refused empty, root, or invalid path";
                sendJsonDoc(request, 400, resp);
                return;
            }
            if (!isStorageMounted(_storage, target)) {
                resp["ok"] = false;
                resp["message"] = "Filesystem not mounted";
                sendJsonDoc(request, 409, resp);
                return;
            }

            bool ok = _storage->remove(target, cleanPath);
            if (!ok && target == StorageTarget::LITTLEFS) {
                ok = LittleFS.rmdir(cleanPath);
            }
            resp["ok"] = ok;
            resp["path"] = cleanPath;
            resp["message"] = ok ? "Deleted" : "Delete failed (missing or non-empty directory)";
            sendJsonDoc(request, ok ? 200 : 404, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on(
        "/api/fs/upload", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            if (request->_tempFile) {
                request->_tempFile.close();
            }
            UploadState* st = static_cast<UploadState*>(request->_tempObject);
            JsonDocument resp;
            if (st == nullptr) {
                resp["ok"] = false;
                resp["message"] = "No file received";
                sendJsonDoc(request, 400, resp);
                return;
            }
            resp["ok"] = st->ok;
            resp["path"] = st->path;
            resp["bytes"] = st->bytes;
            resp["message"] = st->ok ? "Uploaded" : (st->error[0] ? st->error : "Upload failed");
            sendJsonDoc(request, st->ok ? 200 : 400, resp);
        },
        [this](AsyncWebServerRequest* request,
               const String& filename,
               size_t index,
               uint8_t* data,
               size_t len,
               bool final) {
            noteHttpActivity();
            if (index == 0) {
                if (request->_tempObject != nullptr) {
                    std::free(request->_tempObject);
                    request->_tempObject = nullptr;
                }
                UploadState* st = static_cast<UploadState*>(std::calloc(1, sizeof(UploadState)));
                request->_tempObject = st;
                if (st == nullptr) {
                    return;
                }
                if (_storage == nullptr) {
                    std::snprintf(st->error, sizeof(st->error), "Storage unavailable");
                    return;
                }

                const String fsParam = request->hasParam("fs", false)
                                           ? request->getParam("fs", false)->value()
                                           : (request->hasParam("fs", true)
                                                  ? request->getParam("fs", true)->value()
                                                  : String("littlefs"));
                const String dirParam = request->hasParam("path", false)
                                            ? request->getParam("path", false)->value()
                                            : (request->hasParam("path", true)
                                                   ? request->getParam("path", true)->value()
                                                   : String("/"));

                StorageTarget target = StorageTarget::LITTLEFS;
                char cleanDir[160] = {};
                if (!parseStorageTarget(fsParam.c_str(), target) ||
                    !isSafeFsPath(dirParam.c_str(), cleanDir, sizeof(cleanDir), true)) {
                    std::snprintf(st->error, sizeof(st->error), "Invalid target or directory");
                    return;
                }
                if (!isStorageMounted(_storage, target)) {
                    std::snprintf(st->error, sizeof(st->error), "Filesystem not mounted");
                    return;
                }

                const char* base = extractBasename(filename.c_str());
                if (base == nullptr || base[0] == '\0' || std::strcmp(base, ".") == 0 ||
                    std::strstr(base, "..") != nullptr) {
                    std::snprintf(st->error, sizeof(st->error), "Invalid filename");
                    return;
                }

                char combined[256] = {};
                if (std::strcmp(cleanDir, "/") == 0) {
                    std::snprintf(combined, sizeof(combined), "/%s", base);
                } else {
                    std::snprintf(combined, sizeof(combined), "%s/%s", cleanDir, base);
                }
                if (!isSafeFsPath(combined, st->path, sizeof(st->path), false)) {
                    std::snprintf(st->error, sizeof(st->error), "Path rejected");
                    return;
                }

                ensureParentDirs(_storage, target, st->path);
                if (target == StorageTarget::SD) {
                    st->targetSd = true;
                    if (_storage->writeFile(StorageTarget::SD, st->path, data, len, false)) {
                        st->ok = true;
                        st->bytes = len;
                    } else {
                        std::snprintf(st->error, sizeof(st->error), "SD write failed");
                    }
                    return;
                }

                request->_tempFile = LittleFS.open(st->path, FILE_WRITE);
                if (!request->_tempFile) {
                    std::snprintf(st->error, sizeof(st->error), "LittleFS open failed");
                    return;
                }
                st->ok = true;
            }

            UploadState* st = static_cast<UploadState*>(request->_tempObject);
            if (st == nullptr || !st->ok) {
                return;
            }
            if (st->targetSd) {
                if (index > 0 && len > 0) {
                    if (_storage->writeFile(StorageTarget::SD, st->path, data, len, true)) {
                        st->bytes += len;
                    } else {
                        st->ok = false;
                        std::snprintf(st->error, sizeof(st->error), "SD append failed");
                    }
                }
                return;
            }

            if (len > 0 && request->_tempFile) {
                const size_t written = request->_tempFile.write(data, len);
                if (written == len) {
                    st->bytes += written;
                } else {
                    st->ok = false;
                    std::snprintf(st->error, sizeof(st->error), "LittleFS write failed");
                }
            }
            if (final && request->_tempFile) {
                request->_tempFile.close();
            }
        });

    _impl->server->on(
        "/api/fs/run", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            JsonDocument resp;
            if (_storage == nullptr || _registry == nullptr) {
                resp["ok"] = false;
                resp["message"] = "Storage or registry unavailable";
                sendJsonDoc(request, 503, resp);
                return;
            }
            if (!parseRequestJsonBody(request, body)) {
                resp["ok"] = false;
                resp["message"] = "Expected JSON payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* fsStr = body["fs"] | "littlefs";
            const char* rawPath = body["path"] | "";

            StorageTarget target = StorageTarget::LITTLEFS;
            char cleanPath[192] = {};
            if (!parseStorageTarget(fsStr, target) ||
                !isSafeFsPath(rawPath, cleanPath, sizeof(cleanPath), false)) {
                resp["ok"] = false;
                resp["message"] = "Invalid filesystem or path";
                sendJsonDoc(request, 400, resp);
                return;
            }
            if (!isStorageMounted(_storage, target) || !_storage->exists(target, cleanPath)) {
                resp["ok"] = false;
                resp["message"] = "File not found";
                sendJsonDoc(request, 404, resp);
                return;
            }

            const bool isIr = endsWithIgnoreCase(cleanPath, ".ir");
            const bool isDucky = endsWithIgnoreCase(cleanPath, ".txt") ||
                                 endsWithIgnoreCase(cleanPath, ".ds");
            if (!isIr && !isDucky) {
                resp["ok"] = false;
                resp["message"] = "Unsupported script type (use .ir, .txt, or .ds)";
                sendJsonDoc(request, 400, resp);
                return;
            }

            const char* modId = isIr ? "ir" : "usbhid";
            IModule* mod = _registry->findModule(modId);
            const UiModuleControl* ctrl = findControl(modId);
            if (mod == nullptr || ctrl == nullptr || ctrl->executeCommand == nullptr) {
                resp["ok"] = false;
                resp["message"] = "Target module not registered";
                sendJsonDoc(request, 404, resp);
                return;
            }
            if (!mod->isEnabled() || !mod->isConnected()) {
                resp["ok"] = false;
                resp["message"] = "Target module disabled or hardware absent";
                sendJsonDoc(request, 409, resp);
                return;
            }

            char msg[192] = {};
            bool ok = false;
            if (isIr) {
                std::string cmd = std::string("load ") + cleanPath;
                if (lockState()) {
                    ok = ctrl->executeCommand(ctrl->ctx, cmd.c_str(), msg, sizeof(msg));
                    if (ok) {
                        char txMsg[192] = {};
                        const bool txOk = ctrl->executeCommand(ctrl->ctx, "tx", txMsg, sizeof(txMsg));
                        ok = txOk;
                        if (txMsg[0] != '\0') {
                            std::snprintf(msg, sizeof(msg), "%s", txMsg);
                        }
                    }
                    unlockState();
                } else {
                    resp["ok"] = false;
                    resp["message"] = "State busy";
                    sendJsonDoc(request, 503, resp);
                    return;
                }
            } else {
                std::string cmd;
                if (target == StorageTarget::LITTLEFS && _storage->isSdMounted() &&
                    _storage->exists(StorageTarget::SD, cleanPath)) {
                    std::string scriptText;
                    if (_storage->readTextFile(StorageTarget::LITTLEFS, cleanPath, scriptText, MAX_FS_READ_BYTES)) {
                        cmd = std::string("exec ") + scriptText;
                    }
                } else {
                    cmd = std::string("run ") + cleanPath;
                }
                if (cmd.empty()) {
                    resp["ok"] = false;
                    resp["message"] = "Failed to read script";
                    sendJsonDoc(request, 500, resp);
                    return;
                }
                if (lockState()) {
                    ok = ctrl->executeCommand(ctrl->ctx, cmd.c_str(), msg, sizeof(msg));
                    unlockState();
                } else {
                    resp["ok"] = false;
                    resp["message"] = "State busy";
                    sendJsonDoc(request, 503, resp);
                    return;
                }
            }

            resp["ok"] = ok;
            resp["module"] = modId;
            resp["path"] = cleanPath;
            resp["message"] = msg[0] ? msg : (ok ? "Executed" : "Execution failed");
            sendJsonDoc(request, ok ? 200 : 400, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on(
        "/api/cli", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            JsonDocument resp;
            if (_serialCli == nullptr) {
                resp["ok"] = false;
                resp["message"] = "SerialCli unavailable";
                sendJsonDoc(request, 503, resp);
                return;
            }
            if (!parseRequestJsonBody(request, body)) {
                resp["ok"] = false;
                resp["message"] = "Expected JSON payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* cmd = body["cmd"] | "";
            if (cmd[0] == '\0') {
                resp["ok"] = false;
                resp["message"] = "Missing command";
                sendJsonDoc(request, 400, resp);
                return;
            }

            std::unique_ptr<char[]> outBuf(new char[1536]());
            if (!outBuf) {
                resp["ok"] = false;
                resp["message"] = "Out of memory";
                sendJsonDoc(request, 503, resp);
                return;
            }

            bool ok = false;
            if (isSelfLockingCliCommand(cmd)) {
                ok = _serialCli->processCommand(cmd, outBuf.get(), 1536);
            } else if (lockState()) {
                ok = _serialCli->processCommand(cmd, outBuf.get(), 1536);
                unlockState();
            } else {
                resp["ok"] = false;
                resp["message"] = "State busy";
                sendJsonDoc(request, 503, resp);
                return;
            }

            resp["ok"] = ok;
            resp["cmd"] = cmd;
            resp["output"] = outBuf.get();
            sendJsonDoc(request, 200, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on("/api/wifi/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument resp;
        if (_wifiMod == nullptr) {
            resp["ok"] = false;
            resp["message"] = "Wi-Fi module unavailable";
            sendJsonDoc(request, 503, resp);
            return;
        }
        if (lockState()) {
            const WifiSnifferStats sn = _wifiMod->snifferStats();
            const WifiDeauthAlert da = _wifiMod->deauthAlert();
            const WifiWpsResult& wps = _wifiMod->wpsResult();
            const WifiWpsState wpsSt = _wifiMod->wpsState();
            const char* wpsLabel = "IDLE";
            switch (wpsSt) {
                case WifiWpsState::LISTENING_PBC: wpsLabel = "LISTENING"; break;
                case WifiWpsState::SUCCESS_WAIT_CHOICE: wpsLabel = "SUCCESS"; break;
                case WifiWpsState::FAILED: wpsLabel = "FAILED"; break;
                case WifiWpsState::TIMEOUT: wpsLabel = "TIMEOUT"; break;
                default: break;
            }
            char staIp[20] = {};
            _wifiMod->staIpStr(staIp, sizeof(staIp));

            resp["ok"] = true;
            resp["apCount"] = _wifiMod->apCount();
            resp["cleanestChannel"] = _wifiMod->cleanestChannel();
            resp["staConnected"] = _wifiMod->isStaConnected();
            resp["staIp"] = String(staIp);
            resp["scanning"] = (_wifiMod->status().state == ModuleState::ACTIVE);

            JsonObject snObj = resp["sniffer"].to<JsonObject>();
            snObj["ch"] = sn.currentChannel;
            snObj["total"] = sn.totalPackets;
            snObj["mgmt"] = sn.mgmtPackets;
            snObj["ctrl"] = sn.ctrlPackets;
            snObj["data"] = sn.dataPackets;
            snObj["beacons"] = sn.beaconPackets;
            snObj["probes"] = sn.probeReqPackets;
            snObj["deauth"] = sn.deauthPackets;
            snObj["eapol"] = sn.eapolPackets;
            snObj["pmkid"] = sn.pmkidCount;
            snObj["pcapBytes"] = sn.pcapBytesBuffered;

            JsonObject daObj = resp["deauth"].to<JsonObject>();
            daObj["active"] = da.alertActive;
            daObj["recent"] = da.recentWindowCount;
            daObj["total"] = da.totalAlerts;
            daObj["ch"] = da.alertChannel;
            daObj["bssid"] = String(da.bssidStr);

            const float dist = _wifiMod->snortyTargetDistanceM();
            JsonObject srObj = resp["snorty"].to<JsonObject>();
            srObj["active"] = _wifiMod->isSnortyActive();
            srObj["targetIdx"] = _wifiMod->snortyTargetIndex();
            srObj["ssid"] = String(_wifiMod->snortyTargetSsid());
            srObj["rssi"] = _wifiMod->snortyTargetRssi();
            srObj["distM"] = dist;
            srObj["zone"] = WifiModule::distanceZone(dist);
            srObj["auth"] = WifiModule::authLabel(_wifiMod->snortyTargetAuth());
            srObj["rating"] = WifiModule::securityRating(_wifiMod->snortyTargetAuth());
            srObj["ch"] = _wifiMod->snortyTargetChannel();
            srObj["line"] = String(_wifiMod->snortyCurrentLine());

            JsonObject wpObj = resp["wps"].to<JsonObject>();
            wpObj["state"] = wpsLabel;
            wpObj["valid"] = wps.valid;
            wpObj["ssid"] = String(wps.ssid);
            wpObj["savedToSd"] = wps.savedToSd;
            wpObj["sdPath"] = String(wps.sdPath);
            wpObj["passCleared"] = wps.passCleared;
            wpObj["pendingPrompt"] = wps.pendingPrompt;

            WifiChannelStat chStats[WifiModule::NUM_CHANNELS] = {};
            _wifiMod->computeChannelStats(chStats);
            JsonArray spec = resp["spectrum"].to<JsonArray>();
            for (size_t i = 0; i < WifiModule::NUM_CHANNELS; ++i) {
                JsonObject c = spec.add<JsonObject>();
                c["ch"] = chStats[i].channel;
                c["aps"] = chStats[i].apCount;
                c["peakRssi"] = chStats[i].peakRssi;
                c["pkts"] = chStats[i].pktCount;
                c["score"] = chStats[i].congestionScore;
            }
            unlockState();
            sendJsonDoc(request, 200, resp);
            return;
        }
        resp["ok"] = false;
        resp["message"] = "State busy";
        sendJsonDoc(request, 503, resp);
    });

    _impl->server->on("/api/wifi/audit", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument resp;
        if (_wifiMod == nullptr) {
            resp["ok"] = false;
            resp["message"] = "Wi-Fi module unavailable";
            sendJsonDoc(request, 503, resp);
            return;
        }
        std::unique_ptr<WifiPacketSummary[]> pkts(new WifiPacketSummary[20]());
        std::unique_ptr<WifiClientProbe[]> probes(new WifiClientProbe[16]());
        if (!pkts || !probes) {
            resp["ok"] = false;
            resp["message"] = "Out of memory";
            sendJsonDoc(request, 503, resp);
            return;
        }
        if (lockState()) {
            resp["ok"] = true;
            const WifiApRecord* aps = _wifiMod->apRecords();
            const size_t apCnt = _wifiMod->apCount();
            JsonArray apArr = resp["aps"].to<JsonArray>();
            for (size_t i = 0; i < apCnt && aps != nullptr; ++i) {
                JsonObject o = apArr.add<JsonObject>();
                char bssidStr[18] = {};
                std::snprintf(bssidStr, sizeof(bssidStr), "%02X:%02X:%02X:%02X:%02X:%02X",
                              aps[i].bssid[0], aps[i].bssid[1], aps[i].bssid[2],
                              aps[i].bssid[3], aps[i].bssid[4], aps[i].bssid[5]);
                const float d = WifiModule::estimateDistanceMeters(aps[i].rssi);
                o["idx"] = i;
                o["ssid"] = String(aps[i].ssid);
                o["bssid"] = String(bssidStr);
                o["rssi"] = aps[i].rssi;
                o["ch"] = aps[i].channel;
                o["auth"] = WifiModule::authLabel(aps[i].authMode);
                o["rating"] = WifiModule::securityRating(aps[i].authMode);
                o["distM"] = d;
                o["zone"] = WifiModule::distanceZone(d);
                o["wps"] = aps[i].wpsFlag;
            }

            const size_t pktCnt = _wifiMod->copyPacketLog(pkts.get(), 20);
            JsonArray pktArr = resp["pkts"].to<JsonArray>();
            for (size_t i = 0; i < pktCnt; ++i) {
                JsonObject o = pktArr.add<JsonObject>();
                o["tsMs"] = pkts[i].tsMs;
                o["ch"] = pkts[i].channel;
                o["rssi"] = pkts[i].rssi;
                o["kind"] = String(pkts[i].kind);
                o["mac"] = String(pkts[i].srcMac);
                o["info"] = String(pkts[i].info);
            }

            const size_t prCnt = _wifiMod->copyClientProbes(probes.get(), 16);
            JsonArray prArr = resp["probes"].to<JsonArray>();
            for (size_t i = 0; i < prCnt; ++i) {
                JsonObject o = prArr.add<JsonObject>();
                o["mac"] = String(probes[i].mac);
                o["ssid"] = String(probes[i].probedSsid);
                o["rssi"] = probes[i].rssi;
                o["ch"] = probes[i].channel;
            }
            unlockState();
            sendJsonDoc(request, 200, resp);
            return;
        }
        resp["ok"] = false;
        resp["message"] = "State busy";
        sendJsonDoc(request, 503, resp);
    });

    _impl->server->on(
        "/api/wifi/snorty", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            JsonDocument resp;
            if (_wifiMod == nullptr || !hasBody) {
                resp["ok"] = false;
                resp["message"] = "Missing Wi-Fi or payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* act = body["action"] | "start";
            bool ok = false;
            if (lockState()) {
                if (equalsIgnoreCase(act, "stop")) {
                    _wifiMod->stopSnorty();
                    if (_mascot != nullptr) {
                        _mascot->triggerFromModule("snorty", false);
                    }
                    ok = true;
                    resp["message"] = "Snorty stopped";
                } else if (equalsIgnoreCase(act, "next")) {
                    ok = _wifiMod->selectNextSnortyTarget();
                    resp["message"] = ok ? "Target switched" : "No cached APs";
                } else if (equalsIgnoreCase(act, "scan")) {
                    ok = _wifiMod->startScan();
                    resp["message"] = ok ? "Scan started" : "Scan failed";
                } else {
                    const int32_t idx = body["index"] | -1;
                    ok = _wifiMod->startSnorty(idx);
                    if (ok && _mascot != nullptr) {
                        _mascot->triggerFromModule("snorty", true);
                    }
                    resp["message"] = ok ? "Snorty active" : "Snorty start failed";
                }
                resp["ok"] = ok;
                resp["active"] = _wifiMod->isSnortyActive();
                resp["ssid"] = String(_wifiMod->snortyTargetSsid());
                resp["rssi"] = _wifiMod->snortyTargetRssi();
                resp["distM"] = _wifiMod->snortyTargetDistanceM();
                resp["line"] = String(_wifiMod->snortyCurrentLine());
                appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                unlockState();
                sendJsonDoc(request, ok ? 200 : 400, resp);
                return;
            }
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on(
        "/api/wifi/wps", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            JsonDocument resp;
            if (_wifiMod == nullptr || !hasBody) {
                resp["ok"] = false;
                resp["message"] = "Missing Wi-Fi or payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* act = body["action"] | "";
            if (lockState()) {
                bool ok = false;
                if (equalsIgnoreCase(act, "start")) {
                    ok = _wifiMod->startWpsPbc();
                    if (ok && _mascot != nullptr) {
                        _mascot->triggerFromModule("wps", true);
                    }
                    resp["message"] = ok ? "Press router WPS button!" : "WPS start failed";
                } else if (equalsIgnoreCase(act, "stop")) {
                    _wifiMod->stopWpsPbc();
                    if (_mascot != nullptr) {
                        _mascot->triggerFromModule("wps", false);
                    }
                    ok = true;
                    resp["message"] = "WPS PBC stopped";
                } else if (equalsIgnoreCase(act, "reveal")) {
                    const WifiWpsResult& res = _wifiMod->wpsResult();
                    ok = res.valid;
                    resp["valid"] = res.valid;
                    resp["ssid"] = String(res.ssid);
                    resp["savedToSd"] = res.savedToSd;
                    resp["sdPath"] = String(res.sdPath);
                    resp["passCleared"] = res.passCleared;
                    if (res.valid && !res.savedToSd && !res.passCleared) {
                        resp["pass"] = String(res.pass);
                    } else {
                        resp["pass"] = "";
                    }
                    _wifiMod->clearWpsPromptFlag();
                    if ((body["autoClear"] | false) && !res.savedToSd) {
                        _wifiMod->clearWpsTempRam();
                        resp["autoCleared"] = true;
                    }
                    resp["message"] = res.valid ? "WPS result loaded" : "No WPS credentials available";
                } else if (equalsIgnoreCase(act, "clear")) {
                    _wifiMod->clearWpsTempRam();
                    ok = true;
                    resp["message"] = "WPS temporary RAM wiped";
                } else if (equalsIgnoreCase(act, "deauth_clear")) {
                    _wifiMod->clearDeauthAlert();
                    ok = true;
                    resp["message"] = "Deauth alert cleared";
                } else {
                    resp["message"] = "Unknown action";
                }
                resp["ok"] = ok;
                unlockState();
                sendJsonDoc(request, ok ? 200 : 400, resp);
                return;
            }
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on("/api/wifi/lan", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument resp;
        if (_wifiMod == nullptr) {
            resp["ok"] = false;
            resp["message"] = "Wi-Fi module unavailable";
            sendJsonDoc(request, 503, resp);
            return;
        }
        std::unique_ptr<WifiLanHost[]> hosts(new WifiLanHost[WifiModule::MAX_LAN_HOSTS]());
        if (!hosts) {
            resp["ok"] = false;
            resp["message"] = "Out of memory";
            sendJsonDoc(request, 503, resp);
            return;
        }
        if (lockState()) {
            char ipBuf[20] = {};
            _wifiMod->staIpStr(ipBuf, sizeof(ipBuf));
            resp["ok"] = true;
            resp["staConnected"] = _wifiMod->isStaConnected();
            resp["staIp"] = String(ipBuf);
            resp["scanning"] = _wifiMod->isLanScanning();
            resp["progressPct"] = _wifiMod->lanScanProgressPct();
            const size_t n = _wifiMod->copyLanHosts(hosts.get(), WifiModule::MAX_LAN_HOSTS);
            JsonArray arr = resp["hosts"].to<JsonArray>();
            for (size_t i = 0; i < n; ++i) {
                JsonObject h = arr.add<JsonObject>();
                h["ip"] = String(hosts[i].ip);
                h["latencyMs"] = hosts[i].latencyMs;
                JsonArray p = h["ports"].to<JsonArray>();
                for (uint8_t j = 0; j < hosts[i].portCount; ++j) {
                    p.add(hosts[i].ports[j]);
                }
            }
            unlockState();
            sendJsonDoc(request, 200, resp);
            return;
        }
        resp["ok"] = false;
        resp["message"] = "State busy";
        sendJsonDoc(request, 503, resp);
    });

    _impl->server->on(
        "/api/wifi/lan", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            const bool hasBody = parseRequestJsonBody(request, body);
            JsonDocument resp;
            if (_wifiMod == nullptr || !hasBody) {
                resp["ok"] = false;
                resp["message"] = "Missing Wi-Fi or payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* act = body["action"] | "";
            if (lockState()) {
                bool ok = false;
                if (equalsIgnoreCase(act, "connect")) {
                    ok = _wifiMod->connectSta(body["ssid"] | "", body["pass"] | "");
                    resp["message"] = ok ? "Connecting STA..." : "STA connect failed";
                } else if (equalsIgnoreCase(act, "disconnect")) {
                    _wifiMod->disconnectSta();
                    ok = true;
                    resp["message"] = "STA disconnected";
                } else if (equalsIgnoreCase(act, "scan")) {
                    ok = _wifiMod->startLanScan();
                    resp["message"] = ok ? "LAN scan started" : "Connect STA first";
                } else if (equalsIgnoreCase(act, "stop")) {
                    _wifiMod->stopLanScan();
                    ok = true;
                    resp["message"] = "LAN scan stopped";
                } else {
                    resp["message"] = "Unknown LAN action";
                }
                resp["ok"] = ok;
                unlockState();
                sendJsonDoc(request, ok ? 200 : 400, resp);
                return;
            }
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on("/api/ble/devices", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument resp;
        const UiModuleControl* ctrl = findControl("ble");
        if (ctrl == nullptr || ctrl->executeCommand == nullptr) {
            resp["ok"] = false;
            resp["message"] = "BLE module unavailable";
            sendJsonDoc(request, 503, resp);
            return;
        }
        std::unique_ptr<char[]> jsonBuf(new char[3072]());
        if (!jsonBuf) {
            resp["ok"] = false;
            resp["message"] = "Out of memory";
            sendJsonDoc(request, 503, resp);
            return;
        }
        bool ok = false;
        if (lockState()) {
            ok = ctrl->executeCommand(ctrl->ctx, "devices_json", jsonBuf.get(), 3072);
            resp["busy"] = (ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
            unlockState();
        } else {
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
            return;
        }
        resp["ok"] = ok;
        JsonDocument devsDoc;
        if (deserializeJson(devsDoc, jsonBuf.get()) == DeserializationError::Ok && devsDoc.is<JsonArray>()) {
            resp["devices"] = devsDoc.as<JsonArray>();
        } else {
            resp["devices"].to<JsonArray>();
        }
        sendJsonDoc(request, 200, resp);
    });

    _impl->server->on("/api/usbhid/scripts", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument resp;
        const UiModuleControl* ctrl = findControl("usbhid");
        if (ctrl == nullptr || ctrl->executeCommand == nullptr) {
            resp["ok"] = false;
            resp["message"] = "USB HID unavailable";
            sendJsonDoc(request, 503, resp);
            return;
        }
        std::unique_ptr<char[]> jsonBuf(new char[2048]());
        if (!jsonBuf) {
            resp["ok"] = false;
            resp["message"] = "Out of memory";
            sendJsonDoc(request, 503, resp);
            return;
        }
        bool ok = false;
        if (lockState()) {
            ctrl->executeCommand(ctrl->ctx, "scan", nullptr, 0);
            ok = ctrl->executeCommand(ctrl->ctx, "scripts_json", jsonBuf.get(), 2048);
            resp["busy"] = (ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
            unlockState();
        } else {
            resp["ok"] = false;
            resp["message"] = "State busy";
            sendJsonDoc(request, 503, resp);
            return;
        }
        resp["ok"] = ok;
        JsonDocument scDoc;
        if (deserializeJson(scDoc, jsonBuf.get()) == DeserializationError::Ok && scDoc.is<JsonArray>()) {
            resp["scripts"] = scDoc.as<JsonArray>();
        } else {
            resp["scripts"].to<JsonArray>();
        }
        sendJsonDoc(request, 200, resp);
    });

    _impl->server->on(
        "/api/usbhid/save", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            JsonDocument resp;
            if (!parseRequestJsonBody(request, body) || _storage == nullptr) {
                resp["ok"] = false;
                resp["message"] = "Expected JSON payload";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* rawName = body["name"] | "";
            const char* script = body["script"] | "";
            if (rawName[0] == '\0' || std::strstr(rawName, "..") != nullptr ||
                std::strchr(rawName, '/') != nullptr || std::strchr(rawName, '\\') != nullptr) {
                resp["ok"] = false;
                resp["message"] = "Invalid script filename";
                sendJsonDoc(request, 400, resp);
                return;
            }
            char path[128] = {};
            std::snprintf(path, sizeof(path), "/ducky/%.80s", rawName);
            const StorageTarget target = _storage->isSdMounted() ? StorageTarget::SD : StorageTarget::LITTLEFS;
            bool ok = false;
            if (lockState()) {
                _storage->mkdir(target, "/ducky");
                ok = _storage->writeTextFile(target, path, script, false);
                const UiModuleControl* ctrl = findControl("usbhid");
                if (ok && ctrl != nullptr && ctrl->executeCommand != nullptr) {
                    ctrl->executeCommand(ctrl->ctx, "scan", nullptr, 0);
                }
                unlockState();
            }
            resp["ok"] = ok;
            resp["path"] = String(path);
            resp["sd"] = (target == StorageTarget::SD);
            resp["message"] = ok ? "Saved DuckyScript" : "Save failed";
            sendJsonDoc(request, ok ? 200 : 500, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on(
        "/api/usbhid/run", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            noteHttpActivity();
            JsonDocument body;
            JsonDocument resp;
            const UiModuleControl* ctrl = findControl("usbhid");
            if (!parseRequestJsonBody(request, body) || ctrl == nullptr || ctrl->executeCommand == nullptr) {
                resp["ok"] = false;
                resp["message"] = "USB HID or payload unavailable";
                sendJsonDoc(request, 400, resp);
                return;
            }
            const char* act = body["action"] | "";
            const char* path = body["path"] | "";
            const char* script = body["script"] | "";
            char msg[128] = {};
            bool ok = false;
            if (lockState()) {
                if (equalsIgnoreCase(act, "abort") || equalsIgnoreCase(act, "stop")) {
                    ok = ctrl->executeCommand(ctrl->ctx, "abort", msg, sizeof(msg));
                } else if (path[0] != '\0') {
                    String cmd = String("run ") + String(path);
                    ok = ctrl->executeCommand(ctrl->ctx, cmd.c_str(), msg, sizeof(msg));
                } else if (script[0] != '\0') {
                    String cmd = String("exec ") + String(script);
                    ok = ctrl->executeCommand(ctrl->ctx, cmd.c_str(), msg, sizeof(msg));
                } else {
                    std::snprintf(msg, sizeof(msg), "Provide path or script");
                }
                unlockState();
            }
            resp["ok"] = ok;
            resp["message"] = String(msg);
            sendJsonDoc(request, ok ? 200 : 400, resp);
        },
        nullptr, collectRequestBody);

    _impl->server->on("/api/system/reboot", HTTP_POST, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        scheduleReboot(250);
        JsonDocument resp;
        resp["ok"] = true;
        resp["message"] = "Rebooting BOBO-S3 in 250ms...";
        sendJsonDoc(request, 200, resp);
    });

    _impl->server->onNotFound([this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        JsonDocument doc;
        doc["ok"] = false;
        doc["message"] = "Endpoint not found";
        sendJsonDoc(request, 404, doc);
    });

    _impl->server->begin();
    _running = true;
    _hasHttpActivity = false;
    _lastHttpActivityMs = nowMs;
    _lastBroadcastMs = nowMs;
    _lastClientCount = 0;
    _lastBroadcastRevision = 0;
    _lastBroadcastScenario = 255U;
    _lastBroadcastFrame = 255U;
    _lastBroadcastSleeping = false;
    return true;
#else
    (void)nowMs;
    _running = true;
    _lastBroadcastMs = nowMs;
    _lastBroadcastRevision = 0;
    _lastBroadcastScenario = 255U;
    _lastBroadcastFrame = 255U;
    _lastBroadcastSleeping = false;
    std::snprintf(_ipStr, sizeof(_ipStr), "127.0.0.1");
    return true;
#endif
}

void WebUiServer::stopServer() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr) {
        if (_impl->ws != nullptr) {
            _impl->ws->enable(false);
            _impl->ws->closeAll();
            _impl->ws = nullptr;
        }
        if (_impl->server != nullptr) {
            _impl->server->reset();
            _impl->server->end();
            delete _impl->server;
            _impl->server = nullptr;
        }
        if (_impl->apStartedByWebUi) {
            WiFi.softAPdisconnect(true);
            _impl->apStartedByWebUi = false;
        }
    }
#endif
    _running = false;
    _hasHttpActivity = false;
    _lastClientCount = 0;
    _lastBroadcastRevision = 0;
    _lastBroadcastScenario = 255U;
    _lastBroadcastFrame = 255U;
    _lastBroadcastSleeping = false;
    std::snprintf(_ipStr, sizeof(_ipStr), "0.0.0.0");
}

void WebUiServer::broadcastStatusIfReady(uint32_t nowMs, bool force) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr || _impl->ws == nullptr || _impl->ws->count() == 0) {
        return;
    }
    if (!_impl->ws->availableForWriteAll()) {
        return;
    }
    if (!lockState()) {
        return;
    }

    const uint32_t curRev = (_displayMenu != nullptr) ? _displayMenu->stateRevision() : 0;
    const uint8_t curSc = (_mascot != nullptr) ? static_cast<uint8_t>(_mascot->currentScenario()) : 255U;
    const uint8_t curFrame = (_mascot != nullptr) ? _mascot->currentFrameIndex() : 255U;
    const bool curSlp = (_mascot != nullptr) ? _mascot->isSleeping() : false;
    const bool stateChanged = (curRev != _lastBroadcastRevision) ||
                              (curSc != _lastBroadcastScenario) ||
                              (curSlp != _lastBroadcastSleeping);
    const bool frameChanged = (curFrame != _lastBroadcastFrame);
    const uint32_t elapsed = static_cast<uint32_t>(nowMs - _lastBroadcastMs);
    const bool due = force || ((stateChanged || frameChanged)
                                   ? (elapsed >= WS_MIRROR_MIN_INTERVAL_MS)
                                   : (elapsed >= WS_BROADCAST_INTERVAL_MS));
    if (!due) {
        unlockState();
        return;
    }

    _lastBroadcastMs = nowMs;
    _lastBroadcastRevision = curRev;
    _lastBroadcastScenario = curSc;
    _lastBroadcastFrame = curFrame;
    _lastBroadcastSleeping = curSlp;

    JsonDocument doc;
    doc["type"] = "status";
    doc["ip"] = String(_ipStr);
    doc["psramFreeKb"] = ESP.getFreePsram() / 1024UL;
    doc["psramTotalKb"] = ESP.getPsramSize() / 1024UL;
    doc["heapFreeKb"] = ESP.getFreeHeap() / 1024UL;
    doc["batteryMv"] = 0;
    doc["batteryPct"] = 0;
    doc["sleepTimeoutSec"] = (_config != nullptr)
                                 ? _config->sleepTimeoutSec()
                                 : _telemetry.sleepTimeoutSec;
    doc["sleeping"] = curSlp;
    doc["sleepRemainingSec"] = (_displayMenu != nullptr)
                                   ? _displayMenu->sleepRemainingSec()
                                   : _telemetry.sleepRemainingSec;
    doc["activeClients"] = (_lifecycle != nullptr) ? _lifecycle->activeClients() : 0;
    appendMascotJson(doc["mascot"].to<JsonObject>(), _mascot, true);
    if (_displayMenu != nullptr) {
        DisplayScreenSnapshot snap;
        _displayMenu->exportSnapshot(snap);
        appendScreenSnapshot(doc["screen"].to<JsonObject>(), snap);
    }
    if (_registry != nullptr) {
        IModule* vis[ModuleRegistry::MAX_MODULES] = {nullptr};
        doc["visibleModules"] = _registry->getVisibleModules(vis, ModuleRegistry::MAX_MODULES);
        doc["totalModules"] = _registry->count();
    }
    unlockState();

    String out;
    serializeJson(doc, out);
    _impl->ws->textAll(out);
#else
    (void)nowMs;
    (void)force;
#endif
}
