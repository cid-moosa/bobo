#include "ui/web_ui_server.h"

#include <cctype>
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
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Sentinel-S3 | Flipper &amp; Bruce Control Deck</title>
<style>
:root{
  --bg:#070b10;--surface:#0f1620;--elevated:#151f2d;--input:#090e15;
  --text:#e6edf5;--text2:#a5b4c7;--muted:#76879c;--border:#212e3f;--border2:#31445c;
  --accent:#22d3ee;--accent2:#0891b2;--accent-soft:rgba(34,211,238,.13);
  --ok:#22c55e;--warn:#f59e0b;--danger:#ef4444;
  --oled-bg:#041318;--oled-fg:#22d3ee;--oled-dim:#0c3844;--oled-inv-bg:#22d3ee;--oled-inv-fg:#031216;
  --bezel:#141b24;--bezel-edge:#273549;
  --sans:system-ui,-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;
  --mono:ui-monospace,"SFMono-Regular",Menlo,Consolas,monospace;
  --r:10px;
}
html[data-theme="flipper"]{
  --accent:#ff8200;--accent2:#d96c00;--accent-soft:rgba(255,130,0,.15);
  --oled-bg:#ff8200;--oled-fg:#120800;--oled-dim:#9e4e00;--oled-inv-bg:#120800;--oled-inv-fg:#ff8200;
  --bezel:#1d1610;--bezel-edge:#47311a;
}
html[data-theme="bruce"]{
  --accent:#02de02;--accent2:#00a800;--accent-soft:rgba(2,222,2,.14);
  --oled-bg:#021104;--oled-fg:#02de02;--oled-dim:#0a4010;--oled-inv-bg:#02de02;--oled-inv-fg:#021104;
  --bezel:#0e1710;--bezel-edge:#1f3d23;
}
*,*::before,*::after{box-sizing:border-box}
html,body{margin:0;padding:0;background:var(--bg);color:var(--text);font-family:var(--sans);line-height:1.45;-webkit-font-smoothing:antialiased}
button,input,select,textarea{font:inherit;color:inherit}
.wrap{max-width:1360px;margin:0 auto;padding:14px}
.topbar{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:12px;padding:12px 16px;background:var(--surface);border:1px solid var(--border);border-radius:var(--r);margin-bottom:12px}
.brand{display:flex;align-items:center;gap:10px}
.brand svg{width:28px;height:28px;color:var(--accent);flex-shrink:0}
.brand h1{margin:0;font-size:1.08rem;font-weight:750;letter-spacing:.04em}
.sub{font-size:.76rem;color:var(--text2);font-family:var(--mono)}
.hdr-right{display:flex;flex-wrap:wrap;align-items:center;gap:8px}
.theme-sw{display:inline-flex;background:var(--input);border:1px solid var(--border);border-radius:999px;padding:3px;gap:2px}
.th-btn{border:0;background:transparent;color:var(--text2);font-size:.73rem;font-weight:650;padding:4px 10px;border-radius:999px;cursor:pointer;display:inline-flex;align-items:center;gap:5px}
.th-btn.active{background:var(--accent-soft);color:var(--accent);box-shadow:inset 0 0 0 1px var(--accent)}
.th-dot{width:8px;height:8px;border-radius:50%;display:inline-block}
.pill{display:inline-flex;align-items:center;gap:6px;padding:4px 10px;border-radius:999px;font-size:.74rem;font-weight:650;background:var(--elevated);border:1px solid var(--border);color:var(--text2);font-family:var(--mono)}
.pill.live{border-color:var(--accent);color:var(--accent);background:var(--accent-soft)}
.pill.ok{border-color:rgba(34,197,94,.45);color:#86efac}
.pill.warn{border-color:rgba(245,158,11,.45);color:#fde68a}
.pill.err{border-color:rgba(239,68,68,.5);color:#fca5a5}
.dot{width:7px;height:7px;border-radius:50%;background:currentColor;display:inline-block}
.tabs{display:flex;gap:6px;overflow-x:auto;padding-bottom:4px;margin-bottom:14px}
.tab{display:inline-flex;align-items:center;gap:7px;padding:9px 14px;border-radius:var(--r);border:1px solid var(--border);background:var(--surface);color:var(--text2);font-size:.83rem;font-weight:650;cursor:pointer;white-space:nowrap;transition:border-color .15s,color .15s,background .15s}
.tab svg{width:16px;height:16px;flex-shrink:0}
.tab:hover{border-color:var(--border2);color:var(--text)}
.tab.active{background:var(--accent-soft);border-color:var(--accent);color:var(--accent)}
.view{display:none;min-width:0;max-width:100%}.view.active{display:block}
.panel{background:var(--surface);border:1px solid var(--border);border-radius:var(--r);padding:14px;min-width:0;max-width:100%}
.panel+.panel{margin-top:14px}
.phead{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:8px;margin-bottom:12px;padding-bottom:9px;border-bottom:1px solid var(--border)}
.ptitle{display:flex;align-items:center;gap:8px;margin:0;font-size:.95rem;font-weight:700}
.ptitle svg{width:18px;height:18px;color:var(--accent)}
.cockpit-grid{display:grid;grid-template-columns:1fr;gap:14px}
.cockpit-grid>div{min-width:0;max-width:100%}
@media(min-width:980px){.cockpit-grid{grid-template-columns:430px 1fr}}
.bezel{background:var(--bezel);border:2px solid var(--bezel-edge);border-radius:16px;padding:14px;box-shadow:0 12px 28px rgba(0,0,0,.45)}
.bezel-top{display:flex;align-items:center;justify-content:space-between;gap:8px;margin-bottom:10px}
.bezel-brand{display:flex;align-items:center;gap:7px;font-family:var(--mono);font-size:.76rem;font-weight:700;letter-spacing:.08em;color:var(--text2)}
.led-ind{width:8px;height:8px;border-radius:50%;background:var(--accent);box-shadow:0 0 8px var(--accent)}
.seg{display:inline-flex;background:var(--input);border:1px solid var(--border);border-radius:7px;padding:2px;gap:2px}
.seg button{border:0;background:transparent;color:var(--text2);font-size:.72rem;font-weight:650;padding:4px 9px;border-radius:5px;cursor:pointer}
.seg button.active{background:var(--accent);color:#041016}
.oled-frame{background:var(--oled-bg);border:2px solid var(--oled-dim);border-radius:10px;padding:10px;min-height:210px;display:flex;flex-direction:column;justify-content:space-between;color:var(--oled-fg);font-family:var(--mono);box-shadow:inset 0 0 18px rgba(0,0,0,.35)}
.oled-hdr{display:flex;justify-content:space-between;align-items:center;font-size:.78rem;font-weight:700;padding-bottom:5px;border-bottom:1px solid var(--oled-fg);margin-bottom:8px}
.oled-split{display:flex;align-items:center;gap:12px;flex:1}
.oled-canvas{width:128px;height:96px;image-rendering:pixelated;border-radius:4px;flex-shrink:0}
.oled-hud{flex:1;min-width:0;display:flex;flex-direction:column;gap:4px;font-size:.77rem}
.oled-tag{display:inline-block;align-self:flex-start;background:var(--oled-inv-bg);color:var(--oled-inv-fg);padding:2px 6px;border-radius:3px;font-weight:800;font-size:.76rem}
.oled-lines{display:flex;flex-direction:column;gap:3px;flex:1}
.oled-row{padding:2px 6px;border-radius:3px;font-size:.77rem;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.oled-row.sel{background:var(--oled-inv-bg);color:var(--oled-inv-fg);font-weight:750}
.oled-fb{margin-top:6px;padding:2px 6px;border-radius:3px;background:var(--oled-inv-bg);color:var(--oled-inv-fg);font-size:.72rem;font-weight:700}
.dpad-deck{display:flex;align-items:center;justify-content:space-between;gap:14px;margin-top:14px;padding:12px;background:var(--input);border:1px solid var(--border);border-radius:12px}
.dpad{display:grid;grid-template-columns:repeat(3,48px);grid-template-rows:repeat(3,44px);gap:5px;place-items:center}
.dp-btn{width:48px;height:44px;border-radius:9px;border:1px solid var(--border2);background:var(--elevated);color:var(--text);display:flex;align-items:center;justify-content:center;cursor:pointer;font-weight:700;font-size:.72rem;transition:transform .08s,border-color .15s,background .15s}
.dp-btn:hover{border-color:var(--accent);color:var(--accent)}
.dp-btn:active{transform:scale(.95);background:var(--accent-soft)}
.dp-ok{background:var(--accent-soft);border-color:var(--accent);color:var(--accent);font-family:var(--mono)}
.dp-btn svg{width:18px;height:18px}
.dpad-side{display:flex;flex-direction:column;gap:8px;flex:1}
.side-act{display:flex;align-items:center;justify-content:center;gap:6px;height:42px;border-radius:9px;border:1px solid var(--border2);background:var(--elevated);color:var(--text);font-size:.78rem;font-weight:700;cursor:pointer}
.side-act:hover{border-color:var(--accent);color:var(--accent)}
.kbd-hint{font-size:.7rem;color:var(--muted);font-family:var(--mono);text-align:center}
.stats-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:10px;margin-bottom:14px}
.stat{background:var(--elevated);border:1px solid var(--border);border-radius:var(--r);padding:10px 12px}
.stat-k{font-size:.69rem;text-transform:uppercase;letter-spacing:.05em;color:var(--muted);font-weight:700}
.stat-v{font-size:1rem;font-weight:750;font-family:var(--mono);margin-top:3px}
.meter{height:5px;background:var(--input);border-radius:999px;overflow:hidden;margin-top:6px;border:1px solid var(--border)}
.meter>i{display:block;height:100%;background:var(--accent);width:0%;transition:width .25s}
.mod-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:10px}
.mcard{background:var(--elevated);border:1px solid var(--border);border-radius:var(--r);padding:12px;display:flex;flex-direction:column;gap:8px}
.mcard.busy{border-color:var(--accent)}
.mtop{display:flex;justify-content:space-between;align-items:flex-start;gap:8px}
.mname{font-weight:700;font-size:.92rem}
.mid{font-family:var(--mono);font-size:.73rem;color:var(--muted)}
.msum{font-family:var(--mono);font-size:.77rem;color:var(--text2);word-break:break-word}
.acts{display:flex;flex-wrap:wrap;gap:6px}
.cmdrow{display:flex;gap:6px}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:6px;min-height:34px;padding:5px 11px;border-radius:7px;border:1px solid var(--border2);background:var(--input);color:var(--text);font-size:.79rem;font-weight:650;cursor:pointer;transition:border-color .15s,background .15s}
.btn:hover{border-color:var(--accent);background:var(--elevated)}
.btn svg{width:14px;height:14px;flex-shrink:0}
.btn-p{background:var(--accent-soft);border-color:var(--accent);color:var(--accent)}
.btn-p:hover{background:var(--accent);color:#041016}
.btn-d{border-color:rgba(239,68,68,.55);color:#fca5a5}
.btn-d:hover{background:rgba(239,68,68,.16)}
.btn-sm{min-height:29px;padding:3px 9px;font-size:.74rem}
.inp{background:var(--input);border:1px solid var(--border2);border-radius:7px;padding:6px 10px;font-size:.8rem;font-family:var(--mono);color:var(--text);min-height:34px;width:100%}
.inp:focus-visible,.btn:focus-visible,.tab:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
.console{background:var(--input);border:1px solid var(--border);border-radius:var(--r);padding:10px 12px;font-family:var(--mono);font-size:.77rem;color:#cbd5e1;min-height:95px;max-height:240px;overflow:auto;white-space:pre-wrap;word-break:break-word}
.term-out{min-height:300px;max-height:460px;font-size:.8rem;line-height:1.5}
.term-bar{display:flex;align-items:center;gap:8px;margin-top:10px}
.term-prompt{font-family:var(--mono);font-weight:700;color:var(--accent);font-size:.85rem;white-space:nowrap}
.chips{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:10px}
.chip{padding:4px 10px;border-radius:999px;border:1px solid var(--border);background:var(--elevated);color:var(--text2);font-size:.74rem;font-family:var(--mono);cursor:pointer}
.chip:hover,.chip.active{border-color:var(--accent);color:var(--accent);background:var(--accent-soft)}
.studio-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:12px}
.sc-card{background:var(--elevated);border:1px solid var(--border);border-radius:var(--r);padding:11px;display:flex;flex-direction:column;gap:8px}
.sc-card.active{border-color:var(--accent);box-shadow:0 0 0 1px var(--accent)}
.sc-view{background:#04090e;border:1px solid var(--border2);border-radius:8px;padding:8px;display:flex;justify-content:center;align-items:center}
.sc-canvas{width:128px;height:96px;image-rendering:pixelated}
.sc-meta{display:flex;justify-content:space-between;align-items:center;gap:6px}
.drives{display:grid;grid-template-columns:repeat(auto-fit,minmax(250px,1fr));gap:10px;margin-bottom:12px}
.drive{background:var(--elevated);border:1px solid var(--border);border-radius:var(--r);padding:12px;cursor:pointer;display:flex;flex-direction:column;gap:6px}
.drive.active{border-color:var(--accent);background:var(--accent-soft)}
.fs-bar{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:8px;margin-bottom:10px}
.crumbs{display:flex;flex-wrap:wrap;align-items:center;gap:4px;font-family:var(--mono);font-size:.8rem}
.crumbs button{border:1px solid var(--border);background:var(--elevated);color:var(--text2);padding:3px 8px;border-radius:5px;cursor:pointer}
.crumbs button:hover{border-color:var(--accent);color:var(--accent)}
.tbl-wrap{overflow-x:auto}
table{width:100%;border-collapse:collapse;font-size:.81rem}
th,td{text-align:left;padding:8px;border-bottom:1px solid var(--border)}
th{color:var(--muted);font-size:.71rem;text-transform:uppercase;letter-spacing:.04em}
td.mono{font-family:var(--mono)}
.fname{display:inline-flex;align-items:center;gap:7px;cursor:pointer;color:var(--text);font-weight:600}
.fname:hover{color:var(--accent)}
.fname svg{width:15px;height:15px;color:var(--accent);flex-shrink:0}
.trow{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:9px 10px;border-bottom:1px solid var(--border)}
.trow:last-child{border-bottom:none}
.guard-box{padding:10px 12px;border-radius:var(--r);border:1px solid rgba(245,158,11,.35);background:rgba(245,158,11,.08);color:#fde68a;font-size:.79rem;margin-bottom:10px}
.toast{margin:8px 0;padding:8px 10px;border-radius:7px;font-size:.79rem;font-family:var(--mono);display:none}
.toast.show{display:block}
.toast.ok{background:rgba(34,197,94,.12);border:1px solid rgba(34,197,94,.4);color:#86efac}
.toast.err{background:rgba(239,68,68,.12);border:1px solid rgba(239,68,68,.45);color:#fca5a5}
.empty{padding:18px;text-align:center;color:var(--text2);border:1px dashed var(--border2);border-radius:var(--r);font-size:.84rem}
.modal-bg{position:fixed;inset:0;background:rgba(0,0,0,.72);display:none;align-items:center;justify-content:center;padding:16px;z-index:50}
.modal-bg.open{display:flex}
.modal{width:100%;max-width:740px;background:var(--surface);border:1px solid var(--border2);border-radius:12px;padding:16px;display:flex;flex-direction:column;gap:10px;box-shadow:0 20px 50px rgba(0,0,0,.6)}
.modal textarea{min-height:280px;resize:vertical;line-height:1.45}
.modal-foot{display:flex;flex-wrap:wrap;justify-content:flex-end;gap:8px}
@media(max-width:640px){
  .wrap{padding:10px}
  .panel{padding:11px}
  .dpad-deck{flex-wrap:wrap;gap:10px;padding:10px}
  .pin-tbl thead,.file-tbl thead{display:none}
  .pin-tbl,.pin-tbl tbody,.file-tbl,.file-tbl tbody{display:block;width:100%}
  .pin-tbl tr,.file-tbl tr{display:grid;grid-template-columns:1fr auto;gap:6px 10px;align-items:center;padding:10px 0;border-bottom:1px solid var(--border)}
  .pin-tbl td,.file-tbl td{border:0;padding:0;min-width:0}
  .pin-tbl td:nth-child(1){grid-row:1;grid-column:1;font-weight:700}
  .pin-tbl td:nth-child(3){grid-row:1;grid-column:2;justify-self:end}
  .pin-tbl td:nth-child(2){grid-row:2;grid-column:1/-1;font-size:.74rem;word-break:break-word}
  .pin-tbl td:nth-child(4){grid-row:3;grid-column:1;justify-self:start}
  .pin-tbl td:nth-child(5){grid-row:3;grid-column:2;justify-self:end}
  .file-tbl td:nth-child(1){grid-row:1;grid-column:1;word-break:break-word}
  .file-tbl td:nth-child(2){display:none}
  .file-tbl td:nth-child(3){grid-row:1;grid-column:2;justify-self:end;color:var(--text2);font-size:.74rem}
  .file-tbl td:nth-child(4){grid-row:2;grid-column:1/-1}
  .file-tbl td[colspan],.pin-tbl td[colspan]{display:block;grid-row:1;grid-column:1/-1}
}
@media(prefers-reduced-motion:reduce){*{transition:none!important;animation:none!important}}
</style>
</head>
<body>
<div class="wrap">
  <header class="topbar">
    <div class="brand">
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M12 2l7 4v6c0 5-3.5 9-7 10-3.5-1-7-5-7-10V6l7-4z"/><circle cx="9.5" cy="11" r="1.2"/><circle cx="14.5" cy="11" r="1.2"/><path d="M10.5 14.5l1.5 1.5 1.5-1.5"/></svg>
      <div>
        <h1>SENTINEL-S3</h1>
        <div class="sub" id="hwLine">ESP32-S3 N16R8 | Initializing...</div>
      </div>
    </div>
    <div class="hdr-right">
      <div class="theme-sw" role="group" aria-label="Color Theme">
        <button class="th-btn active" data-th="cyan" type="button" onclick="setTheme('cyan')"><span class="th-dot" style="background:#22d3ee"></span>Cyan</button>
        <button class="th-btn" data-th="flipper" type="button" onclick="setTheme('flipper')"><span class="th-dot" style="background:#ff8200"></span>Flipper</button>
        <button class="th-btn" data-th="bruce" type="button" onclick="setTheme('bruce')"><span class="th-dot" style="background:#02de02"></span>Bruce</button>
      </div>
      <span class="pill live" id="mascotBadge"><span class="dot"></span><span id="mascotText">SENTI IDLE</span></span>
      <span class="pill" id="wsBadge"><span class="dot"></span><span id="wsText">WS: CONNECTING</span></span>
      <span class="pill" id="clientBadge">CLIENTS: 0 | AUTO-OFF</span>
    </div>
  </header>

  <nav class="tabs" aria-label="Primary Workspaces">
    <button class="tab active" data-tab="cockpit" type="button" onclick="switchTab('cockpit')">
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><rect x="2" y="4" width="20" height="14" rx="2"/><path d="M8 21h8M12 18v3"/></svg>
      Cockpit
    </button>
    <button class="tab" data-tab="modules" type="button" onclick="switchTab('modules')">
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><rect x="3" y="3" width="7" height="7"/><rect x="14" y="3" width="7" height="7"/><rect x="3" y="14" width="7" height="7"/><rect x="14" y="14" width="7" height="7"/></svg>
      Modules
    </button>
    <button class="tab" data-tab="studio" type="button" onclick="switchTab('studio')">
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><circle cx="12" cy="12" r="9"/><circle cx="9.5" cy="10" r="1"/><circle cx="14.5" cy="10" r="1"/><path d="M9 15h6"/></svg>
      Senti Studio
    </button>
    <button class="tab" data-tab="files" type="button" onclick="switchTab('files')">
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M3 6a2 2 0 0 1 2-2h5l2 2h7a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/></svg>
      File Manager
    </button>
    <button class="tab" data-tab="terminal" type="button" onclick="switchTab('terminal')">
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><polyline points="4 17 10 11 4 5"/><line x1="12" y1="19" x2="20" y2="19"/></svg>
      Terminal
    </button>
    <button class="tab" data-tab="pinout" type="button" onclick="switchTab('pinout')">
      <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><rect x="6" y="6" width="12" height="12" rx="2"/><path d="M9 2v4M15 2v4M9 18v4M15 18v4M2 9h4M2 15h4M18 9h4M18 15h4"/></svg>
      Pinout &amp; System
    </button>
  </nav>

  <section id="tab-cockpit" class="view active">
    <div class="cockpit-grid">
      <div>
        <div class="bezel">
          <div class="bezel-top">
            <div class="bezel-brand"><span class="led-ind"></span>VIRTUAL OLED</div>
            <div class="seg" role="group" aria-label="Virtual Screen Mode">
              <button id="modeSenti" class="active" type="button" onclick="setScreenMode('senti')">Senti Live</button>
              <button id="modeMirror" type="button" onclick="setScreenMode('mirror')">Mirror Screen</button>
            </div>
          </div>

          <div class="oled-frame" id="oledScreen">
            <div class="oled-hdr">
              <span id="oledTitle">SENTINEL</span>
              <span id="oledTag">S3</span>
            </div>
            <div id="oledSentiView" class="oled-split">
              <canvas id="bezelCanvas" class="oled-canvas" width="128" height="96"></canvas>
              <div class="oled-hud">
                <span class="oled-tag" id="oledStatusTag">SENTI IDLE</span>
                <div id="oledModLine">MOD: 0/0</div>
                <div id="oledWebLine">WEB: ON(0)</div>
                <div id="oledPsrLine">PSR: --</div>
              </div>
            </div>
            <div id="oledMirrorView" style="display:none;flex:1;flex-direction:column;justify-content:space-between">
              <div id="mirrorSplit" class="oled-split" style="display:none">
                <canvas id="mirrorCanvas" class="oled-canvas" width="128" height="96"></canvas>
                <div id="mirrorSplitLines" class="oled-lines"></div>
              </div>
              <div id="mirrorFullLines" class="oled-lines"></div>
            </div>
            <div class="oled-fb" id="oledFeedback" style="display:none"></div>
          </div>

          <div class="dpad-deck">
            <div class="dpad" aria-label="Device D-Pad">
              <span></span>
              <button class="dp-btn" type="button" title="UP (ArrowUp)" aria-label="D-Pad Up" onclick="sendNav('up')">
                <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"><polyline points="18 15 12 9 6 15"/></svg>
              </button>
              <span></span>
              <button class="dp-btn" type="button" title="LEFT / BACK (ArrowLeft or Esc)" aria-label="D-Pad Back" onclick="sendNav('back')">
                <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"><polyline points="15 18 9 12 15 6"/></svg>
              </button>
              <button class="dp-btn dp-ok" type="button" title="SELECT (Enter)" aria-label="D-Pad Select" onclick="sendNav('select')">OK</button>
              <button class="dp-btn" type="button" title="RIGHT / OK (ArrowRight)" aria-label="D-Pad Right Select" onclick="sendNav('select')">
                <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"><polyline points="9 18 15 12 9 6"/></svg>
              </button>
              <span></span>
              <button class="dp-btn" type="button" title="DOWN (ArrowDown)" aria-label="D-Pad Down" onclick="sendNav('down')">
                <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"><polyline points="6 9 12 15 18 9"/></svg>
              </button>
              <span></span>
            </div>
            <div class="dpad-side">
              <button class="side-act" type="button" onclick="sendNav('back')">LEFT / BACK</button>
              <button class="side-act" type="button" onclick="sendNav('long_select')">LONG PRESS</button>
              <div class="kbd-hint">Keys: Arrows / Enter / Esc</div>
            </div>
          </div>
        </div>

        <div class="panel" style="margin-top:12px">
          <div class="phead">
            <h3 class="ptitle">Quick Senti State</h3>
            <button class="btn btn-sm btn-p" type="button" onclick="playMascotAuto()">Auto Mode</button>
          </div>
          <div class="chips" id="quickScChips"></div>
        </div>
      </div>

      <div>
        <div class="stats-grid" aria-label="System Telemetry">
          <div class="stat"><div class="stat-k">Visible Modules</div><div class="stat-v" id="statMods">0 / 0</div></div>
          <div class="stat"><div class="stat-k">PSRAM Free</div><div class="stat-v" id="statPsram">--</div><div class="meter"><i id="barPsram"></i></div></div>
          <div class="stat"><div class="stat-k">Heap Free</div><div class="stat-v" id="statHeap">--</div><div class="meter"><i id="barHeap"></i></div></div>
          <div class="stat"><div class="stat-k">Battery</div><div class="stat-v" id="statBat">--</div></div>
          <div class="stat"><div class="stat-k">Buses (S2/S3/I2C)</div><div class="stat-v" id="statBus">--</div></div>
          <div class="stat"><div class="stat-k">Lifecycle R5</div><div class="stat-v" id="statLife">0-CLIENT OFF</div></div>
        </div>

        <div class="panel">
          <div class="phead">
            <h2 class="ptitle">
              <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><polygon points="13 2 3 14 12 14 11 22 21 10 12 10 13 2"/></svg>
              Quick Active Modules
            </h2>
            <div style="display:flex;gap:6px">
              <button class="btn btn-sm" type="button" onclick="switchTab('modules')">All Modules</button>
              <button class="btn btn-sm" type="button" onclick="refreshAll()">Refresh</button>
            </div>
          </div>
          <div id="quickMods" class="mod-grid"></div>
        </div>

        <div class="panel">
          <div class="phead">
            <h2 class="ptitle">
              <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/></svg>
              Activity Log
            </h2>
            <button class="btn btn-sm" type="button" onclick="clearLog()">Clear</button>
          </div>
          <div class="console" id="logBox">Sentinel-S3 Web Control Deck ready.</div>
        </div>
      </div>
    </div>
  </section>

  <section id="tab-modules" class="view">
    <div class="panel">
      <div class="phead">
        <h2 class="ptitle">Connected &amp; Enabled Modules</h2>
        <button class="btn btn-sm" type="button" onclick="refreshAll()">Refresh</button>
      </div>
      <div id="activeMods" class="mod-grid"></div>
    </div>
    <div class="panel">
      <div class="phead">
        <h2 class="ptitle">Module Enable / Disable Switchboard</h2>
        <span class="sub">Persists to NVS &amp; LittleFS</span>
      </div>
      <div id="allModsList"></div>
    </div>
  </section>

  <section id="tab-studio" class="view">
    <div class="panel">
      <div class="phead">
        <h2 class="ptitle">Senti Studio (64x48 1-Bit Cyber-Owl)</h2>
        <div style="display:flex;gap:8px;align-items:center">
          <span class="pill" id="studioCount">13 Scenarios</span>
          <button class="btn btn-sm btn-p" type="button" onclick="playMascotAuto()">Auto Mode</button>
        </div>
      </div>
      <div id="studioGrid" class="studio-grid"></div>
    </div>
    <div class="panel">
      <div class="phead">
        <h2 class="ptitle">Custom Video / GIF / PNG Converter</h2>
        <button class="btn btn-sm" type="button" onclick="copyCmdSnippet()">Copy Command</button>
      </div>
      <p class="sub" style="margin-top:0">Convert custom MP4 clips, animated GIFs, or PNG frames into 64x48 U8g2 PROGMEM headers using the workspace script:</p>
      <pre class="console" id="convSnippet" style="min-height:auto">python custom-firmware/tools/video_to_mascot.py my_clip.mp4 --scenario CUSTOM_OWL --fps 8 --max-frames 8 --auto-invert -o custom-firmware/include/ui/custom_mascot.h</pre>
    </div>
  </section>

  <section id="tab-files" class="view">
    <div class="panel">
      <div class="phead">
        <h2 class="ptitle">Bruce File Manager</h2>
        <div style="display:flex;gap:6px">
          <button class="btn btn-sm" type="button" onclick="probeSdCard()">Probe SD</button>
          <button class="btn btn-sm" type="button" onclick="refreshFsInfo().then(()=>loadDir(fsState.path))">Refresh</button>
        </div>
      </div>

      <div class="drives">
        <div class="drive active" id="drv-littlefs" onclick="selectDrive('littlefs')">
          <div style="display:flex;justify-content:space-between;align-items:center">
            <strong>LittleFS (Internal Flash)</strong>
            <span class="pill ok" id="lfsBadge">MOUNTED</span>
          </div>
          <div class="sub" id="lfsInfo">--</div>
          <div class="meter"><i id="lfsBar"></i></div>
        </div>
        <div class="drive" id="drv-sd" onclick="selectDrive('sd')">
          <div style="display:flex;justify-content:space-between;align-items:center">
            <strong>MicroSD (SPI2)</strong>
            <span class="pill warn" id="sdBadge">ABSENT</span>
          </div>
          <div class="sub" id="sdInfo">--</div>
          <div class="meter"><i id="sdBar"></i></div>
        </div>
      </div>

      <div class="fs-bar">
        <div class="crumbs" id="fsCrumbs"></div>
        <div style="display:flex;flex-wrap:wrap;gap:6px">
          <button class="btn btn-sm" type="button" onclick="fsUp()">Up</button>
          <button class="btn btn-sm btn-p" type="button" onclick="document.getElementById('uploadInp').click()">Upload File</button>
          <input id="uploadInp" type="file" style="display:none" onchange="handleUpload(this)">
          <button class="btn btn-sm" type="button" onclick="openNameModal('file')">New File</button>
          <button class="btn btn-sm" type="button" onclick="openNameModal('dir')">New Folder</button>
        </div>
      </div>

      <div class="toast" id="fsToast" role="status"></div>
      <div class="tbl-wrap">
        <table class="file-tbl">
          <thead><tr><th>Name</th><th>Type</th><th>Size</th><th>Actions</th></tr></thead>
          <tbody id="fsRows"></tbody>
        </table>
      </div>
    </div>
  </section>

  <section id="tab-terminal" class="view">
    <div class="panel">
      <div class="phead">
        <h2 class="ptitle">Web Serial CLI Terminal</h2>
        <button class="btn btn-sm" type="button" onclick="clearTerm()">Clear</button>
      </div>
      <div class="chips">
        <button class="chip" type="button" onclick="runCli('help')">help</button>
        <button class="chip" type="button" onclick="runCli('status')">status</button>
        <button class="chip" type="button" onclick="runCli('modules')">modules</button>
        <button class="chip" type="button" onclick="runCli('pins')">pins</button>
        <button class="chip" type="button" onclick="runCli('mascot list')">mascot list</button>
        <button class="chip" type="button" onclick="runCli('mascot auto')">mascot auto</button>
        <button class="chip" type="button" onclick="runCli('save')">save</button>
      </div>
      <div class="console term-out" id="termOut">Sentinel-S3 Web Serial CLI connected. Type 'help' to list commands.
</div>
      <form class="term-bar" onsubmit="submitTerm(event)">
        <span class="term-prompt">sentinel&gt;</span>
        <input class="inp" id="termInp" aria-label="CLI command" autocomplete="off">
        <button class="btn btn-p" type="submit">Send</button>
      </form>
    </div>
  </section>

  <section id="tab-pinout" class="view">
    <div class="panel">
      <div class="phead">
        <h2 class="ptitle">ESP32-S3-WROOM-1 N16R8 Pinout &amp; System</h2>
        <div style="display:flex;gap:8px;flex-wrap:wrap">
          <button class="btn btn-sm btn-d" type="button" onclick="resetPins()">Reset Defaults</button>
          <button class="btn btn-sm btn-d" type="button" onclick="confirmReboot()">Reboot ESP32-S3</button>
        </div>
      </div>
      <div class="guard-box">
        <strong>N16R8 Hardware Guardrails:</strong> Safe GPIO banks: <code>0-18, 21, 38-42, 47-48</code> (<code>-1</code> unassigned). Blocked: Internal Flash <code>26-32</code>, Octal OPI PSRAM <code>35-37</code>, PSRAM-adjacent <code>33-34</code>, Non-bonded <code>22-25</code>, Native USB <code>19-20</code>, Strapping <code>3, 45, 46</code>. <code>GPIO 0</code> is input-button only (<code>btnSel</code>).
      </div>
      <div class="toast" id="pinToast" role="status"></div>
      <div class="tbl-wrap">
        <table class="pin-tbl">
          <thead><tr><th>Signal</th><th>Role</th><th>Safety</th><th>GPIO (-1..48)</th><th>Action</th></tr></thead>
          <tbody id="pinRows"></tbody>
        </table>
      </div>
    </div>
  </section>
</div>

<div class="modal-bg" id="editorModal" role="dialog" aria-modal="true" aria-label="File Editor">
  <div class="modal">
    <div class="phead" style="margin-bottom:0">
      <h3 class="ptitle" id="edTitle">Edit File</h3>
      <button class="btn btn-sm" type="button" onclick="closeModal('editorModal')">Close</button>
    </div>
    <div class="sub" id="edWarn" style="display:none;color:#fde68a">File exceeds 32 KB preview cap; truncated read-only notice.</div>
    <textarea class="inp" id="edBody" aria-label="File content"></textarea>
    <div class="modal-foot">
      <button class="btn" type="button" onclick="closeModal('editorModal')">Cancel</button>
      <button class="btn btn-p" id="edSaveBtn" type="button" onclick="saveEditor(false)">Save</button>
      <button class="btn btn-p" id="edSaveRunBtn" type="button" style="display:none" onclick="saveEditor(true)">Save &amp; Run</button>
    </div>
  </div>
</div>

<div class="modal-bg" id="promptModal" role="dialog" aria-modal="true" aria-label="Create Entry">
  <div class="modal" style="max-width:460px">
    <div class="phead" style="margin-bottom:0">
      <h3 class="ptitle" id="prTitle">New Item</h3>
      <button class="btn btn-sm" type="button" onclick="closeModal('promptModal')">Close</button>
    </div>
    <div class="sub" id="prSub">Enter path or name</div>
    <input class="inp" id="prInp" aria-label="Entry name">
    <div class="modal-foot">
      <button class="btn" type="button" onclick="closeModal('promptModal')">Cancel</button>
      <button class="btn btn-p" type="button" onclick="submitPrompt()">Confirm</button>
    </div>
  </div>
</div>

<script>
let ws=null,wsTimer=null,atlas=null,scList=[],curStatus=null,curScreen=null,screenMode='senti';
let bezelScName='IDLE_CHILL',bezelFrame=0,bezelTickMs=0;
const studioAnim={},termHist=[];let termHistIdx=-1;
const fsState={fs:'littlefs',path:'/',info:null,entries:[],editPath:'',promptKind:'file'};
const BLOCKED_GPIO=new Set([3,19,20,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,45,46]);

function esc(s){return String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
function log(m){const b=document.getElementById('logBox');const t=new Date().toLocaleTimeString();b.textContent='['+t+'] '+m+'\n'+b.textContent.slice(0,3000)}
function clearLog(){document.getElementById('logBox').textContent=''}
function showToast(id,ok,msg){const el=document.getElementById(id);el.className='toast show '+(ok?'ok':'err');el.textContent=msg}
function fmtBytes(n){if(n==null)return '--';if(n<1024)return n+' B';if(n<1048576)return (n/1024).toFixed(1)+' KB';return (n/1048576).toFixed(2)+' MB'}

function hexToRgb(h){
  const s=h.trim().replace('#','');
  if(s.length===3)return [parseInt(s[0]+s[0],16),parseInt(s[1]+s[1],16),parseInt(s[2]+s[2],16)];
  return [parseInt(s.slice(0,2),16)||0,parseInt(s.slice(2,4),16)||0,parseInt(s.slice(4,6),16)||0];
}
function themeColors(){
  const cs=getComputedStyle(document.documentElement);
  return {
    fg:cs.getPropertyValue('--oled-fg').trim()||'#22d3ee',
    bg:cs.getPropertyValue('--oled-bg').trim()||'#041318',
    accent:cs.getPropertyValue('--accent').trim()||'#22d3ee'
  };
}
function setTheme(name){
  document.documentElement.setAttribute('data-theme',name);
  try{localStorage.setItem('sentinel_theme',name)}catch(_){}
  document.querySelectorAll('.th-btn').forEach(b=>b.classList.toggle('active',b.dataset.th===name));
  drawCurrentBezel(true);
  drawStudioAll(true);
}

function switchTab(name){
  document.querySelectorAll('.tab').forEach(t=>t.classList.toggle('active',t.dataset.tab===name));
  document.querySelectorAll('.view').forEach(v=>v.classList.toggle('active',v.id==='tab-'+name));
  if(name==='files'&&!fsState.info){refreshFsInfo().then(()=>loadDir(fsState.path))}
  if(name==='studio')drawStudioAll(true);
}
function setScreenMode(mode){
  screenMode=mode;
  document.getElementById('modeSenti').classList.toggle('active',mode==='senti');
  document.getElementById('modeMirror').classList.toggle('active',mode==='mirror');
  renderVirtualScreen();
}

async function api(u,opts){
  const r=await fetch(u,opts);
  const d=await r.json().catch(()=>({ok:false,message:'Invalid JSON response'}));
  return {status:r.status,ok:r.ok,data:d};
}

function renderHexXbm(canvas,hex,fgHex,bgHex){
  if(!canvas||!hex||hex.length<768)return;
  const w=64,h=48,ctx=canvas.getContext('2d');
  if(!canvas._off){
    canvas._off=document.createElement('canvas');
    canvas._off.width=w;canvas._off.height=h;
    canvas._octx=canvas._off.getContext('2d');
    canvas._img=canvas._octx.createImageData(w,h);
  }
  const fg=hexToRgb(fgHex),bg=hexToRgb(bgHex),d=canvas._img.data;
  for(let r=0;r<h;r++){
    for(let cb=0;cb<8;cb++){
      const o=(r*8+cb)*2,v=parseInt(hex.slice(o,o+2),16)||0;
      for(let b=0;b<8;b++){
        const on=(v>>b)&1,p=((r*w)+(cb*8+b))*4,c=on?fg:bg;
        d[p]=c[0];d[p+1]=c[1];d[p+2]=c[2];d[p+3]=255;
      }
    }
  }
  canvas._octx.putImageData(canvas._img,0,0);
  ctx.imageSmoothingEnabled=false;
  ctx.clearRect(0,0,canvas.width,canvas.height);
  ctx.drawImage(canvas._off,0,0,canvas.width,canvas.height);
}

function findAtlasScenario(name){
  if(!atlas||!atlas.scenarios)return null;
  return atlas.scenarios.find(x=>x.name===name)||atlas.scenarios[0]||null;
}

function drawCurrentBezel(force){
  const sc=findAtlasScenario(bezelScName);
  if(!sc||!sc.frames||!sc.frames.length)return;
  const idx=bezelFrame%sc.frames.length;
  const tc=themeColors();
  renderHexXbm(document.getElementById('bezelCanvas'),sc.frames[idx],tc.fg,tc.bg);
  if(curScreen&&(curScreen.screen==='HOME'||curScreen.screen==='MASCOT_THEATER')){
    renderHexXbm(document.getElementById('mirrorCanvas'),sc.frames[idx],tc.fg,tc.bg);
  }else if(force){
    renderHexXbm(document.getElementById('mirrorCanvas'),sc.frames[0],tc.fg,tc.bg);
  }
}

function drawStudioAll(force){
  if(!atlas||!atlas.scenarios)return;
  const tc=themeColors();
  atlas.scenarios.forEach(sc=>{
    const cv=document.getElementById('sc-cv-'+sc.name);
    if(!cv||!sc.frames||!sc.frames.length)return;
    const st=studioAnim[sc.name]||{idx:0,last:0};
    studioAnim[sc.name]=st;
    if(force)renderHexXbm(cv,sc.frames[st.idx%sc.frames.length],tc.accent,'#04090e');
  });
}

function animLoop(ts){
  const sc=findAtlasScenario(bezelScName);
  if(sc&&sc.frames&&sc.frames.length){
    const iv=Math.max(40,Math.floor(1000/(sc.fps||4)));
    if(ts-bezelTickMs>=iv){
      bezelTickMs=ts;
      bezelFrame=(bezelFrame+1)%sc.frames.length;
      drawCurrentBezel(false);
    }
  }
  if(document.getElementById('tab-studio').classList.contains('active')&&atlas&&atlas.scenarios){
    const tc=themeColors();
    for(const item of atlas.scenarios){
      const cv=document.getElementById('sc-cv-'+item.name);
      if(!cv||!item.frames||!item.frames.length)continue;
      const st=studioAnim[item.name]||(studioAnim[item.name]={idx:0,last:0});
      const iv=Math.max(40,Math.floor(1000/(item.fps||4)));
      if(ts-st.last>=iv){
        st.last=ts;
        st.idx=(st.idx+1)%item.frames.length;
        renderHexXbm(cv,item.frames[st.idx],tc.accent,'#04090e');
      }
    }
  }
  requestAnimationFrame(animLoop);
}

function renderVirtualScreen(){
  const s=curStatus||{},sc=curScreen;
  const sentiView=document.getElementById('oledSentiView');
  const mirrorView=document.getElementById('oledMirrorView');
  const fbEl=document.getElementById('oledFeedback');
  if(screenMode==='senti'||!sc){
    sentiView.style.display='flex';
    mirrorView.style.display='none';
    document.getElementById('oledTitle').textContent='SENTINEL';
    document.getElementById('oledTag').textContent=(s.batteryMv>0)?(s.batteryPct+'%'):(s.webUiActive?'WEB':'S3');
    if(s.mascot)document.getElementById('oledStatusTag').textContent=s.mascot.statusLine||'SENTI IDLE';
    document.getElementById('oledModLine').textContent='MOD: '+(s.visibleModules||0)+'/'+(s.totalModules||0);
    document.getElementById('oledWebLine').textContent='WEB: ON('+(s.activeClients||0)+')';
    document.getElementById('oledPsrLine').textContent='PSR: '+(s.psramFreeKb||0)+'K';
    fbEl.style.display=(sc&&sc.feedback)?'block':'none';
    fbEl.textContent=(sc&&sc.feedback)||'';
    return;
  }
  sentiView.style.display='none';
  mirrorView.style.display='flex';
  document.getElementById('oledTitle').textContent=sc.title||'SENTINEL';
  document.getElementById('oledTag').textContent=sc.rightTag||'';
  const lines=sc.lines||[];
  const useSplit=(sc.screen==='HOME'||sc.screen==='MASCOT_THEATER');
  document.getElementById('mirrorSplit').style.display=useSplit?'flex':'none';
  document.getElementById('mirrorFullLines').style.display=useSplit?'none':'flex';
  const host=document.getElementById(useSplit?'mirrorSplitLines':'mirrorFullLines');
  host.innerHTML=lines.map((ln,i)=>`<div class="oled-row ${i===sc.selectedRow?'sel':''}">${esc(ln)}</div>`).join('');
  fbEl.style.display=sc.feedback?'block':'none';
  fbEl.textContent=sc.feedback||'';
  if(useSplit)drawCurrentBezel(true);
}

function renderStatus(s){
  if(!s)return;
  curStatus=Object.assign(curStatus||{},s);
  if(s.screen)curScreen=s.screen;
  const cs=curStatus;
  document.getElementById('hwLine').textContent=(cs.hardware||'ESP32-S3 N16R8')+' | v'+(cs.version||'0.1.0')+' | IP '+(cs.ip||'--');
  document.getElementById('statMods').textContent=(cs.visibleModules||0)+' / '+(cs.totalModules||0);
  const pFree=cs.psramFreeKb||0,pTot=cs.psramTotalKb||0;
  document.getElementById('statPsram').textContent=pFree+'/'+pTot+' KB';
  document.getElementById('barPsram').style.width=pTot?Math.min(100,Math.round(((pTot-pFree)/pTot)*100))+'%':'0%';
  const hFree=cs.heapFreeKb||0;
  document.getElementById('statHeap').textContent=hFree+' KB';
  document.getElementById('barHeap').style.width=Math.min(100,Math.round((hFree/360)*100))+'%';
  document.getElementById('statBat').textContent=(cs.batteryPct!=null?cs.batteryPct+'%':'--')+(cs.batteryMv?' ('+cs.batteryMv+'mV)':'');
  if(cs.buses)document.getElementById('statBus').textContent=(cs.buses.spi2?'OK':'--')+'/'+(cs.buses.spi3?'OK':'--')+'/'+(cs.buses.i2c0?'OK':'--');
  const cnt=cs.activeClients||0;
  document.getElementById('clientBadge').textContent='CLIENTS: '+cnt+' | AUTO-OFF';
  document.getElementById('statLife').textContent=cnt>0?'ACTIVE ('+cnt+')':'AUTO-OFF ARMED';
  if(cs.mascot){
    document.getElementById('mascotText').textContent=cs.mascot.statusLine||cs.mascot.scenario;
    if(cs.mascot.scenario&&cs.mascot.scenario!==bezelScName){
      bezelScName=cs.mascot.scenario;
      bezelFrame=cs.mascot.frame||0;
      drawCurrentBezel(true);
    }
    document.querySelectorAll('[data-sc]').forEach(el=>el.classList.toggle('active',el.dataset.sc===cs.mascot.scenario));
  }
  renderVirtualScreen();
}

function modCardHtml(m,compact){
  const btns=(m.actions||[]).map((lbl,i)=>`<button class="btn btn-sm" type="button" onclick="triggerMod('${esc(m.id)}',${i})">${esc(lbl)}</button>`).join('');
  const cmdBar=compact?'':`<div class="cmdrow"><input class="inp" id="cmd-${esc(m.id)}" aria-label="Command for ${esc(m.id)}"><button class="btn btn-sm btn-p" type="button" onclick="sendModCmd('${esc(m.id)}')">Run</button></div>`;
  return `<article class="mcard ${m.busy?'busy':''}">
    <div class="mtop"><div><div class="mname">${esc(m.name)}</div><div class="mid">${esc(m.id)}</div></div><span class="pill ${m.busy?'live':'ok'}">${m.busy?'BUSY':'READY'}</span></div>
    <div class="msum">${esc(m.summary||'Ready')}</div>
    <div class="acts">${btns}</div>
    ${cmdBar}
  </article>`;
}

function renderModules(list){
  const vis=list.filter(m=>m.connected&&m.enabled);
  const emptyHtml='<div class="empty">No connected &amp; enabled modules visible. Check hardware wiring or enable modules below.</div>';
  document.getElementById('quickMods').innerHTML=vis.length?vis.slice(0,4).map(m=>modCardHtml(m,true)).join(''):emptyHtml;
  document.getElementById('activeMods').innerHTML=vis.length?vis.map(m=>modCardHtml(m,false)).join(''):emptyHtml;
  document.getElementById('allModsList').innerHTML=list.map(m=>`
    <div class="trow">
      <div><div style="font-weight:700;font-size:.86rem">${esc(m.name)}</div><div class="mid">${esc(m.id)} | ${m.connected?'HW OK':'HW ABSENT'}</div></div>
      <button class="btn btn-sm ${m.enabled?'btn-p':''}" type="button" onclick="toggleMod('${esc(m.id)}',${!m.enabled})">${m.enabled?'Enabled':'Disabled'}</button>
    </div>`).join('');
}

function renderMascotUi(items){
  scList=items||[];
  document.getElementById('quickScChips').innerHTML=scList.map(sc=>`<button class="chip ${bezelScName===sc.name?'active':''}" data-sc="${esc(sc.name)}" type="button" onclick="playMascot('${esc(sc.name)}')">${esc(sc.name)}</button>`).join('');
  document.getElementById('studioCount').textContent=scList.length+' Scenarios';
  document.getElementById('studioGrid').innerHTML=scList.map(sc=>`
    <article class="sc-card ${bezelScName===sc.name?'active':''}" data-sc="${esc(sc.name)}">
      <div class="sc-view"><canvas class="sc-canvas" id="sc-cv-${esc(sc.name)}" width="128" height="96"></canvas></div>
      <div class="sc-meta">
        <strong style="font-size:.82rem;font-family:var(--mono)">${esc(sc.name)}</strong>
        <span class="pill">${sc.defaultOneShot?'ONE-SHOT':'LOOP'}</span>
      </div>
      <div class="sc-meta">
        <span class="pill live">${esc(sc.statusText||sc.name)}</span>
        <button class="btn btn-sm btn-p" type="button" onclick="playMascot('${esc(sc.name)}')">Play</button>
      </div>
    </article>`).join('');
  drawStudioAll(true);
}

function pinSafetyBadge(sig,gpio){
  if(gpio===-1)return '<span class="pill">Unassigned</span>';
  if(gpio===0)return sig==='btnSel'?'<span class="pill ok">BTN0 Input</span>':'<span class="pill err">Input Only</span>';
  if(BLOCKED_GPIO.has(gpio))return '<span class="pill err">Blocked</span>';
  if(gpio>=0&&gpio<=48)return '<span class="pill ok">Safe GPIO</span>';
  return '<span class="pill err">Invalid</span>';
}
function renderPins(pins){
  document.getElementById('pinRows').innerHTML=pins.map(p=>`
    <tr>
      <td class="mono">${esc(p.signal)}</td>
      <td class="mono" style="color:var(--text2)">${esc(p.role)}</td>
      <td>${pinSafetyBadge(p.signal,p.gpio)}</td>
      <td><input class="inp" style="max-width:92px" type="number" min="-1" max="48" id="pin-${esc(p.signal)}" value="${p.gpio}" aria-label="GPIO for ${esc(p.signal)}"></td>
      <td><button class="btn btn-sm" type="button" onclick="savePin('${esc(p.signal)}')">Apply</button></td>
    </tr>`).join('');
}

async function loadAtlas(){
  const r=await api('/api/mascot/atlas');
  if(r.ok&&r.data&&r.data.scenarios){
    atlas=r.data;
    renderMascotUi(atlas.scenarios);
    drawCurrentBezel(true);
  }
}

async function refreshAll(){
  const [st,mods,pins,msc]=await Promise.all([api('/api/status'),api('/api/modules'),api('/api/pins'),api('/api/mascot')]);
  if(st.ok)renderStatus(st.data);
  if(mods.ok&&mods.data.modules)renderModules(mods.data.modules);
  if(pins.ok&&pins.data.pins)renderPins(pins.data.pins);
  if(msc.ok&&msc.data.scenarios&&!atlas)renderMascotUi(msc.data.scenarios);
}

async function sendNav(ev){
  const r=await api('/api/nav',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({event:ev})});
  if(r.ok&&r.data){
    if(r.data.screen){
      curScreen=r.data.screen;
      if(curScreen.screen&&curScreen.screen!=='HOME'&&screenMode==='senti')setScreenMode('mirror');
    }
    renderStatus(r.data);
  }else{
    log('[NAV ERR] '+(r.data.message||'Failed'));
  }
}

async function toggleMod(id,en){
  const r=await api('/api/module/toggle',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({id,enabled:en})});
  log((r.ok?'[MOD] ':'[ERR] ')+id+' -> '+(en?'enabled':'disabled')+' ('+(r.data.summary||r.data.message||'')+')');
  refreshAll();
}
async function triggerMod(id,index){
  const r=await api('/api/module/action',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({id,index})});
  log('['+id+'] '+(r.data.message||(r.ok?'Action triggered':'Action failed')));
  refreshAll();
}
async function sendModCmd(id){
  const inp=document.getElementById('cmd-'+id),cmd=inp?inp.value.trim():'';
  if(!cmd)return;
  const r=await api('/api/module/action',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({id,cmd})});
  log('['+id+' $ '+cmd+'] '+(r.data.message||(r.ok?'OK':'Failed')));
  refreshAll();
}

async function playMascot(name){
  const r=await api('/api/mascot/play',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({name})});
  if(r.ok)renderStatus({mascot:{scenario:r.data.scenario,statusLine:r.data.statusLine,frame:0}});
}
async function playMascotAuto(){
  const r=await api('/api/mascot/play',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({auto:true})});
  if(r.ok)renderStatus({mascot:{scenario:r.data.scenario,statusLine:r.data.statusLine,frame:0}});
}

async function savePin(signal){
  const gpio=parseInt(document.getElementById('pin-'+signal).value,10);
  const r=await api('/api/pins',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({signal,gpio})});
  if(r.ok&&r.data.ok){
    showToast('pinToast',true,'Updated '+signal+' = GPIO '+gpio+' (saved; reboot to apply).');
    log('[PIN] '+signal+' -> GPIO '+gpio+' saved.');
  }else{
    showToast('pinToast',false,'Rejected '+signal+'='+gpio+': '+(r.data.message||'Guardrail violation'));
    log('[PIN REJECTED] '+(r.data.message||'Guardrail violation'));
  }
  refreshAll();
}
async function resetPins(){
  const r=await api('/api/pins',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({reset:true})});
  showToast('pinToast',r.ok&&r.data.ok,r.data.message||'Pinout reset to defaults.');
  refreshAll();
}
async function confirmReboot(){
  if(!confirm('Reboot Sentinel-S3 now?'))return;
  const r=await api('/api/system/reboot',{method:'POST'});
  showToast('pinToast',r.ok,r.data.message||'Rebooting ESP32-S3...');
  log('[SYS] Reboot triggered.');
}

async function refreshFsInfo(probe){
  const r=await api('/api/fs/info'+(probe?'?probe=1':''));
  if(!r.ok)return;
  fsState.info=r.data;
  const l=r.data.littlefs||{},s=r.data.sd||{};
  document.getElementById('lfsBadge').className='pill '+(l.mounted?'ok':'err');
  document.getElementById('lfsBadge').textContent=l.mounted?'MOUNTED':'ABSENT';
  document.getElementById('lfsInfo').textContent=l.mounted?(fmtBytes(l.usedBytes)+' / '+fmtBytes(l.totalBytes)+' used'):'Not mounted';
  document.getElementById('lfsBar').style.width=(l.mounted&&l.totalBytes)?Math.round((l.usedBytes/l.totalBytes)*100)+'%':'0%';
  document.getElementById('sdBadge').className='pill '+(s.mounted?'ok':'warn');
  document.getElementById('sdBadge').textContent=s.mounted?'MOUNTED':'ABSENT';
  document.getElementById('sdInfo').textContent=s.mounted?(fmtBytes(s.usedBytes)+' / '+fmtBytes(s.totalBytes)+' used'):'No SD card detected';
  document.getElementById('sdBar').style.width=(s.mounted&&s.totalBytes)?Math.round((s.usedBytes/s.totalBytes)*100)+'%':'0%';
}
async function probeSdCard(){
  await refreshFsInfo(true);
  if(fsState.info&&fsState.info.sd&&fsState.info.sd.mounted)showToast('fsToast',true,'MicroSD detected and mounted.');
  else showToast('fsToast',false,'No MicroSD card detected on SPI2.');
}
function selectDrive(fs){
  fsState.fs=fs;fsState.path='/';
  document.getElementById('drv-littlefs').classList.toggle('active',fs==='littlefs');
  document.getElementById('drv-sd').classList.toggle('active',fs==='sd');
  loadDir('/');
}
function renderCrumbs(p){
  const parts=p.split('/').filter(Boolean);
  fsState.crumbs=['/'];
  let acc='';
  let html=`<button type="button" onclick="loadDir(fsState.crumbs[0])">/</button>`;
  for(const part of parts){
    acc+='/'+part;
    const ci=fsState.crumbs.push(acc)-1;
    html+=`<span style="color:var(--muted)">/</span><button type="button" onclick="loadDir(fsState.crumbs[${ci}])">${esc(part)}</button>`;
  }
  document.getElementById('fsCrumbs').innerHTML=html;
}
function fsUp(){
  if(fsState.path==='/')return;
  const idx=fsState.path.lastIndexOf('/');
  loadDir(idx<=0?'/':fsState.path.slice(0,idx));
}
function isRunnableFile(name){return /\.(ir|txt|ds)$/i.test(name)}
async function loadDir(p){
  fsState.path=p||'/';
  renderCrumbs(fsState.path);
  const r=await api(`/api/fs/list?fs=${encodeURIComponent(fsState.fs)}&path=${encodeURIComponent(fsState.path)}`);
  const tb=document.getElementById('fsRows');
  if(!r.ok){
    tb.innerHTML=`<tr><td colspan="4" style="color:var(--text2)">${esc(r.data.message||'Unable to list directory')}</td></tr>`;
    return;
  }
  const list=(r.data.entries||[]).slice().sort((a,b)=>(b.isDir-a.isDir)||a.name.localeCompare(b.name));
  fsState.entries=list;
  if(!list.length){
    tb.innerHTML='<tr><td colspan="4" style="color:var(--text2)">Empty directory</td></tr>';
    return;
  }
  const fIcon='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 6a2 2 0 0 1 2-2h5l2 2h7a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/></svg>';
  const dIcon='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/></svg>';
  tb.innerHTML=list.map((e,idx)=>{
    const runBtn=(!e.isDir&&isRunnableFile(e.name))?`<button class="btn btn-sm btn-p" type="button" onclick="runFsFile(fsState.entries[${idx}].path)">Run</button>`:'';
    const actBtns=e.isDir
      ?`<button class="btn btn-sm" type="button" onclick="loadDir(fsState.entries[${idx}].path)">Open</button><button class="btn btn-sm btn-d" type="button" onclick="deleteFs(fsState.entries[${idx}].path)">Delete</button>`
      :`${runBtn}<button class="btn btn-sm" type="button" onclick="editFsFile(fsState.entries[${idx}].path)">Edit</button><a class="btn btn-sm" style="text-decoration:none" href="/api/fs/read?fs=${encodeURIComponent(fsState.fs)}&path=${encodeURIComponent(e.path)}&download=1">Download</a><button class="btn btn-sm btn-d" type="button" onclick="deleteFs(fsState.entries[${idx}].path)">Delete</button>`;
    const clickAttr=e.isDir?`onclick="loadDir(fsState.entries[${idx}].path)"`:`onclick="editFsFile(fsState.entries[${idx}].path)"`;
    return `<tr>
      <td><span class="fname" ${clickAttr}>${e.isDir?fIcon:dIcon}${esc(e.name)}</span></td>
      <td class="mono">${e.isDir?'DIR':'FILE'}</td>
      <td class="mono">${e.isDir?'--':fmtBytes(e.size)}</td>
      <td><div class="acts">${actBtns}</div></td>
    </tr>`;
  }).join('');
}

async function handleUpload(inp){
  if(!inp.files||!inp.files.length)return;
  const f=inp.files[0],fd=new FormData();
  fd.append('file',f);
  const url=`/api/fs/upload?fs=${encodeURIComponent(fsState.fs)}&path=${encodeURIComponent(fsState.path)}`;
  const r=await api(url,{method:'POST',body:fd});
  inp.value='';
  showToast('fsToast',r.ok&&r.data.ok,r.data.ok?('Uploaded '+r.data.path+' ('+fmtBytes(r.data.bytes)+')'):(r.data.message||'Upload failed'));
  await refreshFsInfo();
  loadDir(fsState.path);
}

async function editFsFile(path){
  const r=await api(`/api/fs/read?fs=${encodeURIComponent(fsState.fs)}&path=${encodeURIComponent(path)}&download=0`);
  if(!r.ok){showToast('fsToast',false,r.data.message||'Read failed');return}
  fsState.editPath=path;
  document.getElementById('edTitle').textContent=fsState.fs.toUpperCase()+': '+path;
  document.getElementById('edBody').value=r.data.content||'';
  document.getElementById('edWarn').style.display=r.data.truncated?'block':'none';
  document.getElementById('edSaveRunBtn').style.display=isRunnableFile(path)?'inline-flex':'none';
  document.getElementById('editorModal').classList.add('open');
}

async function saveEditor(andRun){
  const r=await api('/api/fs/write',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({fs:fsState.fs,path:fsState.editPath,content:document.getElementById('edBody').value})});
  if(!r.ok||!r.data.ok){showToast('fsToast',false,r.data.message||'Save failed');return}
  showToast('fsToast',true,'Saved '+fsState.editPath);
  closeModal('editorModal');
  await refreshFsInfo();
  await loadDir(fsState.path);
  if(andRun)await runFsFile(fsState.editPath);
}

async function runFsFile(path){
  const r=await api('/api/fs/run',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({fs:fsState.fs,path})});
  showToast('fsToast',r.ok&&r.data.ok,r.data.message||(r.ok?'Executed':'Execution failed'));
  log('[FS RUN] '+path+' -> '+(r.data.message||'done'));
  refreshAll();
}

async function deleteFs(path){
  if(!confirm('Delete '+path+' from '+fsState.fs+'?'))return;
  const r=await api('/api/fs/delete',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({fs:fsState.fs,path})});
  showToast('fsToast',r.ok&&r.data.ok,r.data.message||(r.ok?'Deleted '+path:'Delete failed'));
  await refreshFsInfo();
  loadDir(fsState.path);
}

function openNameModal(kind){
  fsState.promptKind=kind;
  document.getElementById('prTitle').textContent=kind==='dir'?'Create Folder':'Create File';
  document.getElementById('prSub').textContent='Inside '+fsState.fs+':'+fsState.path;
  document.getElementById('prInp').value='';
  document.getElementById('promptModal').classList.add('open');
  setTimeout(()=>document.getElementById('prInp').focus(),30);
}
async function submitPrompt(){
  const raw=document.getElementById('prInp').value.trim();
  if(!raw)return;
  const targetPath=raw.startsWith('/')?raw:((fsState.path==='/'?'':fsState.path)+'/'+raw);
  closeModal('promptModal');
  if(fsState.promptKind==='dir'){
    const r=await api('/api/fs/mkdir',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({fs:fsState.fs,path:targetPath})});
    showToast('fsToast',r.ok&&r.data.ok,r.data.message||(r.ok?'Folder created':'Failed'));
    loadDir(fsState.path);
  }else{
    fsState.editPath=targetPath;
    document.getElementById('edTitle').textContent=fsState.fs.toUpperCase()+': '+targetPath;
    document.getElementById('edBody').value='';
    document.getElementById('edWarn').style.display='none';
    document.getElementById('edSaveRunBtn').style.display=isRunnableFile(targetPath)?'inline-flex':'none';
    document.getElementById('editorModal').classList.add('open');
  }
}
function closeModal(id){document.getElementById(id).classList.remove('open')}

function appendTerm(txt){
  const el=document.getElementById('termOut');
  el.textContent+=txt;
  if(el.textContent.length>12000)el.textContent=el.textContent.slice(-10000);
  el.scrollTop=el.scrollHeight;
}
function clearTerm(){document.getElementById('termOut').textContent=''}
async function runCli(cmd){
  const c=String(cmd||'').trim();
  if(!c)return;
  if(termHist[0]!==c)termHist.unshift(c);
  if(termHist.length>40)termHist.pop();
  termHistIdx=-1;
  appendTerm('sentinel> '+c+'\n');
  const r=await api('/api/cli',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({cmd:c})});
  const out=(r.data&&r.data.output)?r.data.output:(r.data&&r.data.message?r.data.message+'\n':'(no output)\n');
  appendTerm(out.endsWith('\n')?out:out+'\n');
  refreshAll();
}
function submitTerm(ev){
  ev.preventDefault();
  const inp=document.getElementById('termInp');
  const c=inp.value;inp.value='';
  runCli(c);
}

function copyCmdSnippet(){
  const txt=document.getElementById('convSnippet').textContent;
  if(navigator.clipboard)navigator.clipboard.writeText(txt).then(()=>log('[STUDIO] Converter CLI command copied.'));
}

document.getElementById('termInp').addEventListener('keydown',ev=>{
  if(ev.key==='ArrowUp'){
    if(termHist.length&&termHistIdx+1<termHist.length){termHistIdx++;ev.target.value=termHist[termHistIdx];ev.preventDefault()}
  }else if(ev.key==='ArrowDown'){
    if(termHistIdx>0){termHistIdx--;ev.target.value=termHist[termHistIdx]}
    else{termHistIdx=-1;ev.target.value=''}
    ev.preventDefault();
  }
});

document.addEventListener('keydown',ev=>{
  const tag=(ev.target&&ev.target.tagName)||'';
  if(tag==='INPUT'||tag==='TEXTAREA'||tag==='SELECT')return;
  if(document.querySelector('.modal-bg.open'))return;
  if(!document.getElementById('tab-cockpit').classList.contains('active'))return;
  const map={ArrowUp:'up',ArrowDown:'down',ArrowLeft:'back',Escape:'back',Backspace:'back',ArrowRight:'select'};
  if(ev.key==='Enter'){ev.preventDefault();sendNav(ev.shiftKey?'long_select':'select');return}
  if(ev.key==='l'||ev.key==='L'){ev.preventDefault();sendNav('long_select');return}
  if(map[ev.key]){ev.preventDefault();sendNav(map[ev.key])}
});

function connectWs(){
  const proto=location.protocol==='https:'?'wss:':'ws:';
  ws=new WebSocket(proto+'//'+location.host+'/ws');
  ws.onopen=()=>{document.getElementById('wsBadge').className='pill ok';document.getElementById('wsText').textContent='WS: LIVE'};
  ws.onmessage=ev=>{try{const d=JSON.parse(ev.data);if(d.type==='status')renderStatus(d)}catch(_){}};
  ws.onclose=()=>{document.getElementById('wsBadge').className='pill warn';document.getElementById('wsText').textContent='WS: RETRY';clearTimeout(wsTimer);wsTimer=setTimeout(connectWs,2500)};
}

try{const saved=localStorage.getItem('sentinel_theme');if(saved==='flipper'||saved==='bruce'||saved==='cyan')setTheme(saved)}catch(_){}
loadAtlas();
refreshAll();
connectWs();
requestAnimationFrame(animLoop);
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

void appendMascotJson(JsonObject mObj, MascotAnimator* mascot) {
    if (mascot == nullptr) {
        return;
    }
    const MascotScenarioMeta& meta = mascot->scenarioMeta();
    mObj["scenario"] = meta.name;
    mObj["statusLine"] = mascot->statusLine();
    mObj["frame"] = mascot->currentFrameIndex();
    mObj["fps"] = meta.fps;
    mObj["oneShot"] = mascot->isOneShot();
}

void appendScreenSnapshot(JsonObject obj, const DisplayScreenSnapshot& snap) {
    obj["screen"] = snap.screen;
    obj["title"] = snap.title;
    obj["rightTag"] = snap.rightTag;
    obj["selectedRow"] = snap.selectedRow;
    obj["feedback"] = snap.feedback;
    JsonArray lines = obj["lines"].to<JsonArray>();
    const size_t n = (snap.lineCount <= 8U) ? snap.lineCount : 8U;
    for (size_t i = 0; i < n; ++i) {
        lines.add(snap.lines[i]);
    }
}

void writeJsonEscaped(Print& out, const char* s) {
    out.print('"');
    if (s != nullptr) {
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p != '\0'; ++p) {
            const unsigned char ch = *p;
            if (ch == '"' || ch == '\\') {
                out.print('\\');
                out.print(static_cast<char>(ch));
            } else if (ch >= 0x20) {
                out.print(static_cast<char>(ch));
            }
        }
    }
    out.print('"');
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
#else
    uint8_t unused = 0;
#endif
};

WebUiServer::WebUiServer() = default;

WebUiServer::~WebUiServer() {
    shutdown();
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

    if (shouldBeActive && !_running) {
        if (!startServer(nowMs)) {
            if (lockState()) {
                _lifecycle->requestDisable();
                unlockState();
            }
        }
    } else if (!shouldBeActive && _running) {
        stopServer();
    } else if (_running) {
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
        if (WiFi.softAP("Sentinel-S3", "sentinel1234")) {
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
        doc["batteryMv"] = _telemetry.batteryMv;
        doc["batteryPct"] = _telemetry.batteryPct;
        doc["lowBattery"] = _telemetry.lowBattery;

        if (lockState()) {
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
            appendMascotJson(doc["mascot"].to<JsonObject>(), _mascot);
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
            resp["event"] = evStr;
            if (lockState()) {
                DisplayScreenSnapshot snap;
                _displayMenu->exportSnapshot(snap);
                appendScreenSnapshot(resp["screen"].to<JsonObject>(), snap);
                appendMascotJson(resp["mascot"].to<JsonObject>(), _mascot);
                resp["webUiActive"] = (_lifecycle != nullptr) && _lifecycle->isActive();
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
                obj["id"] = m->id();
                obj["name"] = m->name();
                obj["enabled"] = m->isEnabled();
                obj["connected"] = m->isConnected();
                obj["busy"] = (ctrl != nullptr && ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
                obj["summary"] = st.summary;
                JsonArray acts = obj["actions"].to<JsonArray>();
                if (ctrl != nullptr && ctrl->actionCount != nullptr && ctrl->actionLabel != nullptr) {
                    const size_t ac = ctrl->actionCount(ctrl->ctx);
                    for (size_t j = 0; j < ac; ++j) {
                        acts.add(ctrl->actionLabel(ctrl->ctx, j));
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
                resp["ok"] = cfgOk || regOk;
                resp["id"] = id;
                resp["enabled"] = enabledVal;
                resp["saved"] = saved;
                if (mod != nullptr) {
                    resp["connected"] = mod->isConnected();
                    resp["summary"] = mod->status().summary;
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
                resp["ok"] = ok;
                resp["id"] = id;
                resp["message"] = msg;
                resp["busy"] = (ctrl->isBusy != nullptr) && ctrl->isBusy(ctrl->ctx);
                resp["summary"] = mod->status().summary;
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
                resp["signal"] = signal;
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
            obj["name"] = m.name;
            obj["statusText"] = m.statusText;
            obj["frames"] = m.frameCount;
            obj["fps"] = m.fps;
            obj["defaultOneShot"] = m.defaultOneShot;
        }
        sendJsonDoc(request, 200, doc);
    });

    _impl->server->on("/api/mascot/atlas", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        AsyncResponseStream* stream =
            request->beginResponseStream("application/json; charset=utf-8", 88064);
        if (stream == nullptr) {
            request->send(503, "application/json; charset=utf-8",
                          "{\"ok\":false,\"message\":\"Stream allocation failed\"}");
            return;
        }
        stream->addHeader("Cache-Control", "public, max-age=3600");

        static constexpr char kHex[] = "0123456789abcdef";
        stream->printf("{\"width\":%u,\"height\":%u,\"scenarios\":[",
                       static_cast<unsigned>(MASCOT_WIDTH),
                       static_cast<unsigned>(MASCOT_HEIGHT));

        const size_t scCount = MascotAnimator::scenarioCount();
        for (size_t i = 0; i < scCount; ++i) {
            const MascotScenarioMeta& m = MascotAnimator::scenarioMeta(i);
            if (i > 0) {
                stream->print(',');
            }
            stream->printf("{\"id\":%u,\"name\":", static_cast<unsigned>(m.id));
            writeJsonEscaped(*stream, m.name);
            stream->print(",\"statusText\":");
            writeJsonEscaped(*stream, m.statusText);
            stream->printf(",\"fps\":%u,\"defaultOneShot\":%s,\"frames\":[",
                           static_cast<unsigned>(m.fps),
                           m.defaultOneShot ? "true" : "false");

            const uint8_t* const* frameTable = m.frames;
            for (uint8_t f = 0; f < m.frameCount; ++f) {
                if (f > 0) {
                    stream->print(',');
                }
                const uint8_t* frameData =
                    reinterpret_cast<const uint8_t*>(pgm_read_ptr(&frameTable[f]));
                stream->print('"');
                if (frameData != nullptr) {
                    char chunk[65] = {};
                    size_t cPos = 0;
                    for (size_t b = 0; b < MASCOT_FRAME_BYTES; ++b) {
                        const uint8_t v = pgm_read_byte(&frameData[b]);
                        chunk[cPos++] = kHex[(v >> 4) & 0x0F];
                        chunk[cPos++] = kHex[v & 0x0F];
                        if (cPos == 64) {
                            chunk[cPos] = '\0';
                            stream->print(chunk);
                            cPos = 0;
                        }
                    }
                    if (cPos > 0) {
                        chunk[cPos] = '\0';
                        stream->print(chunk);
                    }
                }
                stream->print('"');
            }
            stream->print("]}");
        }
        stream->print("]}");
        request->send(stream);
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
                    _mascot->setSystemState(_telemetry.lowBattery, webActive);
                    resp["ok"] = true;
                    resp["scenario"] = _mascot->scenarioMeta().name;
                    resp["statusLine"] = _mascot->statusLine();
                    unlockState();
                    sendJsonDoc(request, 200, resp);
                    return;
                }
                const char* name = hasBody ? (body["name"] | "") : "";
                MascotScenario sc = MascotScenario::IDLE_CHILL;
                if (!MascotAnimator::findScenario(name, sc)) {
                    unlockState();
                    resp["ok"] = false;
                    resp["message"] = "Unknown Senti scenario";
                    sendJsonDoc(request, 404, resp);
                    return;
                }
                _mascot->setScenario(sc);
                resp["ok"] = true;
                resp["scenario"] = _mascot->scenarioMeta().name;
                resp["statusLine"] = _mascot->statusLine();
                unlockState();
                sendJsonDoc(request, 200, resp);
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

    _impl->server->on("/api/system/reboot", HTTP_POST, [this](AsyncWebServerRequest* request) {
        noteHttpActivity();
        scheduleReboot(250);
        JsonDocument resp;
        resp["ok"] = true;
        resp["message"] = "Rebooting ESP32-S3 in 250ms...";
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
    return true;
#else
    (void)nowMs;
    _running = true;
    _lastBroadcastMs = nowMs;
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
    std::snprintf(_ipStr, sizeof(_ipStr), "0.0.0.0");
}

void WebUiServer::broadcastStatusIfReady(uint32_t nowMs) {
    if (static_cast<uint32_t>(nowMs - _lastBroadcastMs) < WS_BROADCAST_INTERVAL_MS) {
        return;
    }
    _lastBroadcastMs = nowMs;

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr || _impl->ws == nullptr || _impl->ws->count() == 0) {
        return;
    }
    if (!_impl->ws->availableForWriteAll()) {
        return;
    }

    JsonDocument doc;
    doc["type"] = "status";
    doc["ip"] = _ipStr;
    doc["psramFreeKb"] = ESP.getFreePsram() / 1024UL;
    doc["psramTotalKb"] = ESP.getPsramSize() / 1024UL;
    doc["heapFreeKb"] = ESP.getFreeHeap() / 1024UL;
    doc["batteryMv"] = _telemetry.batteryMv;
    doc["batteryPct"] = _telemetry.batteryPct;

    if (lockState()) {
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

    String out;
    serializeJson(doc, out);
    _impl->ws->textAll(out);
#endif
}
