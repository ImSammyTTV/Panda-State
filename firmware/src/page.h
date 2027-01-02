/* Copyright (C) 2026 ImSammy (imsammy.com). Free software under the GNU General Public
   License version 3 (SPDX-License-Identifier: GPL-3.0-only); see LICENSE. */
/* The bar's own page. One file, and nothing it needs comes from elsewhere: it
   has to work from the setup network, where there is no internet. The add-on
   store is the one exception, and it is optional: it reads a folder on GitHub
   only when opened. Dark glass cards, sized for a phone as much as a desktop:
   the live bar first, tiles for the rest, a card per state, and on a phone a
   tab bar along the bottom (0.7.16). */
#pragma once
#include <Arduino.h>

static const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Panda State</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'%3E%3Crect width='64' height='64' rx='16' fill='%230b0e14'/%3E%3Crect x='6' y='23' width='52' height='18' rx='9' fill='%23171c26' stroke='%23ffffff' stroke-opacity='.14' stroke-width='1.5'/%3E%3Crect x='9' y='28' width='7.6' height='8' rx='2.5' fill='%23ff6a00'/%3E%3Crect x='18.6' y='28' width='7.6' height='8' rx='2.5' fill='%23ffd60a'/%3E%3Crect x='28.2' y='28' width='7.6' height='8' rx='2.5' fill='%2334c759'/%3E%3Crect x='37.8' y='28' width='7.6' height='8' rx='2.5' fill='%2300a8ff'/%3E%3Crect x='47.4' y='28' width='7.6' height='8' rx='2.5' fill='%23bf5af2'/%3E%3C/svg%3E">
<style>
/* Two themes from one set of tokens. --ink is the colour every translucent fill is made from (white on dark, black on light), so a fill keeps its weight in both. Auto follows the device; the switch in the header pins one, per browser. */
:root{--warn:#FFC83D;--bg:#08090C;--card:#0E1015;--line:#1E222B;--text:#F2F4F8;--t2:#A9B2C1;--t3:#7D8696;--c:#009dff;--ct:var(--c);--ink:255,255,255;--cardA:#0E1015;--cardB:#0E1015;--tint:0%;--off:#1A1D25;--panel:rgba(0,0,0,.18);--scheme:dark}
@media(prefers-color-scheme:light){:root:not([data-theme=dark]){--bg:#eef1f5;--card:#fff;--line:rgba(0,0,0,.1);--text:#12161d;--t2:#475062;--t3:#6b7382;--ink:0,0,0;--cardA:#fff;--cardB:#f6f8fb;--tint:10%;--off:#d5dae2;--panel:rgba(0,0,0,.035);--warn:#8a6100;--scheme:light}}
:root[data-theme=light]{--bg:#eef1f5;--card:#fff;--line:rgba(0,0,0,.1);--text:#12161d;--t2:#475062;--t3:#6b7382;--ink:0,0,0;--cardA:#fff;--cardB:#f6f8fb;--tint:10%;--off:#d5dae2;--panel:rgba(0,0,0,.035);--warn:#8a6100;--scheme:light}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
main{max-width:860px;margin:0 auto;padding:22px 16px 60px;display:flex;flex-direction:column;gap:16px}
.card{position:relative;overflow:hidden;border-radius:28px;padding:22px 24px;border:1px solid color-mix(in srgb,var(--c) 18%,var(--line));
background:linear-gradient(160deg,color-mix(in srgb,var(--c) var(--tint),var(--cardA)),var(--cardB) 70%)}
.head{display:flex;align-items:center;gap:12px}.head b{font-size:16px;font-weight:600}
.storebar{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin:12px 0}.storebar input{flex:1 1 200px;min-width:0;height:36px;border-radius:999px;padding:0 14px}
.chips{display:flex;flex-wrap:wrap;gap:6px}.chips button{height:32px;font-size:12.5px}.chips button[aria-pressed="true"],.pager button[aria-current]{background:var(--text);color:var(--bg)}
.pager{display:flex;justify-content:center;flex-wrap:wrap;gap:6px;margin-top:12px}.pager:empty{display:none}.pager button{min-width:36px;height:32px;padding:0 10px;font-size:12.5px}.pager button:disabled{opacity:.4;cursor:default}
.store .none{grid-column:1/-1;padding:18px;text-align:center;color:var(--t2);font-size:13px}
.chip{padding:4px 11px;border-radius:999px;font-size:12px;font-weight:600;background:color-mix(in srgb,var(--c) 28%,transparent)}
.chip.newv{margin-left:6px;height:auto;min-height:0;padding:4px 11px;font-size:12px;border:0;cursor:pointer;color:#0b0f14;background:#22c55e;animation:newv 2.4s ease-in-out infinite}.chip.newv:hover{filter:brightness(1.1)}
@keyframes newv{0%,100%{box-shadow:0 0 0 0 rgba(34,197,94,.5)}50%{box-shadow:0 0 0 6px rgba(34,197,94,0)}}
@media (prefers-reduced-motion:reduce){.chip.newv{animation:none}}
.more{margin-left:auto;font-size:13px;color:var(--t3)}
.big{font-size:54px;font-weight:250;letter-spacing:-.04em;margin:18px 0 2px;text-transform:capitalize}
.sub{font-size:13px;color:var(--t3)}
.bar{display:grid;grid-template-columns:repeat(25,1fr);gap:4px;margin-top:20px;padding:12px;border-radius:20px;background:rgba(var(--ink),.05);border:1px solid var(--line)}
.bar i{height:22px;border-radius:6px;background:var(--off);transition:background-color var(--fd,.1s) linear,color var(--fd,.1s) linear}
h2{font-size:12px;letter-spacing:.1em;text-transform:uppercase;color:var(--t3);margin:0 0 12px;font-weight:600}
.row{display:grid;grid-template-columns:88px 44px 44px minmax(0,1fr) minmax(0,1fr) auto;gap:10px;align-items:center;padding:8px 0;border-top:1px solid var(--line)}
.row:first-of-type{border-top:0}.row span{text-transform:capitalize}
.acts{display:flex;gap:6px}.rowmore{display:flex;flex-wrap:wrap;gap:8px;align-items:center;padding:0 0 10px 98px;font-size:13px;color:var(--sub)}.rowmore[hidden]{display:none}
@media(max-width:560px){.rowmore{padding-left:0}}
input[type=color]{width:44px;height:32px;padding:0;border:0;border-radius:10px;background:none}
select,input[type=text],input[type=search],input[type=password],input[type=file]{width:100%;height:34px;border-radius:12px;border:1px solid var(--line);background:rgba(var(--ink),.06);color:var(--text);padding:0 10px;font:inherit;font-size:13.5px}
/* The open list of a select is drawn by the browser, not by the rule above: without these it came up as white text on a white list. */
select,input[type=time]{color-scheme:var(--scheme)}
.tbox{display:inline-flex;align-items:center;height:34px;border-radius:12px;border:1px solid var(--line);background:rgba(var(--ink),.06);color:var(--text);padding:0 10px;font:inherit;font-size:13.5px;font-weight:500;font-variant-numeric:tabular-nums}
/* The browser's own time box and list cannot be styled, and its 12 or 24 hours cannot be read, so the page has its own: a button showing the time (the real box stays, hidden, holding the value) that opens the list below it. */
.tbox{position:relative;cursor:pointer;padding-right:30px}.tbox::after{content:"";position:absolute;right:10px;top:50%;width:14px;height:14px;margin-top:-7px;background:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16' fill='none' stroke='%237D8696' stroke-width='1.6' stroke-linecap='round'%3E%3Ccircle cx='8' cy='8' r='6.2'/%3E%3Cpath d='M8 4.8V8l2.2 1.4'/%3E%3C/svg%3E") no-repeat center/14px}
input[type=time][hidden]{display:none}
.tpop{position:fixed;z-index:90;display:flex;gap:4px;padding:6px;border-radius:16px;background:var(--card);border:1px solid var(--line);box-shadow:0 20px 50px rgba(0,0,0,.45)}
.tpop .col{display:flex;flex-direction:column;gap:2px;max-height:228px;overflow-y:auto;scrollbar-width:none}.tpop .col::-webkit-scrollbar{display:none}.tpop .col+.col{border-left:1px solid var(--line);padding-left:4px}
.tpop button{flex:none;height:34px;min-width:50px;padding:0 10px;border:0;border-radius:10px;background:none;color:var(--text);font-size:14px;font-weight:600;font-variant-numeric:tabular-nums}.tpop button:hover{background:rgba(var(--ink),.07)}.tpop button.on{background:var(--c);color:#fff}
code{font:12px ui-monospace,Consolas,monospace;color:var(--t2);word-break:break-all}a{color:var(--text)}
select option{background:var(--card);color:var(--text)}
.dd{position:fixed;z-index:95;display:flex;flex-direction:column;gap:6px;padding:6px;border-radius:16px;background:var(--card);border:1px solid var(--line);box-shadow:0 20px 50px rgba(0,0,0,.45);outline:0}
.dd input{flex:none;height:34px}.dd input:focus{outline:0;border-color:var(--t3)}
.ddl{position:relative;flex:1;min-height:0;overflow-y:auto;overscroll-behavior:contain;display:flex;flex-direction:column;gap:1px;scrollbar-width:thin;scrollbar-color:var(--line) transparent}
.ddg{flex:none;padding:10px 10px 4px;font-size:11.5px;font-weight:600;letter-spacing:.08em;text-transform:uppercase;color:var(--t3)}.ddg:first-child{padding-top:4px}.ddo{flex:none;display:flex;align-items:center;gap:10px;min-height:34px;padding:6px 10px;border-radius:10px;font-size:13.5px;color:var(--text);cursor:pointer;user-select:none}
.ddo span{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.ddo.hi{background:rgba(var(--ink),.07)}.ddo[aria-selected=true]{font-weight:650}.ddo[aria-disabled=true]{color:var(--t3);cursor:default}
.ddo svg{width:15px;height:15px;flex:none;fill:none;stroke:currentColor;stroke-width:2.6;stroke-linecap:round;stroke-linejoin:round}
.ddn{padding:10px;font-size:13px;color:var(--t3)}
input[type=file]{padding:6px 10px;height:auto}
input[type=range]{width:100%;accent-color:var(--ct)}
button{height:34px;padding:0 14px;border-radius:999px;border:0;background:rgba(var(--ink),.09);color:var(--text);font:inherit;font-size:13px;cursor:pointer;white-space:nowrap}
button:hover{background:rgba(var(--ink),.17)}button.go{background:var(--text);color:var(--bg)}
.line{display:flex;flex-wrap:wrap;align-items:center;gap:10px;margin-top:12px}.line label{font-size:13px;color:var(--t2)}
.grow{flex:1;min-width:140px}:is(#weakpow,#boardask.new){display:block;margin-top:16px;padding:16px 16px 14px;border:1px solid var(--line);border-radius:18px;background:var(--panel)}:is(#weakpow,#boardask.new) .grow{display:block;font-size:13px;line-height:1.5;color:var(--t2)}:is(#weakpow,#boardask.new) .grow b{display:block;margin-bottom:4px;font-size:15px;color:var(--text)}#weakgo{margin-top:14px}.nbtns{display:flex;flex-wrap:wrap;gap:8px;margin-top:14px}@media(max-width:560px){.nbtns{display:grid;grid-template-columns:1fr 1fr}.nbtns .go{grid-column:1/-1;height:40px}}.msg{font-size:13px;color:var(--t2);min-height:18px;margin-top:10px}
.head2{display:flex;align-items:center;gap:8px;margin-bottom:12px}.head2 h2{margin:0}.head2 .sp{margin-left:auto;display:flex;gap:8px}
.tiles,.store{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:10px;margin-top:14px}
.tile{display:flex;flex-direction:column;gap:6px;padding:14px 16px;border-radius:20px;background:rgba(var(--ink),.045);border:1px solid var(--line);min-width:0}
.tile[data-on]{border-color:color-mix(in srgb,var(--c) 55%,var(--line));background:color-mix(in srgb,var(--c) 12%,rgba(var(--ink),.04))}
.tile .t{display:flex;align-items:center;gap:8px;font-weight:600;min-width:0}.tile .t span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.tile .d{font-size:12.5px;color:var(--t2);display:-webkit-box;-webkit-line-clamp:2;-webkit-box-orient:vertical;overflow:hidden}
.tile .acts{display:flex;flex-wrap:wrap;align-items:center;gap:6px;margin-top:auto;padding-top:4px}.tile .acts .turn{margin-right:auto;font-size:12.5px}.tile button{height:30px;font-size:12.5px}
.tile .body{display:flex;flex-direction:column;gap:6px;min-width:0}
/* A lone add-on gets the whole row: in a grid cell of its own it left most of the section empty. Text on the left, buttons on the right. */
.tiles .tile.wide{grid-column:1/-1;flex-direction:row;align-items:center;gap:18px;padding:16px 18px}
.tile.wide .body{flex:1}.tile.wide .d{-webkit-line-clamp:3}.tile.wide .acts{margin:0;padding:0;flex:none}
.dot{flex:none;width:8px;height:8px;border-radius:50%;background:#64748b}.dot[data-live]{background:#22c55e;box-shadow:0 0 0 3px rgba(34,197,94,.18)}.dot[data-bad]{background:#f59e0b}
.tag{margin-left:auto;flex:none;padding:2px 8px;border-radius:999px;font-size:11px;font-weight:600;color:var(--t2);background:rgba(var(--ink),.07)}
.empty{grid-column:1/-1;padding:16px;border-radius:18px;border:1px dashed var(--line);color:var(--t3);font-size:13px}
.sig{display:inline-flex;align-items:flex-end;gap:2px;height:13px;margin-left:8px;vertical-align:-1px}.sig i{width:4px;border-radius:1px;background:rgba(var(--ink),.14)}.sig i:nth-child(1){height:4px}.sig i:nth-child(2){height:7px}.sig i:nth-child(3){height:10px}.sig i:nth-child(4){height:13px}
.sw{display:grid;grid-template-columns:repeat(25,1fr);gap:2px;height:10px;margin:2px 0}.sw i{border-radius:2px;background:var(--off)}
.panel{margin-top:14px;padding:14px;border-radius:22px;background:var(--panel);border:1px solid var(--line)}
/* Sections that fold: the header is the whole click target and carries a one-line summary, so a closed section still says how things are. */
details.card>summary{list-style:none;display:flex;align-items:center;gap:12px;cursor:pointer;margin:-4px 0;padding:4px 0}
details.card>summary::-webkit-details-marker{display:none}
details.card>summary h2{margin:0;flex:none}
details.card>summary .sum{flex:1;min-width:0;font-size:13px;color:var(--t2);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
details.card>summary .chev{flex:none;width:28px;height:28px;border-radius:50%;display:grid;place-items:center;background:rgba(var(--ink),.07);transition:transform .2s}
details.card>summary .chev::before{content:'';width:7px;height:7px;border-right:2px solid var(--t2);border-bottom:2px solid var(--t2);transform:translateY(-2px) rotate(45deg)}
details.card[open]>summary .chev{transform:rotate(180deg)}
details.card>summary:hover .chev{background:rgba(var(--ink),.14)}
details.card[open]>summary{margin-bottom:12px}
.upd{display:flex;align-items:center;gap:14px;flex-wrap:wrap;padding:14px 16px;border-radius:20px;background:rgba(var(--ink),.045);border:1px solid var(--line)}
.upd b{font-size:15px}
.prog{height:6px;border-radius:99px;background:rgba(var(--ink),.08);overflow:hidden;margin-top:10px}.prog i{display:block;height:100%;width:0;background:var(--c);transition:width .4s}
/* The theme switch is an icon (half disc for Auto, sun, moon): the word took more room in the header than the choice deserves. */
.thm{flex:none;width:30px;height:30px;padding:0;display:grid;place-items:center;color:var(--t2)}.thm svg{width:16px;height:16px}
/* A select that sits among pill buttons takes their shape, so the row reads as one set of controls rather than a form field beside two buttons. */
select.pill{width:auto;max-width:100%;height:34px;border:0;border-radius:999px;background-color:rgba(var(--ink),.09);padding:0 36px 0 14px;font-size:13px;cursor:pointer;background-position:right 12px center;background-size:14px 14px}
select.pill:hover{background-color:rgba(var(--ink),.17)}
/* The store's pop-up: the page behind is blurred, so the question is the only thing to look at. */
.modal{position:fixed;inset:0;z-index:50;display:grid;place-items:center;padding:16px;background:rgba(0,0,0,.32);backdrop-filter:blur(10px);-webkit-backdrop-filter:blur(10px);animation:fadein .15s ease-out}
.sheet{width:min(440px,100%);border-radius:24px;padding:22px 22px 18px;background:color-mix(in srgb,var(--card) 86%,transparent);backdrop-filter:blur(18px) saturate(1.2);-webkit-backdrop-filter:blur(18px) saturate(1.2);border:1px solid var(--line);box-shadow:0 24px 70px rgba(0,0,0,.45)}
.sheet h3{margin:0 0 4px;font-size:18px;font-weight:600}.sheet .prog{margin-top:16px}.sheet .msg{min-height:18px}
.field{display:flex;flex-direction:column;gap:6px;margin-top:14px}.field label{font-size:13px;color:var(--t2)}.field .sub{font-size:12px}
.field input{width:100%;height:38px;border-radius:12px;border:1px solid var(--line);background:rgba(var(--ink),.06);color:var(--text);padding:0 12px;font:inherit;font-size:14px;color-scheme:var(--scheme)}
.mbtns{justify-content:flex-end;margin-top:14px}.sheet .sub{line-height:1.5}/* The What's new box: see-through a little over the blurred page, with its own scroll and a slim grey scrollbar. */.sheet.wide{width:min(760px,100%);background:color-mix(in srgb,var(--card) 82%,transparent);backdrop-filter:blur(18px) saturate(1.2);-webkit-backdrop-filter:blur(18px) saturate(1.2)}.sheet.wide .msg{display:none}.sheet.wide .mbtns{margin-top:12px}#mbody.notes p:last-child{margin-bottom:0}.cntab{width:100%;border-collapse:collapse;font-size:13px}.cntab .why{display:block;font-size:12px;opacity:.6;margin-top:1px}.cntab td{padding:4px 6px;border-bottom:1px solid rgba(var(--ink),.08)}.cntab td:first-child{color:var(--t3,var(--t2));width:35%}#mbody.notes{max-height:min(64vh,580px);overflow-y:auto;overscroll-behavior:contain;margin:14px -10px 0 0;padding-right:10px;font-size:14px;line-height:1.55;color:var(--t2)}#mbody.notes h4{margin:18px 0 6px;font-size:15px;color:var(--text);display:flex;gap:10px;align-items:baseline}#mbody.notes h4:first-child{margin-top:4px}#mbody.notes h4 span{font-size:12px;font-weight:400;color:var(--t3)}#mbody.notes h5{margin:12px 0 4px;font-size:13px;color:var(--text)}#mbody.notes ul{margin:0;padding-left:18px}#mbody.notes li{margin:6px 0}#mbody.notes b{color:var(--text)}#mbody.notes p{margin:6px 0}#mbody.notes code{font-size:12.5px;padding:1px 5px;border-radius:6px;background:rgba(var(--ink),.08)}#mbody.notes a,#mbody.notes a:visited,#mbody.notes a:hover,#mbody.notes a:active,#mbody.notes a:focus{color:var(--ct);outline:none}#mbody.notes a.allrel,#mbody.notes a.allrel:visited,#mbody.notes a.allrel:hover,#mbody.notes a.allrel:active,#mbody.notes a.allrel:focus{color:var(--t2)}#mbody.notes a:focus-visible{outline:2px solid var(--c);outline-offset:2px;border-radius:3px}#mbody.notes::-webkit-scrollbar{width:8px}#mbody.notes::-webkit-scrollbar-track{background:transparent}#mbody.notes::-webkit-scrollbar-thumb{background:rgba(var(--ink),.22);border-radius:8px;border:2px solid transparent;background-clip:padding-box}#mbody.notes::-webkit-scrollbar-thumb:hover{background-color:rgba(var(--ink),.36)}#mbody.notes::-webkit-scrollbar-button{display:none;height:0}@supports not selector(::-webkit-scrollbar){#mbody.notes{scrollbar-width:thin;scrollbar-color:rgba(var(--ink),.25) transparent}}
button.go.warn{background:#ef4444;color:#fff}
@keyframes fadein{from{opacity:0}to{opacity:1}}
.tog{display:inline-flex;align-items:center;gap:8px;font-size:13px;color:var(--t2)}
[hidden]{display:none!important}
/* 0.7.16 layout: the live bar is the first thing on the page, four tiles say how everything else is, and each state is a card with its own picture. */
.kick{font-size:13px;color:var(--t2);margin-top:18px}.kick+.big{margin-top:2px}
#now .bar{grid-template-columns:repeat(25,minmax(0,1fr));gap:6px;padding:16px;margin-top:18px;border-radius:22px;background:#05070b;border-color:rgba(255,255,255,.06)}
#now .bar i{height:34px;border-radius:8px;background:#0d1117;box-shadow:0 0 18px -3px currentColor}
.stat{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:12px}
.st{height:auto;min-height:88px;display:flex;flex-direction:column;align-items:flex-start;justify-content:center;gap:4px;padding:14px 16px;border-radius:20px;text-align:left;white-space:normal;
background:linear-gradient(160deg,color-mix(in srgb,var(--c) var(--tint),var(--cardA)),var(--cardB) 70%);border:1px solid color-mix(in srgb,var(--c) 18%,var(--line))}
.st:hover{background:color-mix(in srgb,var(--c) 14%,var(--card))}
.st .l{font-size:11.5px;letter-spacing:.08em;text-transform:uppercase;color:var(--t3);font-weight:600}
.st .s{font-size:12px;color:var(--t2)}
.st .v{font-size:14.5px;font-weight:600;color:var(--text);display:-webkit-box;-webkit-line-clamp:2;-webkit-box-orient:vertical;overflow:hidden}
#rows{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}
.stc{display:flex;flex-direction:column;gap:10px;padding:14px 16px;border-radius:20px;background:rgba(var(--ink),.045);border:1px solid var(--line);min-width:0}
.stc .top{display:flex;align-items:baseline;gap:8px}.stc .top b{font-size:15px;text-transform:capitalize}.stc .top .sub{margin-left:auto;text-align:right}
.stc .sw{height:12px;gap:3px}.stc .sw i{border-radius:3px}
.stc .ctl{display:grid;grid-template-columns:44px 44px minmax(0,1fr) auto;gap:8px;align-items:center}
.stc .spdl{display:flex;align-items:center;gap:10px}.stc .spdl label{font-size:12.5px;color:var(--t3);flex:none}
.badges{display:flex;flex-wrap:wrap;gap:6px}.badges span{padding:2px 9px;border-radius:999px;font-size:12px;color:var(--t2);background:rgba(var(--ink),.07)}
.stc .rowmore{padding:0;font-size:13px;color:var(--t2)}.stc .rowmore select{width:auto}
.tabbar{display:none}
@media(max-width:700px){.stat{grid-template-columns:repeat(2,minmax(0,1fr))}#rows{grid-template-columns:minmax(0,1fr)}}
/* A phone: the page as one column, a tab bar to jump between the parts people use most, and controls a thumb can hit. */
@media(max-width:560px){
main{padding-bottom:104px}
#now .bar{gap:3px;padding:12px}#now .bar i{height:24px;border-radius:5px}

.stc .ctl{grid-template-columns:44px 44px minmax(0,1fr)}.stc .ctl .acts{grid-column:1/-1}.stc .ctl .acts button{flex:1;height:40px}
.tabbar{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));position:fixed;left:0;right:0;bottom:0;z-index:40;height:68px;padding-bottom:env(safe-area-inset-bottom);
background:color-mix(in srgb,var(--bg) 88%,transparent);backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px);border-top:1px solid var(--line)}
.tabbar button{height:100%;border-radius:0;background:none;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:5px;font-size:12px;color:var(--t2)}
.tabbar button::before{content:'';width:22px;height:3px;border-radius:2px;background:transparent}
.tabbar button[aria-current]{color:var(--text)}.tabbar button[aria-current]::before{background:var(--c)}
}
/* On a phone the board name, address and signal no longer fit beside the title and the theme switch: they take their own line underneath. */
@media(max-width:560px){.tiles .tile.wide{flex-direction:column;align-items:stretch;gap:8px}}
@media(max-width:560px){.head{flex-wrap:wrap;row-gap:6px}.head b{white-space:nowrap}.thm{margin-left:auto}.head .more{order:3;flex-basis:100%;margin-left:0}}
@media(max-width:560px){.row{grid-template-columns:76px 40px 40px 1fr auto}.row .spd{display:none}}
/* 1.0: the page of the drawings. Flat panels on a near-black page, a glow behind the live bar in the colour of what it is showing, the state in large type, and each section a panel with an icon and one line of how it is. */
body{position:relative;min-height:100vh}
/* The bar's own picture behind the top of the page, as LEDs light a wall: its 25 colours drawn as a 25-pixel picture and stretched, which blends them as smoothly as a blur and costs next to nothing (a blur this size, redrawn as the colours fade, made the page lag). */
.glow{position:absolute;left:50%;top:40px;width:min(1100px,100%);height:560px;transform:translateX(-50%);opacity:.42;pointer-events:none;-webkit-mask:radial-gradient(closest-side,#000 30%,transparent);mask:radial-gradient(closest-side,#000 30%,transparent)}
/* The picture fills the whole area the fade covers: with a margin round it, its ends showed as straight edges where the fade had not yet reached nothing. */
.glow canvas{display:block;width:100%;height:100%}
/* On a phone the glow belongs to the Bar tab: the other tabs start with their own heading, and the pinned strip already shows the bar. */
@media(max-width:560px){body:not([data-tab=bar]) .glow{display:none}}
/* On a light page the colours are multiplied into it, so they tint it as they light the dark page, rather than whiten it. */
:root[data-theme=light] .glow{opacity:.5;mix-blend-mode:multiply}
@media(prefers-color-scheme:light){:root:not([data-theme=dark]) .glow{opacity:.5;mix-blend-mode:multiply}}
main{position:relative;padding:30px 20px 60px}
.card#now{background:none;border:0;border-radius:0;padding:0;overflow:visible}
.head{gap:10px}.head b{font-size:16px;font-weight:650}
.chip{background:none;border:1px solid var(--line);color:var(--t2);padding:3px 9px}
.cap{margin-left:auto;display:flex;align-items:center;height:30px;padding:0 2px;border-radius:999px;background:rgba(var(--ink),.03);border:1px solid var(--line);font-size:12px;font-weight:600;color:var(--t2);min-width:0}
.cap>span{display:flex;align-items:center;gap:7px;padding:0 11px;white-space:nowrap;font-variant-numeric:tabular-nums}
.cap .cb{color:var(--text);overflow:hidden;text-overflow:ellipsis;white-space:nowrap;max-width:min(260px,42vw)}
.bmren{flex:none;width:30px;height:30px;padding:0;display:grid;place-items:center;border:0;border-radius:9px;background:none;color:var(--t2);cursor:pointer}
.bmren:hover{background:rgba(var(--ink),.07);color:var(--text)}
.bmren svg{width:15px;height:15px;fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
.cap .sep{width:1px;height:14px;background:var(--line)}.cap [hidden]{display:none!important}
.capdot{width:7px;height:7px;border-radius:50%;background:#35D07F;box-shadow:0 0 8px rgba(53,208,127,.7)}
.capdot[data-s=warn]{background:#FFC83D;box-shadow:0 0 8px rgba(255,200,61,.6)}.capdot[data-s=bad]{background:#FF5A5A;box-shadow:0 0 8px rgba(255,90,90,.6)}
.sig{height:11px;margin:0}.sig i{width:3px}.sig i:nth-child(1){height:4px}.sig i:nth-child(2){height:6px}.sig i:nth-child(3){height:8px}.sig i:nth-child(4){height:11px}
.cap .thm{width:34px;height:26px;margin:0 2px 0 3px;background:none;color:var(--text)}.cap .thm svg{width:15px;height:15px}
/* The menu under the board's name: the other bars this one knows. */
.cap>*{flex:none}.cap>span.barm{position:relative;padding:0;flex:0 1 auto;min-width:0}
.barbtn{display:flex;align-items:center;gap:7px;height:24px;min-width:0;margin:0 1px;padding:0 10px;border:0;border-radius:999px;background:none;color:inherit;font:inherit;cursor:default}
.barbtn:hover{background:none}.barbtn.can{cursor:pointer}.barbtn.can:hover,.barbtn[aria-expanded=true]{background:rgba(var(--ink),.07)}
.cap .sep{transition:opacity .12s}.barm:has(.barbtn.can:hover)+.sep,.barm:has(.barbtn[aria-expanded=true])+.sep{opacity:0}
.barbtn .caret{width:9px;height:6px;fill:none;stroke:currentColor;stroke-width:1.6;stroke-linecap:round;stroke-linejoin:round;color:var(--t2);transition:transform .15s}.barbtn[aria-expanded=true] .caret{transform:rotate(180deg)}
.barpop{position:absolute;top:calc(100% + 8px);left:0;z-index:70;width:330px;max-width:calc(100vw - 32px);padding:6px;border-radius:18px;background:var(--card);border:1px solid var(--line);box-shadow:0 20px 50px rgba(0,0,0,.45);display:flex;flex-direction:column;gap:2px;white-space:normal;font-variant-numeric:normal}
.bmrow{display:flex;align-items:center;gap:6px;border-radius:12px}.bmrow:not(.me):hover{background:rgba(var(--ink),.06)}
.bmrow.me,.bmgo{flex:1;min-width:0;height:auto;min-height:50px;padding:6px 10px;display:flex;align-items:center;gap:11px;border:0;background:none;color:var(--text);text-align:left;font:inherit}
.bmgo{cursor:pointer;border-radius:12px}.bmgo:hover{background:none}
.bmrow .nm{flex:1;min-width:0;display:flex;flex-direction:column;gap:2px}.bmrow .nm b{font-size:14px;font-weight:600;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.bmrow .nm span{font-size:12px;font-weight:500;color:var(--t2)}
.bmrow .tick{width:16px;height:16px;flex:none;fill:none;stroke:var(--ct);stroke-width:2.4;stroke-linecap:round;stroke-linejoin:round}
.bdot{flex:none;width:8px;height:8px;border-radius:50%;background:#35D07F;box-shadow:0 0 8px rgba(53,208,127,.7)}.bdot.bad{background:#FF5A5A;box-shadow:0 0 8px rgba(255,90,90,.6)}.bdot.wait{background:var(--t3);box-shadow:none}
.bmforget{flex:none;height:30px;min-width:0;margin-right:6px;padding:0 10px;border-radius:9px;border:1px solid var(--line);background:none;color:var(--t2);font-size:12px;font-weight:600}.bmforget:hover{background:none;color:var(--text);border-color:var(--t3)}
.bmnone,.bmfoot{padding:10px 12px;font-size:13px;color:var(--t2);display:flex;align-items:center;gap:10px}.bmfoot{border-top:1px solid var(--line);margin-top:2px}.bmfoot .spin{width:13px;height:13px}
.kick{font-size:12px;letter-spacing:.14em;font-weight:600;color:var(--t2);text-transform:uppercase;margin-top:44px}
.hero{display:flex;align-items:baseline;gap:16px;flex-wrap:wrap;margin-top:8px}
.hero .big,.kick+.hero .big{margin:0;font-size:84px;line-height:1;font-weight:650;letter-spacing:-.03em}
#pct{font-size:34px;font-weight:600;color:var(--ct)}
.said{font-size:15px;color:var(--t2);margin-top:16px}
#now .bar{margin-top:28px;padding:18px;gap:6px;border-radius:26px;background:var(--card);border:1px solid var(--line)}
#now .bar i{height:40px;border-radius:5px;background:var(--off);color:transparent;box-shadow:0 0 14px -2px currentColor}
/* The panel under the bar: how bright it is and, where there is a choice, what it follows. */
.ctl{display:flex;flex-direction:column;gap:6px;margin-top:20px;padding:6px;border-radius:24px;background:var(--card);border:1px solid var(--line)}
/* Brightness: the row is the slider. The range input lies over all of it, unseen, and does the work; .brif is how far it is up. The input's thumb is next to nothing wide, so where it is pressed is where the fill ends. */
#brirow{--v:0;position:relative;display:flex;align-items:center;gap:14px;height:58px;padding:0 18px 0 15px;border-radius:18px;background:rgba(var(--ink),.045);overflow:hidden;touch-action:pan-y}#brirow:focus-within:has(input:focus-visible){outline:2px solid var(--ct);outline-offset:2px}
.brif{position:absolute;inset:0 auto 0 0;width:calc(100%*var(--v));background:linear-gradient(90deg,color-mix(in srgb,var(--ct) 9%,transparent),color-mix(in srgb,var(--ct) 30%,transparent));transition:background .4s}
#brirow input{position:absolute;inset:0;width:100%;height:100%;margin:0;opacity:0;cursor:ew-resize;-webkit-appearance:none;appearance:none}@media(pointer:coarse){#brirow #bri{pointer-events:none}}#bri::-webkit-slider-thumb{-webkit-appearance:none;width:2px;height:62px}#bri::-moz-range-thumb{width:2px;height:62px;border:0}
#brirow>svg{position:relative;width:20px;height:20px;flex:none;fill:none;stroke:var(--ct);stroke-width:1.9;stroke-linecap:round;pointer-events:none}#brirow label{position:relative;flex:1;font-size:15px;font-weight:600;color:var(--text);pointer-events:none}#briv{position:relative;font-size:15px;font-weight:650;color:var(--text);font-variant-numeric:tabular-nums;pointer-events:none}
/* What the bar follows: two halves, the one in use lit in the bar's own colour. */
#moderow{display:grid;grid-template-columns:1fr 1fr;gap:6px}#moderow[hidden]{display:none}
#moderow button{display:flex;align-items:center;gap:14px;min-width:0;height:auto;min-height:62px;padding:10px 14px;border-radius:18px;background:none;border:1px solid transparent;color:var(--t2);text-align:left}#moderow button:hover{background:rgba(var(--ink),.04)}
.mi{flex:none;width:40px;height:40px;border-radius:13px;display:grid;place-items:center;background:rgba(var(--ink),.05);color:var(--t2)}.mi svg{width:20px;height:20px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
.mt{min-width:0;display:flex;flex-direction:column;gap:2px}.mt b{font-size:15px;font-weight:600}.mt span{font-size:13px;font-weight:400;color:var(--t2)}
#moderow [aria-checked=true]{color:var(--text);background:color-mix(in srgb,var(--ct) 11%,transparent);border-color:color-mix(in srgb,var(--ct) 42%,var(--line))}#moderow [aria-checked=true] .mi{color:var(--ct);background:color-mix(in srgb,var(--ct) 18%,transparent)}
.seg{display:flex;gap:6px;padding:5px;border-radius:16px;background:var(--card);border:1px solid var(--line)}
.seg button{height:40px;padding:0 18px;border-radius:12px;background:transparent;color:var(--t2);font-size:14px;font-weight:600}
.seg button:hover{background:rgba(var(--ink),.06)}
.seg button.go,.seg button[aria-checked=true]{background:var(--text);color:var(--bg)}
#mic{padding:0 4px;margin-top:10px}body:not(.music) #mic{display:none}
.stat{grid-template-columns:repeat(auto-fit,minmax(180px,1fr))}
.st{min-height:86px;gap:5px;padding:16px 18px;border-radius:20px;background:var(--card);border:1px solid var(--line)}
.st:hover{background:rgba(var(--ink),.04)}
.st .l{font-size:11px;letter-spacing:.14em;color:var(--t2)}
/* Each tile carries the icon of the section it opens. */
.st .l{display:flex;align-items:center;gap:7px}.st .l svg{flex:none;width:16px;height:16px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round;color:var(--ct)}.st .v{font-size:16px}.st .s{font-size:13px;color:var(--t2)}.st .s:empty{display:none}
details.card{padding:0;border-radius:22px;background:var(--card);border:1px solid var(--line)}
details.card[open]{padding-bottom:22px}
details.card>:not(summary){margin-left:22px;margin-right:22px}
details.card>summary{min-height:72px;margin:0;padding:0 18px;gap:14px}
details.card[open]>summary{margin-bottom:4px}
details.card>summary .ic{flex:none;width:38px;height:38px;border-radius:12px;background:rgba(var(--ink),.04);border:1px solid var(--line);display:grid;place-items:center;color:var(--text)}
details.card[open]>summary .ic{color:var(--ct)}
.ic svg,.tabbar svg{width:19px;height:19px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
details.card>summary .tt{flex:1;min-width:0;display:flex;flex-direction:column;gap:2px}
details.card>summary h2{font-size:15px;font-weight:650;letter-spacing:0;text-transform:none;color:var(--text)}
details.card>summary .sum{font-size:13px;color:var(--t2)}
details.card>summary .chev{width:34px;height:34px;background:none;border:1px solid var(--line)}
details.card>summary .chev::before{border-color:var(--t2)}
details.card>summary:hover .chev{background:rgba(var(--ink),.06)}
.ptitle,.setlist{display:none}
.tabbar svg{width:56px;height:30px;padding:5px 0;border-radius:999px}
/* A phone: four tabs, each its own screen. Bar is the live bar and the tiles; Looks and Add-ons are their sections; Settings is a list that opens the rest one at a time. */
@media(max-width:560px){
main{padding:22px 16px 110px}
.cap .ipsep,.cap .ip,.cap .sigw{display:none}
.head{flex-wrap:nowrap}#fw{white-space:nowrap}.cap>span{padding:0 9px}
.kick{margin-top:34px}
.hero .big,.kick+.hero .big{font-size:56px}#pct{font-size:26px}
#now .bar{margin-top:22px;padding:14px;gap:4px;border-radius:22px}#now .bar i{height:36px;border-radius:4px}
.ctl{margin-top:18px;border-radius:22px}#brirow{height:52px;padding:0 15px 0 13px;gap:11px;border-radius:16px}
.ml{display:none}
#moderow button{min-height:50px;gap:9px;padding:0 10px;border-radius:16px;justify-content:center}.mi,#moderow [aria-checked=true] .mi{width:auto;height:auto;background:none}.mi svg{width:18px;height:18px}.mt span{display:none}.mt b{font-size:clamp(13px,3.9vw,14.5px);white-space:nowrap}
.stat{grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}
.st{min-height:78px}.st .l{font-size:13px;letter-spacing:0;text-transform:none;font-weight:500}.st .l svg{width:17px;height:17px}.st .v{font-size:17px}.st .s{display:none}
body:not([data-tab=bar]) #now,body:not([data-tab=bar]) .stat{display:none}
main>details.card:not(.shown){display:none}
details.card.shown{background:none;border:0;border-radius:0;padding:0}
details.card.shown>summary{display:none}
details.card.shown>:not(summary){margin-left:0;margin-right:0}
body:not([data-tab=bar]) .ptitle{display:block;padding:12px 4px 4px}
.ptitle h1{margin:0;font-size:34px;font-weight:700;letter-spacing:-.02em}.ptitle .sub{font-size:15px;color:var(--t2);margin-top:4px}
.back{height:32px;padding:0;background:none;color:var(--ct);font-size:15px;font-weight:600}.back::before{content:'\2039  '}.back:hover{background:none}
body[data-tab=settings]:not(.insub) .setlist{display:block}
.setlist h2{margin:22px 4px 10px;color:var(--t2);letter-spacing:.14em}
.setlist .grp{border-radius:18px;background:var(--card);border:1px solid var(--line);overflow:hidden}
.setlist button{width:100%;height:56px;display:flex;align-items:center;gap:10px;padding:0 16px;border-radius:0;background:none;border-top:1px solid var(--line);font-size:16px;text-align:left}
.setlist button:first-child{border-top:0}.setlist button{gap:14px;padding-left:12px}.setlist .ic{flex:none;width:32px;height:32px;border-radius:10px;background:rgba(var(--ink),.05);border:1px solid var(--line);display:grid;place-items:center;color:var(--ct)}.setlist .ic svg{width:17px;height:17px}.setlist button:hover{background:rgba(var(--ink),.04)}
.setlist .v{margin-left:auto;min-width:0;overflow:hidden;text-overflow:ellipsis;color:var(--t2);font-size:15px}
.setlist button::after{content:'';flex:none;width:7px;height:7px;margin:0 2px 0 4px;border-right:2px solid var(--t2);border-top:2px solid var(--t2);transform:rotate(45deg)}
.tabbar{height:auto;padding:8px 6px calc(8px + env(safe-area-inset-bottom));background:color-mix(in srgb,var(--bg) 92%,transparent)}
.tabbar button{gap:4px;font-weight:600}.tabbar button::before{display:none}
.tabbar button[aria-current]{color:var(--text)}.tabbar button[aria-current] svg{color:var(--ct);background:color-mix(in srgb,var(--c) 20%,transparent)}
}
/* 1.0 Looks: ready-made looks, then a row per state. On a computer a row opens in place; on a phone it is a list, and a state opens as a screen of its own. */
.lkhead{display:flex;align-items:baseline;gap:12px;flex-wrap:wrap;margin-top:6px}.lkhead b{font-size:15px;font-weight:650}.lkhead span{font-size:13px;color:var(--t2)}
#presets{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:10px;margin-top:12px;margin-bottom:22px}
.pre{display:flex;align-items:center;gap:12px;padding:14px 16px;border-radius:16px;background:var(--bg);border:1px solid var(--line);min-width:0}
.pre .pn{flex:1;min-width:0;display:flex;flex-direction:column;gap:9px}.pre b{font-size:15px;font-weight:600}
.pd{display:flex;gap:5px}.pd i{width:14px;height:6px;border-radius:3px}
.pre button{flex:none;height:34px;padding:0 12px;border-radius:10px;border:1px solid var(--line);background:none;font-weight:600}
.msg button{height:28px;margin-left:6px;padding:0 12px;border-radius:9px;border:1px solid var(--line);background:none;font-size:12.5px;font-weight:600}
#rows{display:block;margin-top:12px;border-radius:18px;background:var(--bg);border:1px solid var(--line);overflow:hidden}
.str{border-top:1px solid var(--line)}.str:first-child{border-top:0}.str.open{background:rgba(var(--ink),.025)}
.strh{display:flex;align-items:center;gap:16px;padding:0 14px 0 16px}
.swt{position:relative;flex:none;display:inline-flex;align-items:center;gap:12px;cursor:pointer}
.swt input{position:absolute;inset:0;width:100%;height:100%;margin:0;opacity:0;cursor:pointer}
.swt i{position:relative;width:38px;height:22px;border-radius:999px;background:#2A2F3A;transition:background .2s}
.swt i::after{content:'';position:absolute;top:2px;left:2px;width:18px;height:18px;border-radius:50%;background:#fff;transition:transform .2s}
.swt input:checked+i{background:#3BA3FF}.swt input:checked+i::after{transform:translateX(16px)}
.swt input:focus-visible+i{outline:2px solid var(--text);outline-offset:2px}
.swl{display:none}
.nmb{flex:1;min-width:0;height:auto;min-height:62px;padding:0;border-radius:0;background:none;display:flex;align-items:center;gap:16px;text-align:left;white-space:normal}
.nmb:hover{background:none}
.sq{display:none}
.nm{flex:1;min-width:0;display:flex;flex-direction:column;gap:2px}.nm b{font-size:15px;font-weight:600}.ds{font-size:13px;color:var(--t2)}
.str.off .nm b{color:var(--t2)}
.strh .sw{flex:none;display:grid;grid-template-columns:repeat(25,5px);gap:2px;height:7px;margin:0}.strh .sw i{border-radius:1.5px}
.str.off .strh .sw{opacity:.35}
.dots{flex:none;display:flex;gap:6px}.dots i{width:14px;height:14px;border-radius:50%;border:1px solid var(--line)}
.exp{flex:none;width:34px;height:34px;border-radius:50%;border:1px solid var(--line);display:grid;place-items:center}
.exp::before{content:'';width:6px;height:6px;border-right:2px solid var(--t2);border-bottom:2px solid var(--t2);transform:translateY(-2px) rotate(45deg)}
.str.open .exp::before{transform:translateY(2px) rotate(-135deg)}
.strb{padding:4px 16px 18px}
.fields{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:16px}
.f{display:flex;flex-direction:column;gap:8px;min-width:0}.fl{font-size:12.5px;font-weight:600;color:var(--t2)}
.cf{position:relative;display:flex;align-items:center;gap:10px;height:40px;padding:0 12px;border-radius:12px;border:1px solid var(--line);background:var(--bg);cursor:pointer}
.cf input{position:absolute;inset:0;width:100%;height:100%;opacity:0;cursor:pointer}
.cf i{flex:none;width:22px;height:22px;border-radius:50%;border:1px solid var(--line)}
.cf .hx{font-size:13.5px;font-weight:600;font-variant-numeric:tabular-nums}.cfd{display:none}
.cf.unset i,.dots i.unset{background:none;border:1.5px dashed var(--t3)}.c2x{position:relative;z-index:1;margin-left:auto;flex:none;height:28px;padding:0 10px;border-radius:9px;border:1px solid var(--line);background:var(--bg);color:var(--t2);font-size:12px;font-weight:600;cursor:pointer}.c2x:hover{color:var(--text);background:rgba(128,128,128,.14)}
.ledstep{flex:none;display:flex;align-items:center;height:40px;border-radius:12px;background:var(--bg);border:1px solid var(--line);overflow:hidden}.ledstep button{width:40px;height:100%;padding:0;border:0;border-radius:0;background:none;color:var(--text);font-size:18px;font-weight:500;line-height:1}.ledstep button:hover{background:rgba(128,128,128,.14)}.setrows .ledstep input[type=text]{flex:none;width:56px;max-width:none;height:100%;min-width:0;padding:0;margin:0;text-align:center;font-size:16px;font-weight:650;font-variant-numeric:tabular-nums;border:0;border-left:1px solid var(--line);border-right:1px solid var(--line);border-radius:0;background:none;color:var(--text);box-shadow:none}.ledstep:focus-within{border-color:var(--t3)}.setrows .ledstep input[type=text]:focus{outline:0}.ledstep button:focus-visible{outline:2px solid var(--text);outline-offset:-3px}
.suaddr{margin-top:12px;padding:14px;gap:12px}.suaddr p{margin:0 2px;font-size:14px;line-height:1.45;color:var(--t2)}.suaddr p b{color:var(--text);font-weight:600}.suaddrin{display:flex;align-items:center;height:46px;padding:0 16px;border-radius:14px;background:var(--card);border:1px solid var(--line);transition:border-color .15s}.suaddrin:focus-within{border-color:var(--c)}.suaddrin input{flex:1;min-width:0;height:100%;padding:0;border:0;background:none;box-shadow:none;outline:none;font-size:15px;font-weight:600;color:var(--text)}.suaddrin span{flex:none;font-size:15px;color:var(--t3)}
#toast{position:fixed;left:50%;bottom:24px;transform:translateX(-50%);z-index:60;max-width:min(520px,calc(100% - 32px));padding:12px 16px;border-radius:14px;background:var(--card);border:1px solid var(--line);color:var(--text);box-shadow:0 8px 30px rgba(0,0,0,.35);font-size:14.5px}#toast[hidden]{display:none}@media(max-width:560px){#toast{bottom:84px}}
.mspd{display:flex;align-items:center;gap:12px;flex:0 1 260px}.mspd input{flex:1;min-width:0}.mspd b{min-width:28px;text-align:right;font-variant-numeric:tabular-nums}
.mst{cursor:pointer}.mst input{position:absolute;opacity:0;pointer-events:none}.mps{flex:none;display:grid;grid-template-columns:repeat(25,5px);gap:2px;height:7px}.mps i{border-radius:1.5px;background:var(--off)}.mchk{flex:none;width:22px;height:22px;border-radius:50%;border:1.5px solid var(--line);display:grid;place-items:center}.mst input:checked~.mchk{border-color:var(--acc,#3b82f6);background:var(--acc,#3b82f6)}.mst input:checked~.mchk::after{content:"";width:8px;height:8px;border-radius:50%;background:#fff}.mst input:focus-visible~.mchk{outline:2px solid var(--acc,#3b82f6);outline-offset:2px}@media(max-width:560px){.mps{grid-template-columns:repeat(25,3px)}}
.mown{display:flex;gap:8px;flex-wrap:wrap;justify-content:flex-end}.mcf{position:relative;display:flex;align-items:center;gap:10px;height:40px;padding:0 12px;border-radius:12px;border:1px solid var(--line);background:var(--bg);cursor:pointer}.mcf input{position:absolute;inset:0;width:100%;height:100%;opacity:0;cursor:pointer}.mcf i{flex:none;width:22px;height:22px;border-radius:50%;border:1px solid var(--line)}.mcf .hx{font-size:13.5px;font-weight:600;font-variant-numeric:tabular-nums}.mlv{display:flex;align-items:center;gap:10px;flex:none}.mlvt{width:72px;height:6px;border-radius:3px;background:var(--line);overflow:hidden}.mlvt i{display:block;height:100%;width:0;border-radius:3px;background:linear-gradient(90deg,#3b82f6,#22c55e,#eab308,#ef4444);transition:width .3s}#mic{font-size:13.5px;font-weight:600;color:var(--t2);font-variant-numeric:tabular-nums;white-space:nowrap}
.f select{height:40px;border-radius:12px;background-color:var(--bg)}.fx .chips{display:none}
.rng{display:flex;align-items:center;gap:12px;height:40px}.rng input{flex:1;min-width:0;accent-color:#3BA3FF}.rng b{min-width:42px;text-align:right;font-size:13.5px}
.lrows{display:none}
.sfoot{display:flex;align-items:center;gap:10px;flex-wrap:wrap;margin-top:18px}.sfoot .stnote{flex:1;min-width:200px;font-size:13px;color:var(--t2)}
.sfoot button{height:40px;padding:0 18px;border-radius:12px;font-weight:600}
.sfoot select.copy{width:auto;height:40px;border-radius:12px;border:1px solid var(--line);background-color:transparent;font-weight:600}
/* The live strip, pinned to the top of the window once the page has scrolled past it. On a phone it is always there on the tabs that do not have the strip itself. */
.pin{position:fixed;top:0;left:0;right:0;z-index:45;display:flex;align-items:center;gap:14px;padding:10px max(20px,calc(50% - 410px));background:color-mix(in srgb,var(--bg) 88%,transparent);backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px);border-bottom:1px solid var(--line)}
.pin b{font-size:15px;font-weight:650;text-transform:capitalize}.pin #pinpct{font-size:15px;font-weight:600;color:var(--ct)}
.pbar{flex:1;display:grid;grid-template-columns:repeat(25,minmax(0,1fr));gap:3px;padding:6px;border-radius:12px;background:var(--card);border:1px solid var(--line)}
.pbar i{height:12px;border-radius:3px;background:var(--off);color:transparent;box-shadow:0 0 8px -2px currentColor}
.pin button{height:32px;padding:0 12px;border-radius:10px;border:1px solid var(--line);background:none;font-weight:600}
@media(max-width:560px){
.pin{gap:10px;padding:8px 16px;padding-top:calc(8px + env(safe-area-inset-top))}.pin b,.pin #pinpct{font-size:14px}.pin .pbar{gap:2px;padding:5px;border-radius:10px}.pin .pbar i{height:10px;border-radius:2px}
body.pinned main{padding-top:68px}body.pinned .pin button{display:none}
#presets{grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}.pre{padding:10px 10px 10px 12px;gap:8px}.pd{gap:3px}.pd i{width:10px}.pre button{height:30px;padding:0 10px;font-size:12px}
#rows{display:flex;flex-direction:column;gap:8px;background:none;border:0;border-radius:0;overflow:visible}
.str,.str:first-child{border:1px solid var(--line);border-radius:18px;background:var(--card)}
.strh{padding:0 14px 0 8px}.strh .swt,.strh .sw,.dots{display:none}
.nmb{min-height:58px;gap:14px}.sq{display:block;flex:none;width:42px;height:42px;border-radius:12px}.nm b{font-size:16px}
.str.off .sq{opacity:.35}
.exp{width:16px;border:0}.exp::before,.str.open .exp::before{transform:rotate(-45deg)}
body.instate #presets,body.instate #fold-looks>.lkhead,body.instate .str:not(.open){display:none}
body.instate .str.open{border:0;background:none}
body.instate .str.open .strh{flex-wrap:wrap;padding:0;gap:16px}
body.instate .str.open .nmb{order:-1;flex-basis:100%;pointer-events:none}
body.instate .str.open .nmb>:not(.sw){display:none}
body.instate .str.open .strh .sw{display:grid;flex:1;grid-template-columns:repeat(25,minmax(0,1fr));gap:3px;height:auto;padding:14px;border-radius:20px;background:var(--card);border:1px solid var(--line)}
body.instate .str.open .strh .sw i{height:30px;border-radius:4px}
body.instate .str.open .swt{display:inline-flex}
body.instate .str.open .strb{padding:18px 0 0}
.strb .fields{grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}.strb .fields .f:nth-child(n+3){grid-column:1/-1}
.strb .fields .f:nth-child(-n+2) .fl{display:none}
.cf{height:64px;border-radius:16px;background:var(--card);padding:0 14px;gap:12px}.cf i{width:34px;height:34px}.cf .hx{display:none}
.cfd{display:flex;flex-direction:column;gap:2px;min-width:0}.cf{padding:0 12px;gap:10px}.cf i{width:30px;height:30px}.cfd b{white-space:nowrap}.cfd span{line-height:1.3}.c2x{position:absolute;top:10px;left:5px;width:20px;height:20px;margin:0;padding:0;border-radius:50%;font-size:0;background:var(--card);box-shadow:0 1px 4px rgba(0,0,0,.4)}.c2x::after{content:'';position:absolute;inset:-10px}.c2x::before{content:'\00d7';display:block;font-size:14px;line-height:18px;color:var(--text)}.cfd b{font-size:14px;font-weight:600}.cfd span{font-size:12px;color:var(--t2)}
.fx .chips{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px}
.chips button{height:44px;border-radius:12px;border:1px solid var(--line);background:var(--card);font-size:14px;font-weight:600;text-transform:capitalize}
.chips button[aria-pressed=true]{background:var(--text);color:var(--bg)}.chips .all{border-style:dashed;background:none;text-transform:none}
.fx select{display:none}.fx.showall select{display:block}
.strb .fields .f:nth-child(n+5){display:none}.strb .fields .f:nth-child(4){flex-direction:row;align-items:center;gap:14px}.strb .fields .f:nth-child(4) .fl{font-size:14px;font-weight:500;width:76px;white-space:nowrap}.rng{flex:1}
.sq{box-shadow:0 0 18px -6px currentColor}
body:not([data-tab=bar]) .ptitle{position:relative}.ptitle .swt{position:absolute;right:4px;top:58px}body.instate .swl{display:none}
.lrows{display:block;margin-top:16px;border-radius:16px;background:var(--card);border:1px solid var(--line);overflow:hidden}
.lrow{position:relative;display:flex;align-items:center;gap:10px;height:52px;padding:0 14px;border-top:1px solid var(--line);font-size:15px}.lrow:first-child{border-top:0}
.lrow b{margin-left:auto;font-size:14px;font-weight:500;color:var(--t2)}.lrow::after{content:'';width:6px;height:6px;border-right:2px solid var(--t2);border-top:2px solid var(--t2);transform:rotate(45deg)}
.lrow select{position:absolute;inset:0;width:100%;height:100%;opacity:0;cursor:pointer}
.sfoot{margin-top:16px;flex-direction:column;align-items:stretch}.sfoot .stnote{display:none}.sfoot .try{order:-1;height:52px;border-radius:16px;font-size:15px}.sfoot select.copy{width:100%;height:44px}
}
/* Kinds of error, inside the Error row. */
.kinds{margin-top:18px}.klist{margin-top:12px;border-radius:14px;border:1px solid var(--line);overflow:hidden}
.krow{display:flex;align-items:center;gap:14px;min-height:58px;padding:6px 12px;border-top:1px solid var(--line)}.krow:first-child{border-top:0}
.kic{flex:none;width:30px;height:30px;border-radius:9px;border:1px solid var(--line);display:grid;place-items:center;color:var(--t2)}
.kic svg{width:16px;height:16px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
.krow .nm b{font-size:14px}.krow .ds{font-size:12.5px}
.krow .sw{flex:none;display:grid;grid-template-columns:repeat(25,4px);gap:2px;height:7px;margin:0}.krow .sw i{border-radius:1.5px}
.kc{position:relative;flex:none;width:18px;height:18px}.kc input{position:absolute;inset:0;width:100%;height:100%;opacity:0;cursor:pointer}.kc i{position:absolute;inset:0;border-radius:50%;border:1px solid var(--line)}
.kfx{flex:none;width:140px;height:36px;border-radius:10px}
.kuse{display:none;margin-left:auto;font-size:12.5px;color:var(--t2)}
.krow.off .sw,.krow.off .kc,.krow.off .kfx{display:none}.krow.off .kuse{display:block}.krow.off .nm b{color:var(--t2)}
.knote{margin-top:10px;font-size:12.5px;color:var(--t2)}
.sfoot select.trykind{width:auto;height:40px;border-radius:12px;border:1px solid var(--line);background-color:transparent;font-weight:600}
@media(max-width:560px){.krow{flex-wrap:wrap;gap:10px 12px;padding:10px 12px}.krow .sw{flex:1 1 calc(100% - 52px);margin-left:52px;grid-template-columns:repeat(25,minmax(0,1fr));gap:3px;height:8px}.krow .nm{flex-basis:calc(100% - 110px)}.krow .kc{margin-left:52px}.krow .kfx{flex:1;width:auto}
.krow.off .kuse{margin-left:52px}.sfoot select.trykind{width:100%;height:44px}}
/* The Printer section: the paired printer first, then the connection, then what happens after a print. */
.prcard{display:flex;align-items:center;gap:14px;padding:14px 16px;border-radius:16px;background:var(--bg);border:1px solid var(--line)}
.prhint{margin:10px 0 14px;padding:12px 14px;border-radius:14px;border:1px solid var(--line);font-size:13px;line-height:1.5;color:var(--t2)}.prhint b{color:var(--text)}
.prcard .kic{width:42px;height:42px;border-radius:12px;color:var(--text)}.prcard .kic svg{width:20px;height:20px}.prcard .nm b{font-size:17px}
.prcard .capdot{flex:none}.prcard .capdot[data-s=""]{display:none}
.prstats{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:10px;margin:10px 0 22px}.prstats:empty{display:none}
/* With no figures to show, the heading keeps the gap they would have left above it. */
#fold-printer .prstats:empty~.lkhead{margin-top:22px}
.pst{display:flex;flex-direction:column;gap:4px;min-width:0;padding:12px 14px;border-radius:14px;background:var(--bg);border:1px solid var(--line)}
.pst span{font-size:11px;letter-spacing:.12em;text-transform:uppercase;font-weight:600;color:var(--t2)}
.pst b{display:flex;align-items:center;gap:7px;min-width:0;overflow:hidden;white-space:nowrap;text-overflow:ellipsis;font-size:14.5px;font-weight:600}
.pst i{flex:none;width:12px;height:12px;border-radius:50%;border:1px solid var(--line)}
.prf{margin-top:12px}.prf input,.prf select{height:40px;border-radius:12px;background-color:var(--bg)}
.unit{display:flex;align-items:center;gap:8px;max-width:220px}.unit input{flex:1;min-width:0}.unit em{font-style:normal;font-size:13px;color:var(--t2)}
.prf .f button{align-self:flex-start;height:40px;padding:0 18px;border-radius:12px;font-weight:600}
#fold-printer .sfoot{margin-top:14px;margin-bottom:22px}#fold-printer .lkhead{margin-top:0}
.prsw{margin-top:16px}.srow2{display:flex;align-items:center;gap:14px;min-height:60px;padding:8px 14px;border-top:1px solid var(--line);cursor:pointer}.srow2:first-child{border-top:0}
.sfoot{flex-wrap:nowrap}.sfoot .stnote{min-width:0}
@media(max-width:560px){.prstats{grid-template-columns:repeat(2,minmax(0,1fr))}.prf{grid-template-columns:minmax(0,1fr)}.sfoot{flex-wrap:wrap}#fold-printer .sfoot{flex-direction:row}#fold-printer .sfoot button{flex:1}}
/* A switch drawn on a button, for settings that save the moment they change. */
.hab{grid-template-columns:repeat(6,minmax(0,1fr))}.hab .f:nth-child(1){grid-column:span 4}.hab .f:nth-child(2){grid-column:span 2}.hab .f:nth-child(n+3){grid-column:span 2}
#fold-ha .sfoot{margin-top:14px;margin-bottom:22px}
@media(max-width:560px){.hab{grid-template-columns:minmax(0,1fr)}.hab .f:nth-child(n){grid-column:auto}#fold-ha .sfoot{flex-direction:row}#fold-ha .sfoot button{flex:1}}
/* Every dropdown has the same arrow, drawn here rather than left to the browser, with the same gap from the edge. */
select{-webkit-appearance:none;-moz-appearance:none;appearance:none;padding-right:42px;background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23A9B2C1' stroke-width='2.4' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='m6 9 6 6 6-6'/%3E%3C/svg%3E");background-repeat:no-repeat;background-position:right 14px center;background-size:16px 16px}
/* The Firmware section. */
#fold-fw .prcard button{flex:none;height:40px;padding:0 18px;border-radius:12px;font-weight:600}
.fwst{grid-template-columns:repeat(2,minmax(0,1fr));margin-bottom:12px}.fwst .pst b{white-space:normal;font-size:14px;line-height:1.35}.fwst .pst em{font-style:normal;font-weight:500;color:var(--t2);font-size:12.5px}
.fwb{grid-template-columns:minmax(0,320px) auto;justify-content:start}
.fzrow{display:flex;gap:10px;margin-top:12px;align-items:center}.fzrow>button{flex:none;height:38px;padding:0 16px;border-radius:12px;font-weight:600}
.fzone{position:relative;flex:1;min-width:0;display:flex;align-items:center;gap:10px;height:38px;padding:0 12px 0 6px;border-radius:12px;border:1px dashed var(--line);background:var(--bg);cursor:pointer}
.fzone .nm{flex-direction:row;align-items:baseline;gap:8px}.fzone .nm b,.fzone .nm .ds{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.fzone .nm b{flex:none;max-width:70%}
.fzone:hover,.fzone.over{border-color:var(--t2)}.fzone input{position:absolute;inset:0;opacity:0;cursor:pointer;width:100%}
.fzic{flex:none;width:28px;height:28px;border-radius:8px;border:1px solid var(--line);display:grid;place-items:center;color:var(--t2)}.fzic svg{width:15px;height:15px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
.fwact .srow2{cursor:default}.btns{flex:none;display:flex;gap:8px;margin-left:auto}.btns button{height:38px;padding:0 16px;border-radius:12px;font-weight:600;white-space:nowrap}
.warnb{color:#FF6B6B}
@media(max-width:560px){.fwst{grid-template-columns:minmax(0,1fr)}.fwb{grid-template-columns:minmax(0,1fr) auto}#fold-fw .prcard{flex-wrap:wrap}#fold-fw .prcard .nm{flex-basis:calc(100% - 60px)}#fold-fw .prcard button{flex:1}
.fzrow{flex-direction:column;align-items:stretch}.fzrow>button,.fzrow>.fzone{flex:none;height:44px}.fwact .srow2{flex-wrap:wrap;gap:10px}.btns{width:100%;flex-wrap:wrap}.btns button{flex:1 1 140px}}
/* The Wi-Fi section. */
#fold-wifi .prcard{margin-top:12px}#fold-wifi .prcard:first-child{margin-top:0}#fold-wifi .prcard button{flex:none;height:40px;padding:0 18px;border-radius:12px;font-weight:600}
.wfj{grid-template-columns:repeat(2,minmax(0,1fr))}#fold-wifi .sfoot{margin-top:14px;margin-bottom:22px}#fold-wifi .msg:empty{display:none}
.unit.wide{max-width:none}#hosthint a{color:var(--text)}
@media(max-width:560px){.wfj{grid-template-columns:minmax(0,1fr)}#fold-wifi .sfoot{flex-direction:row}#fold-wifi .sfoot button{flex:1}}
/* The ready-made look in use. */
.pre{transition:border-color .2s,box-shadow .2s}.pre.on{border-color:#3BA3FF;box-shadow:0 0 0 1px #3BA3FF inset}
.pa{flex:none;display:flex;align-items:center;gap:8px}
.inuse{display:inline-flex;align-items:center;gap:4px;height:20px;padding:0 8px 0 6px;border-radius:999px;background:rgba(59,163,255,.16);color:#7CC4FF;font-size:11.5px;font-weight:600;white-space:nowrap}.premsg{display:flex;align-items:center;gap:12px;margin:10px 0 0;padding:8px 8px 8px 14px;border-radius:12px;background:rgba(59,163,255,.08);border:1px solid rgba(59,163,255,.25);font-size:13px}.premsg[hidden]{display:none}.premsg span{flex:1;min-width:0}.premsg button{flex:none;height:32px;padding:0 14px;border-radius:10px;font-weight:600}
.inuse svg{width:12px;height:12px;fill:none;stroke:currentColor;stroke-width:2.6;stroke-linecap:round;stroke-linejoin:round}

/* Networks the bar found, as a list. */
.netlist{margin-top:12px;border-radius:14px;border:1px solid var(--line);background:var(--bg);overflow:hidden}
.netlist .rows{max-height:340px;overflow-y:auto}
.netempty{display:flex;align-items:center;gap:14px;padding:14px 16px}.netempty button{flex:none;height:38px;padding:0 18px;border-radius:12px;font-weight:600}
.nethead{display:flex;align-items:center;gap:10px;padding:10px 16px;border-bottom:1px solid var(--line);font-size:12.5px;color:var(--t2)}.nethead span{flex:1}
.nethead button{height:30px;padding:0 12px;border-radius:9px;font-size:12.5px;font-weight:600}
.netrow{display:flex;align-items:center;gap:14px;width:100%;min-height:56px;padding:8px 16px;border:0;border-top:1px solid var(--line);border-radius:0;background:none;text-align:left;color:var(--text);font:inherit;cursor:pointer}
.netrow:first-child{border-top:0}.netrow:hover{background:rgba(var(--ink),.04)}
.netrow.sel{background:rgba(59,163,255,.10);box-shadow:inset 3px 0 0 #3BA3FF}
.netrow .nm{flex:1;min-width:0}.netrow .nm b{display:block;overflow:hidden;white-space:nowrap;text-overflow:ellipsis;font-size:14.5px;font-weight:600}.netrow .ds{font-size:12.5px}
.bars{flex:none;display:flex;align-items:flex-end;gap:2px;width:20px;height:16px}.bars i{flex:1;border-radius:1.5px;background:rgba(var(--ink),.16)}
.bars i:nth-child(1){height:30%}.bars i:nth-child(2){height:55%}.bars i:nth-child(3){height:78%}.bars i:nth-child(4){height:100%}
.bars i.on{background:var(--text)}.netrow.sel .bars i.on{background:#7CC4FF}
.netlock{flex:none;width:15px;height:15px;fill:none;stroke:var(--t2);stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
.nettag{flex:none;height:22px;padding:0 9px;border-radius:999px;background:rgba(53,208,127,.14);color:#5FE39C;font-size:11.5px;font-weight:600;display:inline-flex;align-items:center}
.netbusy{display:flex;align-items:center;gap:12px;padding:16px;color:var(--t2);font-size:13px}
.spin{flex:none;width:16px;height:16px;border-radius:50%;border:2px solid rgba(var(--ink),.18);border-top-color:var(--text);animation:spin .8s linear infinite}@keyframes spin{to{transform:rotate(360deg)}}
@media(max-width:560px){.netempty{flex-wrap:wrap}.netempty button{width:100%;height:44px}.netlist .rows{max-height:none}}
/* Other bars. */
.grrow{cursor:default}.grrow .nm b{font-size:14.5px}.grrow button{flex:none;height:34px;padding:0 16px;border-radius:12px;font-weight:600}
.grtag{flex:none;height:24px;padding:0 10px;border-radius:999px;font-size:11.5px;font-weight:600;display:inline-flex;align-items:center;background:rgba(53,208,127,.14);color:#5FE39C}
.grtag.wait{background:rgba(255,200,61,.14);color:#FFC83D}
#grmembers:empty{display:none}#grmembers{margin-top:12px}
#flrows label:first-child{border-top:1px solid var(--line)}#fold-group .knote{margin-top:14px}#fold-group .sfoot{margin-top:14px}
/* What linking shares, as rows like the rest of Settings, with Unlink as the last row. */
.grshare .srow2>button{flex:none;height:34px;padding:0 16px;border-radius:12px;font-weight:600}#grmsg:empty{display:none}
/* On a phone a box beside its button takes what room is left, so the button stays inside the card. */
/* A password box shares its row with the button that saves the form (Save and join, the hotspot's Save), so no row is left holding only a button. */
.setrows .inb>input[type=password],.setrows .inb>input[type=text]{width:220px;max-width:none}
/* Unpair belongs to the printer, so it sits on the printer's own card. */
.prcard>button,#prfound .srow2>button{flex:none;height:34px;padding:0 16px;border-radius:12px;font-weight:600}
/* A heading that follows a list keeps clear of it. */
.klist+.lkhead,.klist+.msg+.lkhead,#fold-printer .klist+.lkhead{margin-top:22px}
/* First set-up guide: a screen of its own over the page; a card on a computer, the whole width on a phone. */
.su{position:fixed;inset:0;z-index:60;overflow:auto;background:var(--bg);padding:28px 16px 48px}
/* The page's own glow, moved in here while the guide is open, so it follows the bar as it does on the Bar tab. */
body .su .glow{display:block;position:fixed}
body.insu{overflow:hidden}
.sutop{position:relative;max-width:820px;margin:0 auto;display:flex;align-items:center;gap:10px}.sutop .sufirst{margin-left:auto;font-size:13px;color:var(--t2)}
.sucard{position:relative;max-width:560px;margin:30px auto 0;padding:30px;border-radius:28px;background:var(--card);border:1px solid var(--line);box-shadow:0 30px 80px rgba(0,0,0,.45);display:flex;flex-direction:column;gap:12px}
.suprog{display:flex;gap:6px}.suprog i{flex:1;height:4px;border-radius:2px;background:var(--line)}.suprog i.on{background:var(--ct)}
.sustep{font-size:12px;font-weight:600;color:var(--t2)}
.sucard h1{margin:14px 0 0;font-size:32px;line-height:1.12;font-weight:650;letter-spacing:-.02em}
.susub{margin:0 0 6px;font-size:15px;line-height:1.45;color:var(--t2)}
#sulink:empty{display:none}.sulkh{display:flex;flex-direction:column;gap:3px;margin:2px 2px 10px}.sulkh b{font-size:15px;font-weight:650}.sulkh span,.sulkm{font-size:13px;line-height:1.45;color:var(--t2)}.sulkm{margin:8px 2px 0}
#sulink .suopt{cursor:default}#sulink .suopt>button{flex:none;height:38px;padding:0 18px;border-radius:12px;font-weight:600}#sulink .netbusy{padding:4px 2px}
.sunote{margin:0;font-size:13px;line-height:1.45;color:var(--t2)}
.sufoot{padding-top:10px;display:flex;align-items:center;gap:16px}@media(max-width:560px){.sufoot:not(.eq){flex-wrap:wrap;justify-content:center;gap:6px 18px}.sufoot:not(.eq) #sunext{flex:1 0 100%;order:-1;margin-bottom:4px}}
.sufoot.eq #suback,.sufoot.eq #sunext{flex:1;min-width:0;height:50px;margin:0;padding:0 18px;border-radius:16px;font-size:16px;font-weight:650;background:rgba(128,128,128,.12);color:inherit;border:1px solid rgba(128,128,128,.32);text-decoration:none}
.sufoot.eq #suprev{flex:none;width:50px;height:50px;margin:0;padding:0;border-radius:16px;font-size:20px;line-height:1;background:rgba(128,128,128,.12);color:inherit;border:1px solid rgba(128,128,128,.32);text-decoration:none}
.sufoot.eq #suprev:hover,.sufoot.eq #suback:hover,.sufoot.eq #sunext:hover{background:rgba(128,128,128,.2)}
.sulink{height:44px;padding:0 8px;flex:none;border:0;background:none;color:var(--t2);font-size:14px;font-weight:600}
.sugo{height:50px;min-width:180px;margin-left:auto;padding:0 24px;border-radius:16px;font-size:16px;font-weight:650}
.sucard .msg:empty{display:none}
.suopts{display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:8px}
.suopt{min-height:60px;padding:9px 16px;border-radius:18px;background:var(--bg);border:1px solid var(--line);display:flex;align-items:center;gap:14px;cursor:pointer}
.suopt.sel{border-color:var(--ct)}.suopts:not(.one)>.suopt:last-child:nth-child(odd){grid-column:1/-1}
.su input[type=radio]{-webkit-appearance:none;appearance:none;flex:none;width:22px;height:22px;margin:0;border-radius:50%;border:2px solid var(--t3);background:none;display:grid;place-content:center;cursor:pointer}.su input[type=radio]::before{content:"";width:10px;height:10px;border-radius:50%;background:var(--ct);transform:scale(0);transition:transform .12s}.su input[type=radio]:checked{border-color:var(--ct)}.su input[type=radio]:checked::before{transform:scale(1)}.surad:has(input:checked){background:rgba(var(--ink),.05)}.sulist>.surad:first-child{border-radius:17px 17px 0 0}.sulist>.surad:last-child{border-radius:0 0 17px 17px}.sulist>.surad:only-child{border-radius:17px}
.sn{flex:1;min-width:0;display:flex;flex-direction:column;gap:2px}.sn b{font-size:15px;font-weight:600}.sn>span{font-size:13px;color:var(--t2)}
.suwarn{margin-top:6px;padding:16px;border-radius:18px;background:rgba(255,200,61,.08);border:1px solid rgba(255,200,61,.5);display:flex;flex-wrap:wrap;align-items:center;gap:12px 14px}
.suic{flex:none;width:40px;height:40px;border-radius:12px;display:flex;align-items:center;justify-content:center}.suic svg{width:20px;height:20px;fill:none;stroke:currentColor;stroke-width:2.3;stroke-linecap:round;stroke-linejoin:round}
.suwarn .suic{background:rgba(255,200,61,.16);color:#FFC83D}
.suwt{flex:1 1 170px;min-width:0;display:flex;flex-direction:column;gap:3px}.suwt em{font-style:normal;font-size:11px;letter-spacing:.12em;font-weight:700;color:var(--warn,#FFC83D)}.suwt b{font-size:16px;font-weight:650}.suwt>span{font-size:13px;line-height:1.4;color:var(--t2)}
.suwarn .suwt{flex:1 1 0;min-width:0}.suwarn button{flex:1 1 100%;height:46px;border-radius:14px;border:0;background:#FFC83D;color:#08090C;font-size:15px;font-weight:650}
.sulist{border-radius:18px;background:var(--bg);border:1px solid var(--line);display:flex;flex-direction:column}.sulist>*+*{border-top:1px solid var(--line)}
.suok{padding:16px;display:flex;align-items:center;gap:14px}.suok .suic,.sugood .suic{background:rgba(53,208,127,.14);color:#35D07F}
.suok .sn b{font-size:17px;font-weight:650}.sn .okt{color:#35D07F;font-weight:600}
.surow{min-height:46px;padding:0 16px;display:flex;align-items:center;justify-content:space-between;gap:12px;font-size:14px}.surow>span{color:var(--t2)}
.surad{min-height:52px;padding:0 16px;display:flex;align-items:center;gap:14px;cursor:pointer}
.sunone{padding:16px;font-size:14px;color:var(--t2)}
.sufld{display:flex;flex-direction:column;gap:6px;min-width:0}.sufld>span{font-size:13px;font-weight:600;color:var(--t2)}
.sucard .sufld input,.sucard .sufld select{width:100%;height:46px;border-radius:14px;padding:0 14px;font-size:15px}
.suownt{padding:12px 16px;border-radius:14px;background:var(--bg);border:1px solid var(--line)}.suownt p{margin:0;font-size:13px;line-height:1.45;color:var(--t2)}.suownt p+p{margin-top:6px}
.sugrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:12px}.sugrid.port{grid-template-columns:110px minmax(0,1fr)}
.suseg{display:flex;gap:6px;padding:5px;border-radius:16px;background:var(--bg);border:1px solid var(--line)}
.suseg button{flex:1;height:40px;border:0;border-radius:12px;background:transparent;color:var(--t2);font-size:14px;font-weight:600}.suseg button.on{background:var(--text);color:var(--bg)}
.sugood{padding:14px 16px;border-radius:18px;background:rgba(53,208,127,.08);border:1px solid rgba(53,208,127,.45);display:flex;align-items:center;gap:14px}.sugood .suic{width:36px;height:36px}
.sugood.bad{background:rgba(255,90,90,.08);border-color:rgba(255,90,90,.45)}.sugood.bad .suic{background:rgba(255,90,90,.14);color:#FF6B6B}
.sustrip{padding:12px;border-radius:20px;background:var(--bg);border:1px solid var(--line);display:flex;gap:4px}.sustrip i{flex:1 1 0;height:26px;border-radius:5px;background:var(--off);color:transparent;box-shadow:0 0 14px -2px currentColor;transition:background-color var(--fd,.1s) linear,color var(--fd,.1s) linear}
.sulooks{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
.sulook{padding:12px 14px;border-radius:14px;background:var(--bg);border:1px solid var(--line);display:flex;align-items:center;gap:12px}.sulook.sel{border-color:var(--ct)}
.sulook>span{flex:1;min-width:0;display:flex;flex-direction:column;gap:8px}.sulook b{font-size:14px;font-weight:600}
.sulook .sud{display:flex;gap:5px}.sulook .sud i{width:14px;height:6px;border-radius:3px}
.su .sulook button{flex:none;height:32px;padding:0 12px;border-radius:10px;border:1px solid var(--line);background:none;color:var(--text);font-size:13px;font-weight:600}.su .sulook button:hover{border-color:var(--t3)}.su .sulook.sel button{border-color:var(--ct);color:var(--ct)}
.suchips{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px}.su .suchips button{height:36px;padding:0 10px;justify-content:center;border-radius:999px;border:1px solid var(--line);background:none;color:var(--t2);font-size:13px;font-weight:600;display:inline-flex;align-items:center;gap:7px}.su .suchips button i{width:8px;height:8px;border-radius:50%;flex:none;box-shadow:0 0 0 1px rgba(var(--ink),.16)}.su .suchips button:hover{color:var(--text);border-color:var(--t3)}.su .suchips button.on{background:var(--text);border-color:var(--text);color:var(--bg)}
.suopts.one{grid-template-columns:minmax(0,1fr)}.suopts.one .suopt{padding:10px 16px}.sutimes{display:flex;align-items:center;gap:6px;flex-wrap:wrap;font-size:13px;color:var(--t2)}.su .sutimes .tbox::after{right:8px}.su .sutimes .tbox{height:32px;width:auto;padding:0 28px 0 9px;border-radius:10px;font-size:13px}
.subri{display:flex;align-items:center;gap:12px;font-size:14px}.subri>span{color:var(--t2)}.subri input{flex:1;min-width:0}.subri b{width:42px;text-align:right}
@media(max-width:560px){.sutop .sufirst{display:none}.su{padding:16px 0 0}.sutop{padding:0 20px}.sucard{margin:14px 0 0;min-height:calc(100% - 50px);padding:24px 20px 32px;border-radius:24px 24px 0 0;box-shadow:none}.sucard h1{font-size:28px}.sugo{min-width:0;flex:1}}
@media(max-width:560px){.setrows .inb>input[type=text],.setrows .inb>input[type=password]{width:auto;min-width:0;max-width:none;flex:1}}
.barrow .add{flex:none;height:32px;padding:0 14px;border-radius:9px;font-weight:600}
@media(max-width:560px){.grrow{flex-wrap:wrap}.grrow .nm{flex-basis:calc(100% - 90px)}}
/* Add-ons 1.0: what is on the bar first, then the store straight in the section (not a box in a box), its cards led by the strip. */
#fold-addons .tiles{grid-template-columns:repeat(auto-fill,minmax(260px,1fr));gap:12px}
#adtiles .empty{grid-column:1/-1;display:flex;align-items:center;gap:14px;padding:16px 18px;border-radius:20px;border:1px dashed var(--line);color:var(--t2);font-size:13.5px;line-height:1.45}
#adtiles .empty b{display:block;color:var(--text);font-size:15px;font-weight:600}
#adtiles .empty .kic{flex:none;width:42px;height:42px;border-radius:13px;display:flex;align-items:center;justify-content:center;background:rgba(var(--ink),.06);color:var(--t2)}
#adtiles .empty .kic svg{width:20px;height:20px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
#adtiles .tile .sw{height:12px;gap:3px;margin:4px 0 2px}#adtiles .tile .sw i{border-radius:3px}
.adopts{margin-top:12px;border-radius:18px;border:1px solid var(--line);background:rgba(var(--ink),.025)}
/* Laid out as the other settings rows: the name on the left in the text colour, the choice at the right. */
.adopts .line{margin:0;min-height:56px;padding:8px 10px 8px 16px;gap:8px 12px}.adopts .line+.line{border-top:1px solid var(--line)}
.adopts .line>.sub{flex-basis:100%;margin:-4px 0 4px}.adopts .line>.sub:empty{display:none}
.adopts .line label{flex:1;min-width:0;font-size:14px;font-weight:600;color:var(--text)}.adopts .line select.pill{flex:none;height:36px}
/* No divider above the Store: a heading with the same gap as the other headings in Settings. */
#storepanel{margin-top:22px;padding:0;border:0;border-radius:0;background:none}
#storepanel .head2{flex-wrap:wrap;margin:0}#storepanel .head2 h2{font-size:20px;font-weight:650;letter-spacing:-.01em;text-transform:none;color:var(--text)}
#fold-addons .tag{font-style:normal}#admsg:empty{display:none}
#storepanel .head2 .sp{align-items:center}
.storebar{margin:14px 0 4px}.storebar input{height:40px;padding:0 16px}
.storebar .chips button{height:36px;padding:0 14px}
.store{grid-template-columns:repeat(auto-fill,minmax(240px,1fr));gap:12px}
.store .tile{padding:16px;gap:10px;border-radius:18px;transition:border-color .15s}
.store .tile:hover{border-color:color-mix(in srgb,var(--text) 22%,var(--line))}
.store .tile .t{font-size:15px}
.store .tile .sw{height:12px;gap:3px;margin:0}.store .tile .sw i{border-radius:3px}
.store .tile .d{-webkit-line-clamp:3;font-size:13px;line-height:1.45;min-height:calc(13px*1.45*3)}
.store .tile .foot{display:flex;align-items:center;gap:8px;margin-top:auto}
.store .tile .foot .sub{font-size:12px;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.store .tile .foot .acts{margin:0 0 0 auto;padding:0;flex:none}
.store .tile button{height:36px;padding:0 14px;border-radius:11px}
@media(max-width:560px){
#fold-addons .tiles,.store{grid-template-columns:1fr}
.storebar input{flex-basis:100%}
.storebar .chips{flex-wrap:nowrap;overflow-x:auto;scrollbar-width:none;width:100%}.storebar .chips::-webkit-scrollbar{display:none}
.storebar .chips button{flex:none}
.store .tile .d{min-height:0}
.adopts .line label{min-width:0;width:100%}
#fold-addons>.sub{display:none}
}
/* The page's own colour picker (CP). On a phone it comes up from the bottom, over the tab bar. */
.cpk{position:fixed;z-index:70;width:288px;padding:14px;border-radius:20px;background:var(--card);border:1px solid var(--line);box-shadow:0 24px 60px rgba(0,0,0,.45);display:flex;flex-direction:column;gap:12px}
.cpk[hidden]{display:none}
.cpsv{position:relative;height:160px;border-radius:12px;cursor:crosshair;touch-action:none}
.cpsv i,.cphue i{position:absolute;width:18px;height:18px;margin:-9px 0 0 -9px;border-radius:50%;border:3px solid #fff;box-shadow:0 0 0 1px rgba(0,0,0,.35),0 2px 6px rgba(0,0,0,.4);pointer-events:none}
.cphue{position:relative;height:14px;border-radius:999px;cursor:pointer;touch-action:none;background:linear-gradient(to right,#f00,#ff0 17%,#0f0 33%,#0ff 50%,#00f 67%,#f0f 83%,#f00)}
.cphue i{top:50%}
.cprow{display:flex;align-items:center;gap:8px}
.cpnow{flex:none;width:36px;height:36px;border-radius:50%;border:1px solid var(--line)}
.cpk input.cphex{flex:1;min-width:0;height:36px;border-radius:10px;font-variant-numeric:tabular-nums;font-weight:600;text-transform:uppercase;padding:0 10px}
.cpeye{flex:none;width:36px;height:36px;padding:0;display:flex;align-items:center;justify-content:center;border-radius:10px}
.cpeye svg{width:17px;height:17px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
.cpdone{flex:none;height:36px;padding:0 14px;border-radius:10px}
.cpsws{display:grid;grid-template-columns:repeat(12,1fr);gap:6px}
.cpsws button{aspect-ratio:1;height:auto;min-width:0;padding:0;border-radius:50%;border:1px solid rgba(var(--ink),.18)}
.cpsws button[data-on]{box-shadow:0 0 0 2px var(--card),0 0 0 4px var(--text)}
.cpk.sheet{left:0;right:0;bottom:0;top:auto;width:auto;border-radius:22px 22px 0 0;padding:16px 16px calc(16px + env(safe-area-inset-bottom))}
.cpk.sheet .cpsv{height:190px}
.cpk.sheet .cpsws{gap:8px}
/* Half a screen: the four tiles stay one row until two by two fits better. */
.stat{grid-template-columns:repeat(4,minmax(0,1fr))}
@media(max-width:820px){.stat{grid-template-columns:repeat(2,minmax(0,1fr))}}
/* What an option does: a small i beside its name, and a bubble with the words. */
.ib{display:inline-grid;place-items:center;width:28px;height:28px;margin:-6px -4px -6px 1px;padding:0;border:0;border-radius:50%;background:none;color:var(--t3);vertical-align:middle;flex:none}.ib svg{width:16px;height:16px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round}.ib:hover,.ib[aria-expanded=true]{color:var(--text);background:rgba(var(--ink),.07)}
.tipped{display:none!important}.sw i{box-shadow:inset 0 0 0 1px rgba(var(--ink),.08)}.fl .ib{margin:-8px 0 -8px 2px}.cfd .ib,.lrow .ib{position:relative;z-index:2}
#tip{position:fixed;z-index:60;width:max-content;max-width:min(320px,calc(100vw - 24px));padding:12px 15px;border-radius:14px;background:var(--card);border:1px solid color-mix(in srgb,var(--text) 16%,var(--line));box-shadow:0 12px 34px rgba(0,0,0,.34);color:var(--text);font-size:14px;line-height:1.45;font-weight:450;letter-spacing:0;text-transform:none;white-space:pre-line}#tip[hidden]{display:none}
#tip::before{content:"";position:absolute;left:var(--at,20px);top:-6px;width:10px;height:10px;transform:rotate(45deg);background:inherit;border:1px solid color-mix(in srgb,var(--text) 16%,var(--line));border-right:0;border-bottom:0}#tip.up::before{top:auto;bottom:-6px;transform:rotate(225deg)}
/* Buttons to choose from inside a row of settings. */
.setrows .seg,.viewrow .seg{flex:none;gap:3px;padding:3px;border-radius:13px;background:var(--bg)}.setrows .seg button,.viewrow .seg button{height:34px;padding:0 15px;border-radius:10px;font-size:13.5px}
/* Simple leaves out what is marked "adv", but never something in use or in need of a look ("keep"): see KEEPS. */
:root:not([data-view=adv]) .adv:not(.keep){display:none!important}:root[data-view=adv] .advmore{display:none}
:root:not([data-view=adv]) .stat.three{grid-template-columns:repeat(3,minmax(0,1fr))}@media(max-width:820px){:root:not([data-view=adv]) .stat.three{grid-template-columns:repeat(2,minmax(0,1fr))}:root:not([data-view=adv]) .stat.three .st:nth-child(3){grid-column:1/-1}}
.viewrow{display:flex;align-items:center;justify-content:space-between;gap:16px;padding:8px 4px 0}.viewrow b{font-size:20px;font-weight:650;letter-spacing:-.01em}.viewrow .seg{background:var(--card)}
.advmore{display:block;margin:16px 0 0;height:34px;padding:0 14px;border-radius:12px;background:none;border:1px solid var(--line);color:var(--t2);font-size:13px;font-weight:600}.advmore[hidden]{display:none}main>details.card>.msg:empty{display:none}.advmore:hover{color:var(--text)}
:root:not([data-view=adv]) #grleavebox{border-top:0}:root:not([data-view=adv]) #grsharebox:has(>#grleavebox[hidden]){display:none}
@media(max-width:560px){.setrows .seg{flex:1 1 100%}.setrows .seg button{flex:1;padding:0 6px;height:38px}body:not([data-tab=settings]) .viewrow,body.insub .viewrow{display:none}.viewrow{padding:14px 0 0}.viewrow b{display:none}.viewrow .seg{flex:1}.viewrow .seg button{flex:1;height:42px;font-size:15px}.advmore{width:100%;height:44px;font-size:14px}}
/* Settings laid out one to a row: the name and what it does on the left, its control on the right. */
.setrows .srow2:not(label){cursor:default}.setrows select{flex:none;width:auto;min-width:120px;max-width:55%}.setrows .tbox{flex:none;width:132px}
.setrows .unit{flex:none;display:flex;align-items:center;gap:8px;color:var(--t2)}.setrows .unit input{flex:none;width:72px;text-align:right}
/* The mark, the name and the version in the corner, as on the install page. Where there is no room for all three beside the bar's
   own name, the version gives way: it falls to a second line that is not shown. */
.brand{flex:0 1000 auto;min-width:min-content;display:flex;flex-wrap:wrap;align-items:center;align-content:flex-start;gap:20px 11px;height:34px;overflow:hidden}.brand .bn{display:flex;align-items:center;column-gap:inherit;white-space:nowrap}.brand .lg{flex:none;width:34px;height:34px}.head .brand b,.sutop .brand b{font-size:17px;font-weight:650;letter-spacing:-.01em}
.brand .chip{line-height:18px;padding:2px 9px}.brand .chip:empty{display:none}
@media(max-width:560px){.brand{height:30px;column-gap:9px}.brand .lg{width:30px;height:30px}.head .brand b,.sutop .brand b{font-size:16px}.sutop .brand{margin-right:auto}
}
/* An update waiting gets a row of its own where it would squeeze the bar's name out. */
@media(max-width:760px){.head{position:relative}.head:has(.newv:not([hidden])){margin-bottom:66px}.head .newv{position:absolute;left:0;right:0;top:calc(100% + 12px);height:38px;margin:0;font-size:14px}}
@media(max-width:400px){.head{gap:8px}.head .brand{height:28px;column-gap:8px}.head .brand .lg{width:28px;height:28px}.head .brand b{font-size:15px}.cap>span{padding:0 7px}.barbtn{padding:0 8px;gap:6px}.cap .thm{width:28px;margin:0 2px 0 1px}}
@media(max-width:380px){.head .brand{height:26px;column-gap:7px}.head .brand .lg{width:26px;height:26px}.head .brand b{font-size:14px}.cap>span{padding:0 5px}.barbtn{padding:0 5px 0 7px}}
@media(max-width:340px){.head .brand b{display:none}}
#schrows.off .dep,#coolrows.off .dep{opacity:.45}#fixrows.off .dep{display:none}
.setrows input[type=text],.setrows input[type=password]{flex:none;width:280px;max-width:55%}.setrows .short input{width:110px}
.setrows .unit{max-width:none}.setrows .unit input{width:72px}.setrows .unit.wide input{width:190px;text-align:left}.setrows .inb select{width:220px;max-width:none}.setrows .inb{flex:none;display:flex;align-items:center;gap:8px;max-width:62%}.setrows .inb input{max-width:none;min-width:0}
.setrows .inb button{flex:none;height:34px;padding:0 16px;border-radius:12px;font-weight:600}.setrows .grp{display:contents}.setrows .grp>.srow2:first-child{border-top:1px solid var(--line)}#schmsg:empty,#ledmsg:empty,#segmsg:empty,#boardmsg:empty{display:none}
.segmap{display:flex;gap:7px;padding:14px 14px 9px}.segmap>span{flex:1 1 0;min-width:12px;display:flex;flex-direction:column;gap:5px;text-align:center}.segmap>span>span{display:flex;gap:2px;height:16px}.segmap i{flex:1 1 0;min-width:1px;border-radius:3px;background:var(--off);transition:background-color var(--fd,150ms) linear}.segmap b{font-size:11px;font-weight:600;color:var(--t3);font-variant-numeric:tabular-nums}
.segmap{touch-action:pan-y;user-select:none;-webkit-user-select:none}.segmap.pull{cursor:ew-resize}.segmap>span{position:relative}.segmap>span:not(:last-child)::after{content:"";position:absolute;right:-5px;top:-3px;width:3px;height:22px;border-radius:2px;background:var(--t3);opacity:.55}.segmap:hover>span::after,.segmap.pull>span::after{opacity:1}
.segmap[hidden]+.grp:empty+.srow2{border-top:0}.setrows .segr{gap:10px}.segn{flex:none;width:24px;height:24px;border-radius:50%;display:grid;place-items:center;font-size:12px;font-weight:650;color:var(--t2);background:rgba(var(--ink),.07)}.segb{font-variant-numeric:tabular-nums}.segrest{flex:none;width:138px;text-align:center;font-size:13px;color:var(--t2)}.setrows .segr select{width:196px;max-width:none}
.segt{flex:none;width:36px;display:grid;place-items:center}.setrows .segr{flex-wrap:wrap}.segr .nm{flex:1 1 0}.sego{flex:1 1 100%;display:flex;flex-wrap:wrap;align-items:center;gap:10px;padding:0 0 6px 34px}.segs{font-size:13px;color:var(--t2)}.sego .mcf{height:36px;font-size:13px}.sego .mcf i{width:20px;height:20px}.segsp{flex:1 1 200px;display:flex;align-items:center;gap:12px;min-width:0;font-size:13px;color:var(--t2)}.segsp input{flex:1;min-width:0}.segsp b{width:26px;text-align:right;font-weight:600;color:var(--text);font-variant-numeric:tabular-nums}.segv,.segx{flex:none;width:36px;height:36px;padding:0;border-radius:11px;display:grid;place-items:center;color:var(--t2)}.segx{background:none;border-color:transparent}.segv svg,.segx svg{width:18px;height:18px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}.segv[aria-pressed=true]{background:var(--text);color:var(--card);border-color:var(--text)}.setrows #segadd{flex:none;height:34px;padding:0 16px;border-radius:12px;font-weight:600}
@media(max-width:700px){.setrows .segr{gap:10px}.sego{order:2;padding-left:0}.segr .segt,.segr .segx{order:0}.segr .ledstep,.segr .segrest,.segr select{order:1}.setrows .segr select{flex:1 1 0;width:auto;min-width:0}.segr::after{content:"";order:0;flex-basis:100%;height:0;margin-top:-10px}}
@media(max-width:560px){.setrows .srow2{flex-wrap:wrap;gap:8px 12px}.setrows .stack .nm{flex-basis:100%}.setrows select{flex:1;max-width:none}.setrows .stack>input,.setrows .stack .inb{flex:1;width:auto;max-width:none;min-width:0}.setrows .stack .inb .unit,.setrows .stack .inb input,.setrows .stack .inb select{flex:1}}
/* The bar's picture arrives five times a second; each LED glides to the new colour, glow and all, over the time until the next, so an effect runs smoothly rather than in steps. */
.bar i,.pbar i{transition:background-color var(--fd,.1s) linear,color var(--fd,.1s) linear}
/* Until the bar has answered once, nothing is shown: the empty tiles and strip of the first second read as a broken page. The page then fades in, already filled. */
main{transition:opacity .25s}body.wait main{opacity:0}
</style>
<script>/* Set before the body draws, so a pinned theme never flashes the other one first. */try{const t=localStorage.getItem('theme');if(t==='light'||t==='dark')document.documentElement.dataset.theme=t;if(localStorage.getItem('view')==='adv')document.documentElement.dataset.view='adv';}catch(e){}</script>
</head><body data-tab="bar" class="wait"><svg width="0" height="0" style="position:absolute" aria-hidden="true"><symbol id="lg" viewBox="0 0 64 64"><rect width="64" height="64" rx="16" fill="#0b0e14"/><rect x=".75" y=".75" width="62.5" height="62.5" rx="15.25" fill="none" stroke="#fff" stroke-opacity=".12" stroke-width="1.5"/><rect x="6" y="23" width="52" height="18" rx="9" fill="#171c26" stroke="#fff" stroke-opacity=".14" stroke-width="1.5"/><rect x="9" y="28" width="7.6" height="8" rx="2.5" fill="#ff6a00"/><rect x="18.6" y="28" width="7.6" height="8" rx="2.5" fill="#ffd60a"/><rect x="28.2" y="28" width="7.6" height="8" rx="2.5" fill="#34c759"/><rect x="37.8" y="28" width="7.6" height="8" rx="2.5" fill="#00a8ff"/><rect x="47.4" y="28" width="7.6" height="8" rx="2.5" fill="#bf5af2"/></symbol></svg><div class="su" id="su" hidden><div class="sutop"><span class="brand"><span class="bn"><svg class="lg" viewBox="0 0 64 64" aria-hidden="true"><use href="#lg"/></svg><b>Panda State</b></span><span class="chip" id="suver"></span></span><span class="sufirst">First set-up</span><button class="sulink" id="suskip">Skip set-up</button></div>
<section class="sucard" role="dialog" aria-modal="true" aria-labelledby="sut"><div class="suprog" id="suprog" aria-hidden="true"></div><span class="sustep" id="sustep"></span>
<h1 id="sut"></h1><p class="susub" id="susub"></p><div id="subody" style="display:flex;flex-direction:column;gap:12px"></div><p class="sunote" id="sunote"></p>
<div class="msg" id="sumsg"></div><div class="sufoot"><button class="sulink" id="suprev">Back</button><button class="sulink" id="suback"></button><button class="go sugo" id="sunext"></button></div></section></div>
<div class="glow" aria-hidden="true"></div><div id="toast" role="status" hidden></div><div id="tip" role="tooltip" hidden></div><div class="pin" id="pin" hidden><b id="pinst"></b><span id="pinpct"></span><span class="pbar" id="pinbar" aria-hidden="true"></span><button id="pintop">Top</button></div><main>
<div class="ptitle"><button class="back" id="back" hidden>Settings</button><h1 id="pt"></h1><div class="sub" id="pts"></div></div>

<section class="card" id="now">
  <div class="head"><span class="brand"><span class="bn"><svg class="lg" viewBox="0 0 64 64" aria-hidden="true"><use href="#lg"/></svg><b>Panda State</b></span><span class="chip" id="fw"></span></span><button class="chip newv" id="newv" hidden title="Go to Firmware to install it"></button><span class="cap"><span class="barm" id="barm"><button class="barbtn" id="barbtn" aria-haspopup="true" aria-expanded="false"><i class="capdot" id="dot"></i><span class="cb" id="capboard"></span><svg class="caret" id="barcaret" hidden viewBox="0 0 10 6" aria-hidden="true"><path d="M1 1l4 4 4-4"/></svg></button><div class="barpop" id="barpop" hidden role="menu" aria-label="Other bars"></div></span><i class="sep ipsep"></i><span class="ip" id="net"></span><i class="sep" id="sigsep"></i><span id="sigbox"><span class="sig" id="sig"><i></i><i></i><i></i><i></i></span><span class="sigw" id="sigword"></span></span><i class="sep"></i><button class="thm" id="thm"></button></span></div>
  <div class="kick">On the bar now</div>
  <div class="hero"><h1 class="big" id="state"></h1><span id="pct"></span></div>
  <div class="said" id="said"></div>
  <div class="line" id="boardask" hidden><span class="grow" id="boardasktext">This bar could not tell which board it is, so its lights are off until you say.</span><button class="go" id="boardgo" data-go="fold-fw">Choose the board</button><span class="nbtns" id="newbtns" hidden><button class="go" id="newsave">Save stock firmware</button><button id="newtell">Tell us on GitHub</button><button id="newback">Switch back to stock</button></span></div>
  <div class="line" id="weakpow" hidden><span class="grow"><b>The power supply looks weak</b><span id="weaktext"></span></span><button class="go" id="weakgo">Full brightness</button></div>
  <div class="bar" id="bar"></div>
  <div class="ctl"><div id="brirow"><span class="brif" aria-hidden="true"></span><input id="bri" type="range" min="0" max="100"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="4"/><path d="M12 3v2M12 19v2M3 12h2M19 12h2M5.6 5.6 7 7M17 17l1.4 1.4M5.6 18.4 7 17M17 7l1.4-1.4"/></svg><label for="bri">Brightness</label><span id="briv"></span></div>
  <div id="moderow" role="radiogroup" aria-label="What the bar follows">
    <button type="button" role="radio" id="mstatus"><span class="mi" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="3" y="3" width="18" height="18" rx="3"/><path d="M7 7.5h10M12 7.5v4.5M10.5 12h3M7 17h10"/></svg></span><span class="mt"><b>Follow the printer</b><span>Shows what it is doing</span></span></button>
    <button type="button" role="radio" id="mmusic"><span class="mi" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M9 18V5l11-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="17" cy="16" r="3"/></svg></span><span class="mt"><b>Music</b><span>Dances to what it hears</span></span></button>
  </div></div>
</section>

<nav class="stat three" aria-label="How things are">
  <button class="st" data-go="fold-printer"><span class="l"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="3" width="18" height="18" rx="3"/><path d="M7 7.5h10M12 7.5v4.5M10.5 12h3M7 17h10"/></svg>Printer</span><span class="v" id="st-pr"></span><span class="s" id="st-prs"></span></button>
  <button class="st" data-go="fold-wifi"><span class="l"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.8 16a5 5 0 0 1 6.4 0"/><path d="M12 19.5h.01" stroke-width="2.6"/></svg>Wi-Fi</span><span class="v" id="st-wifi"></span><span class="s" id="st-wifis"></span></button>
  <button class="st" data-go="fold-fw"><span class="l"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="6" y="6" width="12" height="12" rx="2.5"/><path d="M9.5 2.5V6M14.5 2.5V6M9.5 18v3.5M14.5 18v3.5M2.5 9.5H6M2.5 14.5H6M18 9.5h3.5M18 14.5h3.5"/></svg>Firmware</span><span class="v" id="st-fw"></span><span class="s" id="st-fws"></span></button>
  <button class="st adv" data-go="fold-ha"><span class="l"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M3.5 11 12 4l8.5 7"/><path d="M6 9.5V20h12V9.5"/><path d="M10 20v-5h4v5"/></svg>Home Assistant</span><span class="v" id="st-ha"></span><span class="s" id="st-has"></span></button>
</nav>
<div class="viewrow"><b>Settings</b><span class="seg" id="viewseg" role="radiogroup" aria-label="How many settings to show"><button type="button" role="radio" data-view="simple">Simple</button><button type="button" role="radio" data-view="adv">Advanced</button></span></div>
<nav class="setlist" aria-label="Settings">
  <h2>Connections</h2><div class="grp"><button data-sub="fold-printer"><span>Printer</span><span class="v" id="sl-pr"></span></button><button data-sub="fold-wifi"><span>Wi-Fi</span><span class="v" id="sl-wifi"></span></button><button class="adv" data-sub="fold-ha"><span>Home Assistant</span><span class="v" id="sl-ha"></span></button><button class="adv" data-sub="fold-group"><span>Other bars</span><span class="v" id="sl-group"></span></button></div>
  <h2>The bar</h2><div class="grp"><button data-sub="fold-sched"><span>Schedule</span><span class="v" id="sl-sched"></span></button><button data-sub="fold-music" id="sl-musicb"><span>Music</span><span class="v" id="sl-music"></span></button><button class="adv" data-sub="fold-name"><span>Name</span><span class="v" id="sl-name"></span></button><button class="adv" data-sub="fold-led"><span>LED options</span><span class="v" id="sl-led"></span></button></div>
  <h2>Firmware</h2><div class="grp"><button data-sub="fold-fw"><span>Firmware and board</span><span class="v" id="sl-fw"></span></button></div>
</nav>

<details class="card" id="fold-looks">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><circle cx="12" cy="8.6" r="5.4"/><circle cx="8.4" cy="14.8" r="5.4"/><circle cx="15.6" cy="14.8" r="5.4"/></svg></span><span class="tt"><h2>What each state looks like</h2><span class="sum" id="lookssum"></span></span><i class="chev"></i></summary>
  <div class="lkhead"><b>Start from a ready-made look</b></div>
  <div id="presets"></div>
  <div class="premsg" id="premsg" hidden><span id="premsgt"></span><button id="preundo">Undo</button></div>
  <div class="lkhead"><b>Each state</b></div>
  <div id="rows"></div>
  <div class="msg" id="cfgmsg"></div>
</details>

<details class="card" id="fold-music">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M9 18V5l11-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="17" cy="16" r="3"/></svg></span><span class="tt"><h2>Music</h2><span class="sum" id="musicsum"></span></span><i class="chev"></i></summary>
  <div class="klist prsw setrows">
    <label class="srow2 mst"><span class="nm"><b>Meter</b></span><span class="mps" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span><input type="radio" name="mstyle" value="meter" aria-label="Meter"><span class="mchk"></span></label>
    <label class="srow2 mst"><span class="nm"><b>Pulse</b></span><span class="mps" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span><input type="radio" name="mstyle" value="pulse" aria-label="Pulse"><span class="mchk"></span></label>
    <label class="srow2 mst"><span class="nm"><b>Wave</b></span><span class="mps" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span><input type="radio" name="mstyle" value="wave" aria-label="Wave"><span class="mchk"></span></label>
    <label class="srow2 mst"><span class="nm"><b>Centre</b></span><span class="mps" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span><input type="radio" name="mstyle" value="centre" aria-label="Centre"><span class="mchk"></span></label>
    <label class="srow2 mst"><span class="nm"><b>Flow</b></span><span class="mps" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span><input type="radio" name="mstyle" value="flow" aria-label="Flow"><span class="mchk"></span></label>
    <label class="srow2 mst"><span class="nm"><b>Ripple</b></span><span class="mps" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span><input type="radio" name="mstyle" value="ripple" aria-label="Ripple"><span class="mchk"></span></label>
    <label class="srow2 mst"><span class="nm"><b>Sparkle</b></span><span class="mps" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span><input type="radio" name="mstyle" value="sparkle" aria-label="Sparkle"><span class="mchk"></span></label>
    <label class="srow2 mst"><span class="nm"><b>Glow</b></span><span class="mps" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></span><input type="radio" name="mstyle" value="glow" aria-label="Glow"><span class="mchk"></span></label>
    <div class="srow2 stack"><span class="nm"><b id="senslabel">Sensitivity</b></span><span class="seg" id="sensseg" role="radiogroup" aria-labelledby="senslabel"><button type="button" role="radio" data-v="low">Low</button><button type="button" role="radio" data-v="medium">Medium</button><button type="button" role="radio" data-v="high">High</button><button type="button" role="radio" data-v="auto">Auto</button></span><select id="sens" hidden><option>low</option><option>medium</option><option>high</option><option>auto</option></select></div>
    <div class="srow2 adv" id="mspeedrow"><span class="nm"><b>Speed</b></span><span class="mspd"><input type="range" id="mspeed" min="1" max="100" aria-label="Music speed"><b id="mspeedv"></b></span></div>
    <div class="srow2 stack"><span class="nm"><b>Colours</b></span><select id="mcols" aria-label="Colours"><option value="meter">Blue to red, like a meter</option><option value="across">A colour for each bar</option><option value="cycle">Slowly changing</option><option value="own">Your own colours</option></select></div>
    <div class="srow2" id="mownrow"><span class="nm"><b>Your colours</b></span><span class="mown"><label class="mcf"><input type="color" id="mc1" aria-label="First music colour"><i></i><span class="hx"></span></label><label class="mcf"><input type="color" id="mc2" aria-label="Second music colour"><i></i><span class="hx"></span></label></span></div>
    <div class="srow2 adv" id="mtrow3"><span class="nm"><b>This bar follows</b></span><select id="mpart" aria-label="This bar follows"><option value="auto">Its share</option><option value="whole">The whole sound</option><option value="bass">Bass</option><option value="mids">Mids</option><option value="highs">Highs</option></select></div>
    <div class="srow2 adv" id="microw"><span class="nm"><b>Listening</b><span class="ds" id="mtsub"></span></span><span class="mlv"><span class="mlvt"><i id="mlvbar"></i></span><span id="mic"></span></span></div>
    <label class="srow2" id="idlerow"><span class="nm"><b>Music between prints</b></span><span class="swt"><input type="checkbox" id="musicidle" role="switch"><i></i></span></label>
  </div>
  <div class="msg" id="musicmsg"></div>
</details>
<details class="card" id="fold-addons" open>
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="3.5" y="3.5" width="7" height="7" rx="2"/><rect x="13.5" y="3.5" width="7" height="7" rx="2"/><rect x="3.5" y="13.5" width="7" height="7" rx="2"/><path d="M17 13.5v7M13.5 17h7"/></svg></span><span class="tt"><h2>Add-ons</h2><span class="sum" id="adsum"></span></span><i class="chev"></i></summary>
  <div class="sub">Show something else on the bar when the printer has nothing to say.</div>
  <div class="tiles" id="adtiles"></div>
  <div class="adopts">
  <div class="line"><label for="adwhen">Show it</label><select class="pill" id="adwhen"><option value="idle">while the printer is not busy with a print</option><option value="always">always, even while printing</option></select><button id="adnone" hidden>Show nothing</button></div>
  <div class="line" id="turnrow" hidden><label for="turnevery">Take turns, each for</label><select class="pill" id="turnevery"><option value="10">10 seconds</option><option value="20">20 seconds</option><option value="30">30 seconds</option><option value="60">1 minute</option><option value="120">2 minutes</option><option value="300">5 minutes</option><option value="900">15 minutes</option></select><span class="sub" id="turnnote"></span></div>
  </div>
  <div class="msg" id="admsg"></div>
  <div class="panel" id="storepanel">
    <div class="head2" style="margin:0"><h2>Store</h2><span class="sp"><span class="sub" id="storenote" style="align-self:center"></span><button id="adup" class="adv">Upload a file</button><input id="adfile" type="file" accept=".json,application/json" hidden></span></div>
    <div class="storebar"><input id="storeq" type="search" placeholder="Search the store" aria-label="Search the store" autocomplete="off" spellcheck="false"><span class="chips" id="storecats" role="group" aria-label="Categories"></span></div>
    <div class="store" id="storelist"></div>
    <div class="pager" id="storepager"></div>
  </div>
</details>

<details class="card adv" id="fold-name">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M4.5 19.5h4l10.2-10.2a2.1 2.1 0 0 0-4-4L4.5 15.5z"/><path d="M13.5 6.5l4 4"/></svg></span><span class="tt"><h2>Name</h2><span class="sum" id="namesum"></span></span><i class="chev"></i></summary>
  <div class="sub">Your own name for this bar: at the top of its page, in the browser tab, in the list of bars and in Home Assistant. Spaces, capitals and emoji are all fine.</div>
  <div class="klist prsw setrows">
    <div class="srow2 stack"><span class="nm"><b>Bar name</b></span><span class="inb"><input aria-label="Bar name" id="barname" type="text" maxlength="64" autocomplete="off" spellcheck="false"><button class="go" id="namesave">Save</button></span></div>
  </div>
  <div class="msg" id="namemsg"></div>
</details>

<details class="card" id="fold-sched">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M20 14.5A8 8 0 0 1 9.5 4 8 8 0 1 0 20 14.5z"/></svg></span><span class="tt"><h2>Schedule</h2><span class="sum" id="schedsum"></span></span><i class="chev"></i></summary>
  <div class="klist prsw setrows" id="schrows">
    <label class="srow2"><span class="nm"><b>Go dark at night</b></span><span class="swt"><input type="checkbox" id="schon" role="switch"><i></i></span></label>
    <div class="srow2 dep"><span class="nm"><b>Dark from</b></span><input id="schfrom" type="time" aria-label="Dark from"></div>
    <div class="srow2 dep"><span class="nm"><b>Back on at</b></span><input id="schto" type="time" aria-label="Back on at"></div>
    <div class="srow2 dep"><span class="nm"><b>Brightness meanwhile</b></span><span class="unit"><input id="schlvl" type="text" inputmode="numeric" aria-label="Brightness meanwhile, in percent"><span>%</span></span></div>
    <div class="srow2 stack"><span class="nm"><b>Time zone</b><span class="ds" id="clock"></span></span><select id="zone" aria-label="Time zone"></select></div>
    <div class="srow2 adv" id="tuprow"><span class="nm"><b>When Idle or Offline's time is up</b></span><span class="unit"><input id="tuplvl" type="text" inputmode="numeric" aria-label="Brightness when Idle or Offline's time is up, in percent"><span>%</span></span></div>
    <label class="srow2 adv" id="lightrow"><span class="nm"><b>Dark when the printer's light is off</b><span class="ds tipped" id="lightds">The bar goes dark while the printer's chamber light is off, and comes back when it is on. Errors still show. Bambu Lab printers only.</span></span><span class="swt"><input type="checkbox" id="lighton" role="switch"><i></i></span></label>
  </div>
  <div class="msg" id="schmsg"></div>
</details>

<details class="card adv" id="fold-led">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="2.5" y="8.5" width="19" height="7" rx="3.5"/><path d="M7 12h.01M10.3 12h.01M13.6 12h.01M17 12h.01" stroke-width="2.6"/></svg></span><span class="tt"><h2>LED options</h2><span class="sum" id="ledsum"></span></span><i class="chev"></i></summary>
  <div class="sub">How the LEDs are wired. Change these only if something looks wrong.</div>
  <div class="klist prsw setrows">
    <label class="srow2"><span class="nm"><b>Run the other way</b></span><span class="swt"><input type="checkbox" id="rev" role="switch"><i></i></span></label>
    <label class="srow2"><span class="nm"><b>Faint glow on unlit LEDs</b></span><span class="swt"><input type="checkbox" id="glow" role="switch"><i></i></span></label>
    <div class="srow2 stack adv" id="orderrow"><span class="nm"><b>Colour order</b></span><select id="order" aria-label="Colour order"></select></div>
    <div class="srow2" id="k2row" hidden><span class="nm"><b>Printer it fits</b><span class="ds" id="k2ds">Sets how many LEDs the bar lights.</span></span><select id="k2sel" aria-label="Printer it fits"><option value="" disabled>Choose your K2</option><option value="24">K2 (24 LEDs)</option><option value="29">K2 Pro (29 LEDs)</option><option value="34">K2 Plus (34 LEDs)</option><option value="" hidden>Choose…</option><option value="own" hidden>Your own number</option></select></div>
    <div class="srow2 adv" id="ledrow" hidden><span class="nm"><b id="ledb">Number of LEDs</b><span class="ds" id="ledds"></span></span><span class="ledstep" role="group" aria-label="Number of LEDs"><button type="button" id="ledless" aria-label="One fewer">−</button><input id="ledn" type="text" inputmode="numeric" maxlength="5" autocomplete="off" aria-label="Number of LEDs"><button type="button" id="ledmore" aria-label="One more">+</button></span></div>
    <label class="srow2" id="splitrow" hidden><span class="nm"><b>Split the bar</b></span><span class="swt"><input type="checkbox" id="split" role="switch"><i></i></span></label>
  </div>
  <div class="msg" id="ledmsg" role="status"></div>
  <div id="segbox" class="adv" hidden>
    <div class="lkhead" style="margin-top:22px"><b>Segments</b></div>
    <div class="klist prsw setrows">
      <div class="segmap" id="segmap" aria-hidden="true" hidden></div>
      <div class="grp" id="seglist"></div>
      <div class="srow2"><span class="nm"><b id="segaddb"></b><span class="ds" id="segaddds"></span></span><button type="button" id="segadd">Split the strip</button></div>
    </div>
    <div class="msg" id="segmsg" role="status"></div>
  </div>
</details>

<details class="card" id="fold-printer">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="3" y="3" width="18" height="18" rx="3"/><path d="M7 7.5h10M12 7.5v4.5M10.5 12h3M7 17h10"/></svg></span><span class="tt"><h2>Printer</h2><span class="sum" id="prsum"></span></span><i class="chev"></i></summary>
  <div class="prcard"><span class="kic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="3" y="3" width="18" height="18" rx="3"/><path d="M7 7.5h10M12 7.5v4.5M10.5 12h3M7 17h10"/></svg></span><span class="nm"><b id="prname"></b><span class="ds" id="prline"></span></span><i class="capdot" id="prdot"></i><button id="unpair">Unpair</button></div>
  <div class="prstats" id="prstats"></div>
  <div class="prhint" id="prhint" hidden></div>
  <div class="sub" id="prstate" hidden></div>
  <div class="lkhead"><b>Connection</b><span id="prhelp">On the printer: Settings, then LAN Only or Network, shows the address and the access code.</span></div>
  <div class="klist prsw setrows">
    <div class="srow2"><span class="nm"><b>Printer</b></span><select aria-label="Printer" id="prtype"><option value="bambu">Bambu Lab</option><option value="klipper">Klipper, Creality K2 or Snapmaker U1</option></select></div>
    <div class="grp" id="bbrow">
    <div class="grp" id="prfound"></div>
    <div class="srow2 stack"><span class="nm"><b>Address</b></span><input aria-label="Printer address" id="prip" type="text" placeholder="e.g. 192.168.1.50" autocomplete="off"></div>
    <div class="srow2 stack"><span class="nm"><b>Serial number</b></span><input aria-label="Serial number" id="prsn" type="text" placeholder="Fills itself in" autocomplete="off" spellcheck="false"></div>
    <div class="srow2 stack"><span class="nm"><b>Access code</b></span><span class="inb"><input aria-label="Access code" id="prcode" type="password" placeholder="Needed only to pair" autocomplete="off"><button class="go" id="pair">Pair</button></span></div>
    <label class="srow2 adv" id="followrow"><span class="nm"><b>Follow it to a new address</b></span><span class="swt"><input type="checkbox" id="prfollow" role="switch"><i></i></span></label>
    </div>
    <div class="grp" id="klrow" hidden>
    <div class="srow2 stack"><span class="nm"><b>Moonraker address</b></span><input aria-label="Moonraker address" id="klhost" type="text" placeholder="e.g. 192.168.1.60 or mainsail.local" autocomplete="off"></div>
    <div class="srow2 short"><span class="nm"><b>Port</b></span><input aria-label="Port" id="klport" type="text" inputmode="numeric" placeholder="7125"></div>
    <div class="srow2 stack"><span class="nm"><b>API key</b></span><span class="inb"><input aria-label="API key" id="klkey" type="password" placeholder="Only if Moonraker asks" autocomplete="off"></span></div>
    </div>
  </div>
  <div class="lkhead"><b>After a print</b></div>
  <div class="klist prsw setrows" id="coolrows">
    <label class="srow2"><span class="nm"><b>Show Cooling after a print</b></span><span class="swt"><input type="checkbox" id="coolon" role="switch"><i></i></span></label>
    <div class="srow2 dep adv"><span class="nm"><b>Cool for at least</b></span><span class="unit"><input id="cmin" type="text" inputmode="numeric" aria-label="Cool for at least, in minutes"><em>minutes</em></span></div>
    <div class="srow2 dep adv"><span class="nm"><b>And until the bed is at</b></span><span class="unit"><input id="cbed" type="text" inputmode="numeric" aria-label="And until the bed is at, in degrees"><em>&deg;C</em></span></div>
    <label class="srow2 adv" id="pauserow"><span class="nm"><b>Error when the printer pauses for a problem</b></span><span class="swt"><input type="checkbox" id="pauseerr" role="switch"><i></i></span></label><label class="srow2 adv" id="doorrow"><span class="nm"><b>Back to idle when the door opens</b></span><span class="swt"><input type="checkbox" id="doorend" role="switch"><i></i></span></label></div>
  <div class="msg" id="prmsg"></div>
</details>

<details class="card adv" id="fold-group">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="2.5" y="5" width="8" height="5" rx="1.5"/><rect x="13.5" y="14" width="8" height="5" rx="1.5"/><path d="M6.5 10v3.5a2 2 0 0 0 2 2h5M17.5 14v-3.5a2 2 0 0 0-2-2h-5"/></svg></span><span class="tt"><h2>Other bars</h2><span class="sum" id="grsum"></span></span><i class="chev"></i></summary>
  <div class="prcard"><span class="kic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="2.5" y="5" width="8" height="5" rx="1.5"/><rect x="13.5" y="14" width="8" height="5" rx="1.5"/><path d="M6.5 10v3.5a2 2 0 0 0 2 2h5M17.5 14v-3.5a2 2 0 0 0-2-2h-5"/></svg></span><span class="nm"><b id="grtitle"></b><span class="ds" id="grsub"></span></span></div>
  <div class="klist prsw" id="grmembers"></div>
  <div class="klist prsw setrows adv" id="mirbox" style="margin-top:10px" hidden><div class="srow2"><span class="nm"><b>Mirror another bar</b><span class="ds" id="mirhint"></span></span><select id="mirror" aria-label="Mirror another bar"></select></div></div>
  <div class="lkhead" style="margin-top:22px"><b id="addbar">Add a bar</b></div>
  <div class="netlist" id="barlist"><div class="netempty"><span class="nm"><b>Bars on this network</b><span class="ds">Bars running Panda State 1.0 or later.</span></span><button class="go" id="barscan">Find bars</button></div></div>
  <div class="klist prsw setrows adv">
    <div class="srow2 stack"><span class="nm"><b>Or add it by its address</b></span><span class="inb"><input id="graddr" type="text" placeholder="e.g. 192.168.1.50" autocomplete="off" spellcheck="false" autocapitalize="off" aria-label="The other bar’s address"><button id="graddbtn">Add</button></span></div>
  </div>
  <div class="lkhead adv" style="margin-top:22px"><b>What linked bars share</b><span>An add-on a bar does not have yet shows there once it does.</span></div>
  <div class="klist prsw setrows grshare adv" id="grsharebox">
    <div class="srow2 adv" data-plain><span class="nm"><b>Shared</b><span class="ds">The looks and kinds of error, brightness, mode, the schedule and time zone, add-on choices and the cool-down</span></span></div>
    <div class="srow2 adv" data-plain><span class="nm"><b>Each bar's own</b><span class="ds">Wi-Fi, printer, board and LED strip, hotspot, Home Assistant and name</span></span></div>
    <div class="srow2" id="grleavebox" hidden><span class="nm"><b>Unlink this bar</b></span><button class="warnb" id="grleave">Unlink</button></div>
  </div>
  <div class="msg" id="grmsg"></div>
</details>
<details class="card adv" id="fold-ha">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M3.5 11 12 4l8.5 7"/><path d="M6 9.5V20h12V9.5"/><path d="M10 20v-5h4v5"/></svg></span><span class="tt"><h2>Home Assistant</h2><span class="sum" id="hasum"></span></span><i class="chev"></i></summary>
  <div class="prcard"><span class="kic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M3.5 11 12 4l8.5 7"/><path d="M6 9.5V20h12V9.5"/><path d="M10 20v-5h4v5"/></svg></span><span class="nm"><b id="hatitle"></b><span class="ds" id="hasub"></span></span><label class="swt"><input type="checkbox" id="haon" role="switch" aria-label="Home Assistant"><i></i></label></div>
  <div class="klist prsw adv" id="ctrlbox"><label class="srow2"><span class="nm"><b>Let other apps set the state</b><span class="ds tipped" id="ctrlsub">A dashboard or an automation sending the bar what to show. Off, the bar turns them away and follows the printer itself.</span></span><span class="swt"><input type="checkbox" id="ctrlon" role="switch"><i></i></span></label></div>
  <div class="lkhead" style="margin-top:22px"><b>MQTT broker</b></div>
  <div class="klist prsw setrows">
    <div class="srow2 stack"><span class="nm"><b>Address</b></span><input aria-label="Broker address" id="hahost" type="text" placeholder="e.g. 192.168.1.10" autocomplete="off"></div>
    <div class="srow2 short"><span class="nm"><b>Port</b></span><input aria-label="Broker port" id="haport" type="text" inputmode="numeric" placeholder="1883"></div>
    <div class="srow2 stack"><span class="nm"><b>User name</b></span><input aria-label="Broker user name" id="hauser" type="text" placeholder="If the broker has one" autocomplete="off"></div>
    <div class="srow2 stack adv" id="haprow"><span class="nm"><b>Discovery prefix</b></span><input aria-label="Discovery prefix" id="haprefix" type="text" placeholder="homeassistant"></div>
    <div class="srow2 stack"><span class="nm"><b>Password</b></span><span class="inb"><input aria-label="Broker password" id="hapass" type="password" placeholder="Empty keeps the saved one" autocomplete="new-password"><button class="go" id="hasave">Save</button></span></div>
  </div>
  <div class="adv">
  <div class="lkhead" data-plain style="margin-top:22px"><b>In Home Assistant</b><span>The bar appears by itself, under MQTT devices.</span></div>
  <div class="klist prsw" style="margin-top:12px" data-plain>
    <div class="srow2"><span class="nm"><b>A light</b><span class="ds">On, off, brightness, colour and effect. Pick &ldquo;Follow the printer&rdquo; to hand it back.</span></span></div>
    <div class="srow2"><span class="nm"><b>Sensors</b><span class="ds">What the bar is showing, the print&rsquo;s progress and its Wi-Fi signal.</span></span></div>
    <div class="srow2"><span class="nm"><b>Set it from an automation</b><span class="ds">Send <code>{"state":"printing","progress":42}</code> to <code id="hatopic"></code><code>/state/set</code></span></span></div>
  </div>
  </div>
  <div class="msg" id="hamsg"></div>
</details>

<details class="card" id="fold-wifi">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.8 16a5 5 0 0 1 6.4 0"/><path d="M12 19.5h.01" stroke-width="2.6"/></svg></span><span class="tt"><h2>Wi-Fi</h2><span class="sum" id="wifisum"></span></span><i class="chev"></i></summary>
  <div class="prcard"><span class="kic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.5 16a5 5 0 0 1 7 0"/><circle cx="12" cy="19.2" r="1.1"/></svg></span><span class="nm"><b id="wifititle"></b><span class="ds" id="wifisub"></span></span><button id="scan" hidden>Scan</button></div>
  <div class="lkhead" style="margin-top:22px"><b>Join a network</b></div>
  <div class="netlist" id="netlist"><div class="netempty"><span class="nm"><b>Networks around the bar</b><span class="ds">The bar looks for them when you ask. Its page may pause for a few seconds while it does.</span></span><button class="go" id="netscan">Scan</button></div></div>
  <div class="klist prsw setrows">
    <div class="srow2 stack"><span class="nm"><b>Network name</b></span><input aria-label="Network name" id="ssid" type="text" placeholder="2.4 GHz networks only" autocomplete="off" spellcheck="false" autocapitalize="off"></div>
    <div class="srow2 stack"><span class="nm"><b>Password</b></span><span class="inb"><input aria-label="Wi-Fi password" id="pass" type="password" autocomplete="off"><button class="go" id="wifi">Save and join</button></span></div>
  </div>
  <div class="msg" id="wifimsg"></div>
  <div class="adv" id="hostbox">
  <div class="lkhead" style="margin-top:22px"><b>Name on the network</b><span id="hosthint"></span></div>
  <div class="klist prsw setrows">
    <div class="srow2" id="clashrow" hidden><span class="nm"><b>Another bar has this address</b><span class="ds" id="clashds"></span></span><button class="go" id="clashfix"></button></div>
    <div class="srow2 stack"><span class="nm"><b>Open the page at</b></span><span class="inb"><span class="unit wide"><input id="hostname" type="text" autocomplete="off" spellcheck="false" autocapitalize="off" aria-label="Name on the network"><em>.local</em></span><button id="hostsave">Save</button></span></div>
  </div>
  </div>
  <div class="adv" id="fixbox">
  <div class="lkhead" style="margin-top:22px"><b>Address</b><span id="fixhint">Off, the router gives the bar its address.</span></div>
  <div class="klist prsw setrows" id="fixrows">
    <label class="srow2"><span class="nm"><b>Fixed address</b></span><span class="swt"><input type="checkbox" id="fixon" role="switch"><i></i></span></label>
    <div class="srow2 dep"><span class="nm"><b>Address</b></span><input aria-label="Fixed address" id="fixip" type="text" inputmode="decimal" autocomplete="off" spellcheck="false" placeholder="192.168.1.50"></div>
    <div class="srow2 dep"><span class="nm"><b>Router</b></span><input aria-label="Router address" id="fixgw" type="text" placeholder="Also called the gateway" inputmode="decimal" autocomplete="off" spellcheck="false"></div>
    <div class="srow2 dep"><span class="nm"><b>Mask</b></span><input aria-label="Subnet mask" id="fixmask" type="text" inputmode="decimal" autocomplete="off" spellcheck="false" placeholder="255.255.255.0"></div>
    <div class="srow2 dep stack"><span class="nm"><b>Name server</b></span><span class="inb"><input aria-label="Name server" id="fixdns" type="text" placeholder="Empty uses the router" inputmode="decimal" autocomplete="off" spellcheck="false"><button class="go" id="fixuse">Use this address</button></span></div>
  </div>
  <div class="msg" id="fixmsg"></div>
  </div>
  <div class="adv" id="apbox">
  <div class="lkhead" style="margin-top:26px"><b>The bar's own hotspot</b></div>
  <div class="prcard"><span class="kic" aria-hidden="true"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="2"/><path d="M7.8 7.8a6 6 0 0 0 0 8.4M16.2 7.8a6 6 0 0 1 0 8.4M5 5a10 10 0 0 0 0 14M19 5a10 10 0 0 1 0 14"/></svg></span><span class="nm"><b id="aptitle"></b><span class="ds" id="apsub"></span></span></div>
  <div class="klist prsw setrows">
    <div class="srow2"><span class="nm"><b>Turn it on</b></span><select aria-label="Hotspot" id="apmode"><option value="fallback">When Wi-Fi fails</option><option value="always">Always on</option></select></div>
    <div class="srow2 stack"><span class="nm"><b>Name</b></span><input aria-label="Hotspot name" id="apssid" type="text" autocomplete="off"></div>
    <div class="srow2 stack"><span class="nm"><b>New password</b></span><span class="inb"><input aria-label="Hotspot password" id="appass" type="password" placeholder="Empty keeps the saved one" autocomplete="new-password"><button id="apsave">Save</button></span></div>
  </div>
  <div class="msg" id="apmsg"></div>
  </div>
  <div class="adv" id="pwbox">
  <div class="lkhead" style="margin-top:26px"><b>Page password</b><span id="pwhint">Off, anyone on your network can open this page.</span></div>
  <div class="klist prsw setrows">
    <div class="srow2 stack"><span class="nm"><b>Password</b></span><span class="inb"><input aria-label="Page password" id="pagepw" type="password" placeholder="4+ characters" autocomplete="new-password"><button id="pwsave">Save</button><button id="pwoff" hidden>Remove</button></span></div>
  </div>
  <div class="msg" id="pwmsg"></div>
  </div>
</details>

<details class="card" id="fold-fw">
  <summary><span class="ic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="6" y="6" width="12" height="12" rx="2.5"/><path d="M9.5 2.5V6M14.5 2.5V6M9.5 18v3.5M14.5 18v3.5M2.5 9.5H6M2.5 14.5H6M18 9.5h3.5M18 14.5h3.5"/></svg></span><span class="tt"><h2>Firmware</h2><span class="sum" id="fwsum"></span></span><i class="chev"></i></summary>
  <div class="prcard"><span class="kic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="6" y="6" width="12" height="12" rx="2"/><path d="M9 2.5v3.5M15 2.5v3.5M9 18v3.5M15 18v3.5M2.5 9H6M2.5 15H6M18 9h3.5M18 15h3.5"/></svg></span><span class="nm"><b id="updtitle"></b><span class="ds" id="updsub"></span></span><button id="updcheck">Check for updates</button><button class="go" id="updinstall" hidden>Install</button></div>
  <div class="prog" id="updprog" hidden><i></i></div>
  <div id="fleetbox" hidden>
  <div class="lkhead" style="margin-top:22px"><b>All your bars</b></div>
  <div class="klist prsw"><div class="srow2"><span class="nm"><b id="fltitle"></b><span class="ds" id="flsub" aria-live="polite"></span></span><button id="flgo"></button></div><div id="flrows"></div></div>
  <div class="msg" id="flmsg"></div>
  </div>
  <div class="prstats fwst adv" id="slots"></div>
  <div class="klist prsw"><label class="srow2"><span class="nm"><b>Look for a new release once a day</b></span><span class="swt"><input type="checkbox" id="updauto" role="switch"><i></i></span></label><label class="srow2" id="updselfrow"><span class="nm"><b>Install it by itself</b><span class="ds" id="updselfds"></span></span><span class="swt"><input type="checkbox" id="updself" role="switch"><i></i></span></label><div class="srow2" id="updwin" hidden><span class="nm"><b>When</b></span><span class="sutimes"><input type="time" id="updfrom" aria-label="Install from"> to <input type="time" id="updto" aria-label="Install until"></span></div></div>
  <div class="lkhead" style="margin-top:22px"><b>Help make Panda State better</b></div>
  <div class="klist prsw"><label class="srow2"><span class="nm"><b>Share crash and usage reports</b><span class="ds" id="countds"><a href="#" id="countsee">See exactly what is sent</a></span></span><span class="swt"><input type="checkbox" id="counton" role="switch"><i></i></span></label></div>
  <div class="adv" id="boardbox">
  <div class="lkhead" style="margin-top:22px"><b>Board</b><span id="boardhint"></span></div>
  <div class="klist prsw setrows">
    <div class="srow2 stack"><span class="nm"><b>Board model</b></span><span class="inb"><select id="boardsel" aria-label="Board model"><option value="" disabled>Choose…</option><option value="p2">Panda Status P2</option><option value="status">Panda Status (original)</option><option value="lux">Panda Lux RGB</option><option value="rgb">Panda RGB Controller</option><option value="popstatus">PopStatus</option><option value="aura">Panda Aura A1</option><option value="auramini">Panda Aura A1 mini</option><option value="creator">Creator Status</option><option value="custom">My own board</option></select><button id="boardsave">Set</button></span></div>
    <div class="grp" id="ownrows" hidden>
    <div class="srow2"><span class="nm"><b>Data pin</b></span><select id="ownpin" aria-label="Data pin"></select></div>
    <div class="srow2 stack"><span class="nm"><b>Strip type</b><span class="ds" id="owntip"></span></span><select id="ownstrip" aria-label="Strip type"></select></div>
    <div class="srow2" id="ownledrow"><span class="nm"><b id="ownledb">Number of LEDs</b><span class="ds" id="ownledds"></span></span><span class="ledstep" role="group" aria-label="Number of LEDs"><button type="button" data-step="-1" aria-label="One fewer">−</button><input id="ownleds" type="text" inputmode="numeric" maxlength="5" autocomplete="off" aria-label="Number of LEDs"><button type="button" data-step="1" aria-label="One more">+</button></span></div>
    <div class="srow2"><span class="nm"><b>Power pin</b></span><select id="ownpower" aria-label="Power pin"></select></div>
    </div>
  </div>
  <div class="msg" id="boardmsg" role="status"></div>
  </div>
  <div class="adv" id="filebox">
  <div class="lkhead" style="margin-top:22px"><b>Install a file</b></div>
  <div class="fzrow"><label class="fzone"><input id="bin" type="file" accept=".bin"><span class="fzic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M12 15V4M7.5 8.5 12 4l4.5 4.5M5 15v3.5A1.5 1.5 0 0 0 6.5 20h11a1.5 1.5 0 0 0 1.5-1.5V15"/></svg></span><span class="nm"><b id="binname">Choose a .bin file</b><span class="ds" id="binsize">or drop it here</span></span></label><button id="up">Install file</button></div>
  </div>
  <div class="lkhead" style="margin-top:22px"><b>If something is wrong</b></div>
  <div class="klist prsw fwact">
    <div class="srow2 adv" id="slotrow"><span class="nm"><b>The firmware in the other slot</b></span><span class="btns"><button id="backup" title="Saves a copy of the stock firmware to this device. Keep it: an update later writes over where it is kept, and Install file puts it back.">Dump stock firmware</button><button id="other">Switch to the stock firmware</button></span></div>
    <div class="srow2"><span class="nm"><b>Report</b></span><span class="btns"><button id="report" title="Downloads a report of what the bar is doing and what has gone wrong lately. It holds no Wi-Fi name or password, access code, serial number or Home Assistant login.">Save a report</button></span></div>
    <div class="srow2 adv"><span class="nm"><b>First set-up</b></span><span class="btns"><button id="suagain">Run it again</button></span></div>
    <div class="srow2"><span class="nm"><b>Restart</b></span><span class="btns"><button id="reboot">Restart</button></span></div>
    <div class="srow2"><span class="nm"><b>Reset settings</b></span><span class="btns"><button class="warnb" id="factory">Reset settings</button></span></div>
  </div>
  <div class="msg" id="fwmsg"></div>
</details>

</main>
<nav class="tabbar" aria-label="Parts of the page">
  <button data-tab="bar" aria-current="page"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="2.5" y="8.5" width="19" height="7" rx="3.5"/><path d="M7 12h.01M10.3 12h.01M13.6 12h.01M17 12h.01" stroke-width="2.6"/></svg>Bar</button><button data-tab="looks"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="8.6" r="5.4"/><circle cx="8.4" cy="14.8" r="5.4"/><circle cx="15.6" cy="14.8" r="5.4"/></svg>Looks</button><button data-tab="addons"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3.5" y="3.5" width="7" height="7" rx="2"/><rect x="13.5" y="3.5" width="7" height="7" rx="2"/><rect x="3.5" y="13.5" width="7" height="7" rx="2"/><path d="M17 13.5v7M13.5 17h7"/></svg>Add-ons</button><button data-tab="settings"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 7h9M18 7h2M4 17h3M12 17h8"/><circle cx="15.5" cy="7" r="2.3"/><circle cx="9.5" cy="17" r="2.3"/></svg>Settings</button>
</nav>
<div class="modal" id="modal" hidden><div class="sheet" role="dialog" aria-modal="true" aria-labelledby="mtitle">
  <h3 id="mtitle"></h3><div class="sub" id="msub"></div><div id="mbody"></div>
  <div class="prog" id="mprog" hidden><i></i></div><div class="msg" id="mmsg"></div>
  <div class="line mbtns"><button id="mcancel">Cancel</button><button class="go" id="mok">Add</button></div>
</div></div>
<script>
const $=(id)=>document.getElementById(id);
/* --c is the colour of the look that is showing; --ct is the same for words and icons. A white look on a light page, or a near-black one on a dark page, could not be read, so it moves towards black or white until it stands out three to one. */
let inkNow='#64748b';
function paintInk(hex){
  if(/^#[0-9a-f]{6}$/i.test(hex))inkNow=hex;
  const st=document.documentElement.style,light=getComputedStyle(document.documentElement).getPropertyValue('--scheme').trim()==='light',to=light?0:255,back=light?0.87:0.005;
  const lum=c=>{const l=c.map(v=>(v/=255)<=0.04045?v/12.92:Math.pow((v+0.055)/1.055,2.4));return 0.2126*l[0]+0.7152*l[1]+0.0722*l[2];};
  const from=[1,3,5].map(i=>parseInt(inkNow.substr(i,2),16));let c=from;
  for(let k=0.05;k<1;k+=0.05){const a=lum(c);if((Math.max(a,back)+0.05)/(Math.min(a,back)+0.05)>=3)break;c=from.map(v=>Math.round(v+(to-v)*k));}
  st.setProperty('--c',inkNow);st.setProperty('--ct','rgb('+c.join(',')+')');
}
const post=(path,body)=>fetch(path,{method:'POST',headers:{'content-type':'application/json'},body:JSON.stringify(body||{})}).then(r=>r.json()).catch(()=>({ok:false,message:'The bar did not answer'})).then(r=>{if(!r.ok&&path==='/api/config')unsaved(r.message);return r;});
/* A setting the bar did not take: the page goes back to what the bar really has, and says so, so it never shows a change that was not made. */
function unsaved(why){busy=0;const a=document.activeElement;if(a&&a.blur&&a!==document.body)a.blur();const t=$('toast');t.textContent='Not saved'+(why?': '+why:'')+'. Put back as it was.';t.hidden=false;clearTimeout(t.tm);t.tm=setTimeout(()=>t.hidden=true,6000);setTimeout(tick,50);}
/* Firmware in the other slot that is not Panda State and carries only its build tool's name, as most made for ordinary ESP32 boards does, or whatever an own board had: "old", not a maker's stock. */
const unnamed=o=>!!o&&!o.ours&&!o.panda&&o.project==='arduino-lib-builder';
const plainName=o=>unnamed(o)||(!!o&&!!o.project&&!o.ours&&!o.panda&&!!last&&last.board==='custom');
let newBoard=null;   // the stock firmware of a board Panda State does not know yet, for the banner's buttons
let boardShown=null;   // the board last put in the Firmware section's chooser, so a refresh does not undo a choice being made
const STATES=['idle','preparing','printing','paused','finished','cooling','ready','error','offline'];
/* What a state that is switched off gives way to (the firmware's ST_INSTEAD). */
const INSTEAD={idle:'dark',preparing:'printing',printing:'idle',paused:'printing',finished:'ready',cooling:'finished',ready:'idle',error:'idle',offline:'dark'};
/* Ready off stays on Finished, if that is on. */
const insteadOf=(n,st)=>n==='ready'&&st.finished&&st.finished.on!==false?'finished':INSTEAD[n];
const NOTE={preparing:'heating, levelling and calibrating before the first layer'};
let built=false, busy=0, builtBoard='';
document.addEventListener('input',()=>{busy=Date.now();},true);   // a slider being dragged, too: a refresh in the middle moved it back
const bar=$('bar'); for(let i=0;i<25;i++) bar.appendChild(document.createElement('i'));
const PIN=[];for(let i=0;i<25;i++)PIN.push($('pinbar').appendChild(document.createElement('i')));
/* The glow's colours glide to each new reading over the time until the next, drawn only while they are moving. */
const WALL=(()=>{const cv=document.querySelector('.glow').appendChild(document.createElement('canvas'));cv.width=25;cv.height=1;
  const cx=cv.getContext('2d'),img=cx.createImageData(25,1),now=new Float32Array(100),want=new Float32Array(100);let from=null,at=0,run=false;
  function step(t){const k=Math.min(1,(t-at)/FD);for(let j=0;j<100;j++)img.data[j]=from[j]+(want[j]-from[j])*k;cx.putImageData(img,0,0);if(k<1)requestAnimationFrame(step);else{now.set(want);run=false;}}
  return hex=>{for(let i=0;i<25;i++){const v=parseInt(hex.substr(i*6,6),16);want.set(v?[v>>16,v>>8&255,v&255,255]:[0,0,0,0],i*4);}
    for(let j=0;j<100;j++)now[j]=img.data[j];from=Float32Array.from(now);at=performance.now();if(!run){run=true;requestAnimationFrame(step);}};})();
let pinPast=false;
/* On a phone the other tabs have no strip of their own, so the pinned one stays up there (without Top: the tab bar goes back). */
function pinShow(){const other=phone.matches&&document.body.dataset.tab!=='bar';document.body.classList.toggle('pinned',other);$('pin').hidden=!(other||pinPast);}
new IntersectionObserver(e=>{pinPast=!e[0].isIntersecting&&e[0].boundingClientRect.top<=0&&getComputedStyle($('now')).display!=='none';pinShow();}).observe(bar);
$('pintop').onclick=()=>window.scrollTo({top:0,behavior:'smooth'});

/* What each state is for, said where it is set. */
const NOTES={idle:'Shown when the printer has nothing to do.',preparing:'Heating, levelling and calibrating before the first layer.',printing:'Shown while a print is running. The fill follows the print\u2019s progress.',paused:'Shown while a print is paused.',finished:'Shown after a print while Cooling or Ready is switched off.',cooling:'After a print, while the bed cools. A fill drains as it does.',ready:'The print is done and cool, ready to take off. Idle takes over after two hours.',error:'Shown when the printer stops for a problem.',offline:'Shown when the bar cannot reach the printer.'};
const cap=t=>t.charAt(0).toUpperCase()+t.slice(1),lowFirst=t=>t.replace(/^[A-Z](?=[a-z ])/,c=>c.toLowerCase());   // not the L of LED
const fxName=(fx,name)=>fx==='newyear'?'New Year':fx==='marquee'?(name==='cooling'?'Drains, with a moving band':'Fill with a moving band'):fx==='fill'?(name==='cooling'?'Drains as the bed cools':'Fill with progress'):cap(fx);
/* Ready-made looks: a colour for every state. Apply sends only the colours, so each state keeps its effect and speed. */
const LOOKS={Classic:{idle:'#DCE3EE',preparing:'#C77DFF',printing:'#3BA3FF',paused:'#FFC83D',finished:'#35D07F',cooling:'#4FD8E8',ready:'#35D07F',error:'#FF5A5A',offline:'#3A4150'},
  Warm:{idle:'#FFB27A',preparing:'#FFD27A',printing:'#FF8A3D',paused:'#FFC83D',finished:'#FFE9A8',cooling:'#FFB27A',ready:'#FFE9A8',error:'#FF5A5A',offline:'#3A4150'},
  Neon:{idle:'#C77DFF',preparing:'#B04FFF',printing:'#FF4FD8',paused:'#3BE8FF',finished:'#7CFF6B',cooling:'#3BE8FF',ready:'#7CFF6B',error:'#FF3B3B',offline:'#3A4150'},
  Quiet:{idle:'#6B7382',preparing:'#A9B2C1',printing:'#DCE3EE',paused:'#A9B2C1',finished:'#F2F4F8',cooling:'#A9B2C1',ready:'#F2F4F8',error:'#FF5A5A',offline:'#2A2F3A'}};
const ROWS={};
function buildPresets(){
  $('presets').innerHTML=Object.entries(LOOKS).map(([n,c])=>'<div class="pre" data-look="'+n+'"><span class="pn"><b>'+n+'</b><span class="pd" aria-hidden="true">'+['idle','printing','paused','finished','error'].map(k=>'<i style="background:'+c[k]+'"></i>').join('')+'</span></span><span class="pa"></span></div>').join('');
}
async function applyLook(name){
  const L=LOOKS[name],before={},states={};
  for(const n of STATES){before[n]={colour:ROWS[n].colour.value};states[n]={colour:L[n]};}
  busy=Date.now();const r=await post('/api/config',{states});
  if(!r.ok){$('cfgmsg').textContent=r.message||'Not saved';return;}
  for(const n of STATES)ROWS[n].set({colour:L[n]});
  undoLook={name,before};markPresets();
}
/* The ready-made look the colours match now, if any, is marked on its card, with Undo there just after it was applied. Read from the colours, so it is right after a reload and goes as soon as a colour is changed by hand. */
let undoLook=null;
$('preundo').onclick=async()=>{if(!undoLook)return;const before=undoLook.before;busy=Date.now();const r2=await post('/api/config',{states:before});if(r2.ok){undoLook=null;for(const k of STATES)ROWS[k].set(before[k]);markPresets();}else $('cfgmsg').textContent=r2.message||'Not saved';};
function markPresets(){
  const cur=n=>(ROWS[n]?ROWS[n].colour.value:'').toLowerCase();
  const inUse=Object.keys(LOOKS).find(k=>STATES.every(n=>cur(n)===LOOKS[k][n].toLowerCase()));
  if(undoLook&&undoLook.name!==inUse)undoLook=null;
  $('presets').querySelectorAll('.pre').forEach(p=>{const n=p.dataset.look,on=n===inUse;p.classList.toggle('on',on);
    const want=on?'on':'off';if(p.dataset.m===want)return;p.dataset.m=want;
    p.querySelector('.pa').innerHTML=on?'<span class="inuse"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="m5 12.5 4.5 4.5L19 7.5"/></svg>In use</span>'
      :'<button class="apply" aria-label="Apply the '+n+' look">Apply</button>';
    const a=p.querySelector('.apply');if(a)a.onclick=()=>applyLook(n);
  });
  $('premsg').hidden=!undoLook;if(undoLook)$('premsgt').textContent='Every state now has '+undoLook.name+'\u2019s colours.';
}
/* One state's row. Only the control that changed is sent: a page left open would otherwise write its old colour and effect back over ones set since from somewhere else. */
/* Kinds of error (1.0): a Bambu printer says what went wrong, and each kind can have its own colour and effect. Speed, brightness and timing stay Error's. */
const KINDS=[['plate','A problem on the build plate','<path d="M2.5 12s3.5-6.5 9.5-6.5 9.5 6.5 9.5 6.5-3.5 6.5-9.5 6.5S2.5 12 2.5 12z"/><circle cx="12" cy="12" r="2.8"/>'],
  ['filament','Filament or the AMS','<circle cx="12" cy="12" r="8.5"/><circle cx="12" cy="12" r="2.5"/><path d="M12 3.5v6.5"/>'],
  ['printer','The printer itself','<rect x="3" y="3" width="18" height="18" rx="3"/><path d="M7 7.5h10M12 7.5v4.5M10.5 12h3M7 17h10"/>']];
function errorKinds(s,row,q,speed){
  const ek=s.config.errorKinds,wrap=document.createElement('div');wrap.className='kinds';
  wrap.innerHTML='<div class="lkhead"><b>Kinds of error</b></div><div class="klist">'
    +KINDS.map(([k,t,ic])=>'<div class="krow" data-k="'+k+'"><label class="swt"><input type="checkbox" role="switch" aria-label="Own look for '+t.toLowerCase()+'"><i></i></label><span class="kic" aria-hidden="true"><svg viewBox="0 0 24 24">'+ic+'</svg></span><span class="nm"><b>'+t+'</b></span><span class="sw live" aria-hidden="true">'+'<i></i>'.repeat(25)+'</span><label class="kc" title="Colour"><input type="color" aria-label="'+t+' colour"><i></i></label><select class="kfx" aria-label="'+t+' effect">'+s.effects.map(e=>'<option value="'+e+'">'+fxName(e,'error')+'</option>').join('')+'</select><span class="kuse">Uses the error look above</span></div>').join('')
    +'</div><div class="knote">Any other error uses the look above. Klipper only says when the printer itself has a fault.</div>';
  q('.sfoot').before(wrap);
  q('.sfoot .copy').insertAdjacentHTML('beforebegin','<select class="trykind" aria-label="Try a kind of error on the bar"><option value="" hidden>Try a kind</option>'+KINDS.map(([k,t])=>'<option value="'+k+'">'+t+'</option>').join('')+'</select>');
  const tk=q('.trykind');tk.onchange=()=>{const k=tk.value;tk.value='';if(k)post('/api/preview',{state:'error',kind:k,progress:60,seconds:8});};
  const rows=[...wrap.querySelectorAll('.krow')];
  const paintK=()=>rows.forEach(r=>{const [on,col]=r.querySelectorAll('input'),fx=r.querySelector('.kfx'),sw=r.querySelector('.sw');
    r.classList.toggle('off',!on.checked);r.querySelector('.kc i').style.background=col.value;lookStrip(sw,fx.value,col.value,null);sw.sim=lookSim({colour:col.value,colour2:null,effect:fx.value,speed:+speed.value});});
  rows.forEach(r=>{const k=r.dataset.k,o=ek[k]||{},[on,col]=r.querySelectorAll('input'),fx=r.querySelector('.kfx');
    on.checked=!!o.on;col.value=(o.colour||'#ff0000').toLowerCase();fx.value=o.effect||'flash';
    const save=async(one)=>{busy=Date.now();paintK();if(row.paintRow)row.paintRow();const r2=await post('/api/config',{errorKinds:{[k]:one}});$('cfgmsg').textContent=r2.ok?'Saved':(r2.message||'Not saved');};
    on.onchange=()=>save({on:on.checked});col.oninput=paintK;col.onchange=()=>save({colour:col.value});fx.onchange=()=>save({effect:fx.value});});
  row.kindsPaint=paintK;
  row.kindsOn=()=>{const n=rows.filter(r=>r.querySelector('input').checked).length;return n?' \u00b7 '+(n===1?'one kind has its own look':(n===2?'two':'three')+' kinds have their own look'):'';};
}
function stateRow(s,name){
  const look=s.config.states[name],row=document.createElement('div');row.className='str';
  const then=name==='idle'||name==='offline'?(s.config.schedule&&s.config.schedule.timeUp?'dimmed':'dark'):'idle',FIVE=['fill','solid','breathe','chase','rainbow'];
  const lims=[0,5,10,15,30,60,120,240,480];if(look.limit&&!lims.includes(+look.limit))lims.push(+look.limit);
  row.innerHTML='<div class="strh"><label class="swt" title="Switched off, the bar skips this state"><input type="checkbox" role="switch" aria-label="Show the '+name+' state"><i></i><span class="swl">Show this state</span></label>'
    +'<button class="nmb" aria-expanded="false"><span class="sq"></span><span class="nm"><b>'+cap(name)+'</b><span class="ds"></span></span><span class="sw live" aria-hidden="true">'+'<i></i>'.repeat(25)+'</span><span class="dots" aria-hidden="true"><i></i><i></i></span><span class="exp" aria-hidden="true"></span></button></div>'
    +'<div class="strb" hidden><div class="fields">'
    +'<label class="f"><span class="fl">Colour</span><span class="cf"><input type="color" aria-label="'+name+' colour"><i></i><span class="hx"></span><span class="cfd"><b>Colour</b><span class="c1s"></span></span></span></label>'
    +'<label class="f"><span class="fl"><span class="c2l"></span></span><span class="cf"><input type="color" aria-label="'+name+' second colour"><i></i><span class="hx"></span><span class="cfd"><b>Second colour</b><span class="c2s"></span></span><button type="button" class="c2x" aria-label="No second colour" title="No second colour">Not set</button></span></label>'
    +'<div class="f fx"><span class="fl">Effect</span><span class="chips"></span><select aria-label="'+name+' effect"></select></div>'
    +'<div class="f"><span class="fl">Speed</span><span class="rng"><input type="range" min="1" max="100" aria-label="'+name+' speed"><b></b></span></div>'
    +'<div class="f"><span class="fl">Brightness</span><span class="rng"><input type="range" min="0" max="100" step="5" aria-label="'+name+' brightness"><b></b></span></div>'
    +'<div class="f"><span class="fl">Show it for</span><select class="lim" aria-label="How long '+name+' is shown">'+lims.sort((a,b)=>a-b).map(m=>'<option value="'+m+'">'+(m?(m>=60&&m%60===0?m/60+(m===60?' hour':' hours'):m+(m===1?' minute':' minutes'))+', then '+then:'As long as it lasts')+'</option>').join('')+'</select></div>'
    +'</div><div class="lrows"><label class="lrow"><span>Brightness</span><b class="lvv"></b><select class="lvsel" aria-label="'+name+' brightness">'+[0,100,95,90,85,80,75,70,65,60,55,50,45,40,35,30,25,20,15,10,5].map(v=>'<option value="'+v+'">'+(v?v+'%':'The bar\u2019s own')+'</option>').join('')+'</select></label><label class="lrow"><span>Show it for</span><b class="limv"></b><select class="limsel" aria-label="How long '+name+' is shown"></select></label></div><div class="sfoot"><span class="stnote">'+NOTES[name]+'</span><select class="copy" aria-label="Copy this look to another state"><option value="" hidden>Copy to another state</option>'+STATES.filter(n=>n!==name).map(n=>'<option value="'+n+'">'+cap(n)+'</option>').join('')+'</select><button class="go try">Try on the bar</button></div></div>';
  const q=c=>row.querySelector(c),lvsel=q('.lvsel'),limsel=q('.limsel'),on=q('.swt input'),nmb=q('.nmb'),sw=q('.sw'),ds=q('.ds'),dots=q('.dots').children,body=q('.strb'),cfs=row.querySelectorAll('.cf');
  const [colour,colour2]=[...row.querySelectorAll('.cf input')],fx=q('.fx select'),chips=q('.chips'),[speed,level]=[...row.querySelectorAll('.rng input')],limit=q('.lim'),copy=q('.copy');
  if(name==='error'&&s.config.errorKinds)errorKinds(s,row,q,speed);
  for(const e of s.effects){const o=document.createElement('option');o.value=e;o.textContent=fxName(e,name);fx.appendChild(o);}
  limsel.innerHTML=q('.lim').innerHTML;
  colour.value=look.colour.toLowerCase();colour2.value=look.colour2.toLowerCase();fx.value=look.effect;speed.value=look.speed;level.value=look.level||0;limit.value=String(look.limit||0);on.checked=look.on!==false;
  /* The second colour counts only once it has been chosen: until then it follows the first, and a fill shows the strip's dark behind it. */
  let own=!look.colour2Auto&&!look.colour2None,none=!!look.colour2None;
  const paintChips=()=>{const five=FIVE.includes(fx.value)?FIVE:[fx.value,...FIVE.slice(1)];
    chips.innerHTML=five.map(e=>'<button data-fx="'+e+'" aria-pressed="'+(e===fx.value)+'">'+(e==='fill'?'Fill':e)+'</button>').join('')+'<button class="all">All '+s.effects.length+' \u203a</button>';
    chips.querySelectorAll('[data-fx]').forEach(b=>b.onclick=()=>{fx.value=b.dataset.fx;fx.onchange();});chips.lastChild.onclick=()=>q('.fx').classList.toggle('showall');};
  const paint=()=>{const isF=fx.value==='fill'||fx.value==='marquee',bg=isF&&(!own||none),c2=bg?'#1A1D25':none?colour.value:colour2.value,c2v=bg?null:none?colour.value:colour2.value;
    lookStrip(sw,fx.value,colour.value,c2v);sw.sim=lookSim({colour:colour.value,colour2:c2v,effect:fx.value,speed:+speed.value});
    ds.textContent=!on.checked?'Skipped: '+(insteadOf(name,s.config.states)==='dark'?'the bar goes dark':'shows the '+insteadOf(name,s.config.states)+' look instead')
      :fxName(fx.value,name)+(fx.value==='solid'?'':' \u00b7 speed '+speed.value)+(+level.value?' \u00b7 '+level.value+'%':'')+(+limit.value?' \u00b7 then '+then+' after '+limit.selectedOptions[0].textContent.split(',')[0]:'')+(row.kindsOn?row.kindsOn():'');
    row.classList.toggle('off',!on.checked);q('.sq').style.background=colour.value;dots[0].style.background=colour.value;dots[1].style.background=none||bg?'':c2;dots[1].classList.toggle('unset',none||bg);
    cfs[0].querySelector('i').style.background=colour.value;cfs[0].querySelector('.hx').textContent=colour.value.toUpperCase();
    cfs[1].querySelector('i').style.background=none||bg?'':c2;cfs[1].classList.toggle('unset',none||bg);cfs[1].querySelector('.hx').textContent=none||bg?'Not set':colour2.value.toUpperCase();
    q('.c2l').textContent=isF?'Behind the fill':'Second colour';q('.c1s').textContent=isF?'The filled part':'The main colour';q('.c2s').textContent=none||bg?(isF?'Dark behind':'Main colour only'):isF?'Behind the fill':'Two-colour effects';q('.c2x').hidden=none||bg;
    if(row.kindsPaint)row.kindsPaint();speed.nextSibling.textContent=speed.value;q('.sq').style.color=colour.value;
    lvsel.value=String(level.value);q('.lvv').textContent=+level.value?level.value+'%':'The bar\u2019s own';limsel.value=limit.value;q('.limv').textContent=limit.selectedOptions[0].textContent.replace(/,.*/,'');level.nextSibling.textContent=+level.value?level.value+'%':'The bar\u2019s';paintChips();};
  const save=async(one)=>{busy=Date.now();paint();const r=await post('/api/config',{states:{[name]:one}});$('cfgmsg').textContent=r.ok?'Saved':(r.message||'Not saved');};
  colour.onchange=()=>{save({colour:colour.value});markPresets();};fx.onchange=()=>save({effect:fx.value});speed.onchange=()=>save({speed:+speed.value});colour2.onchange=()=>{own=true;none=false;save({colour2:colour2.value});};q('.c2x').onclick=e=>{e.preventDefault();e.stopPropagation();none=true;save({colour2:'none'});};
  level.onchange=()=>save({level:+level.value});limit.onchange=()=>save({limit:+limit.value});on.onchange=()=>save({on:on.checked});
  lvsel.onchange=()=>{level.value=lvsel.value;level.onchange();};limsel.onchange=()=>{limit.value=limsel.value;limit.onchange();};
  speed.oninput=paint;level.oninput=paint;colour.oninput=paint;colour2.oninput=()=>{own=true;none=false;paint();};
  q('.try').onclick=()=>post('/api/preview',{state:name,progress:60,seconds:8});
  copy.onchange=async()=>{const to=copy.value;copy.value='';if(!to)return;const one={colour:colour.value,effect:fx.value,speed:+speed.value};if(own)one.colour2=colour2.value;
    busy=Date.now();const r=await post('/api/config',{states:{[to]:one}});if(r.ok)ROWS[to].set(one);$('cfgmsg').textContent=r.ok?'Copied to '+cap(to):(r.message||'Not saved');};
  const swt=q('.swt'),shut=()=>{if(swt.parentNode!==q('.strh'))q('.strh').prepend(swt);row.classList.remove('open');body.hidden=true;nmb.setAttribute('aria-expanded','false');};
  nmb.onclick=()=>{if(row.classList.contains('open')){shut();return;}
    for(const n in ROWS)if(n!==name)ROWS[n].shut();row.classList.add('open');body.hidden=false;nmb.setAttribute('aria-expanded','true');
    if(phone.matches){document.body.classList.add('instate');$('pt').textContent=cap(name);$('pts').textContent=NOTES[name];$('back').textContent='Looks';$('back').hidden=false;document.querySelector('.ptitle').appendChild(swt);window.scrollTo(0,0);}};
  sw.classList.add('live');sw.repaint=paint;row.paintRow=paint;
  ROWS[name]={colour,shut,set(o){if(o.colour)colour.value=o.colour.toLowerCase();if(o.colour2){colour2.value=o.colour2.toLowerCase();own=true;}if(o.effect)fx.value=o.effect;if(o.speed)speed.value=o.speed;paint();}};
  paint();infoLook(row,fx);return row;
}
function build(s){
  built=true;builtBoard=s.board;
  $('rows').innerHTML='';buildPresets();for(const name of STATES)$('rows').appendChild(stateRow(s,name));markPresets();
  for(const o of ['GRB','RGB','BRG','BGR','RBG','GBR']){const e=document.createElement('option');e.value=e.textContent=o;$('order').appendChild(e);}
  $('order').value=s.config.order; $('rev').checked=s.config.reversed;$('glow').checked=GLOW=s.config.glow!==false; $('bri').value=s.config.brightness;
  $('prtype').value=s.printer.type||'bambu'; showPrType();
  if(s.printer.type==='klipper'){$('klhost').value=s.printer.ip||'';$('klport').value=s.printer.port||7125;}else{$('prip').value=s.printer.ip||''; $('prsn').value=s.printer.serial||'';}
  const h=s.homeAssistant; haOn=h.on; paintHa(); $('hahost').value=h.host; $('haport').value=h.port; $('hauser').value=h.user; $('haprefix').value=h.prefix; $('hatopic').textContent=h.topic;

  const p2=ownMic(s),grouped=!!(s.group&&s.group.members&&s.group.members.length); const showMusic=p2||grouped||s.mode==='music'||!!(s.config.music&&s.config.music.idle); $('moderow').hidden=!showMusic; $('fold-music').hidden=!showMusic; $('sl-musicb').hidden=!showMusic;
  chipFill(s);$('boardask').hidden=!!s.board; if(boardShown!==s.board){boardShown=s.board;$('boardsel').value=s.board;ownFill(s);}
  /* Installed over stock firmware that names a board this is not made for: said plainly, with the way back, before anyone picks a board it is not. */
  const os=s.otherSlot||{}, alien=!s.board&&!onlyOwn(s)&&os.project&&!os.ours&&!os.panda&&!plainName(os)?os.project:'';
  /* A board Panda State does not know yet: the owner can help add it (a copy of the stock firmware shows how the board is wired), then go back. */
  $('boardgo').hidden=!!alien; $('newbtns').hidden=!alien; newBoard=alien?os:null; $('boardask').classList.toggle('new',!!alien);
  if(alien){const t=document.createElement('b');t.textContent='A board Panda State does not know yet';
    $('boardasktext').replaceChildren(t,'Its stock firmware calls itself "'+alien+'", so the lights are left off. To help add it: save a copy of the stock firmware, tell us about the board, then switch back to stock.');}
  else $('boardasktext').textContent=onlyOwn(s)?'The lights are off until you say how your light strip is wired.':'This bar could not tell which board it is, so its lights are off until you say.';
  $('boardgo').textContent=onlyOwn(s)?'Set up the strip':'Choose the board';
  $('boardhint').textContent=s.board?({stock:'Named by the stock firmware.',panda:'Carried over from the last Panda State.',owner:'Set by you.'}[s.boardHow]||'')+' Change it only if the lights do not work.':alien?'Panda State is made for the boards listed. If this is not one of them, do not choose one (it would drive pins that are something else on this board): go back to the stock firmware with the button below. If it is one of them under another name, choose it and press Set. If it is your own ESP32-C3 board with a light strip on it, choose My own board.':onlyOwn(s)?'Say how your light strip is wired and press Set: the board restarts and the lights come on.':'Nothing on the bar says which board it is. Choose it and press Set: the bar restarts and the lights come on.';
  if(s.board==='rgb'){$('splitrow').hidden=false;$('split').checked=s.config.split;} $('cmin').value=s.config.cool.minutes; $('doorend').checked=!!s.config.doorEndsFinish; $('pauseerr').checked=!!s.config.pauseError; $('prfollow').checked=s.config.followPrinter!==false; $('cbed').value=s.config.cool.target;
  const sc=s.config.schedule; schedOn=sc.enabled; paintSched(); $('lighton').checked=!!sc.light; $('tuplvl').value=sc.timeUp||0; $('schfrom').value=sc.from; $('schto').value=sc.to; $('schlvl').value=sc.level;
  /* The zone list: the saved one first if it is not a listed zone, then the browser's own, then the table. */
  const add=(label,tz,zone,pick)=>{const o=document.createElement('option');o.textContent=label;o.value=tz;o.dataset.zone=zone;$('zone').appendChild(o);if(pick)o.selected=true;};
  const saved=s.config.time; let picked=false;
  for(const [zone,tz] of Object.entries(ZONES)){const pick=!picked&&zone===saved.zone&&tz===saved.tz;add(zone.replace(/_/g,' '),tz,zone,pick);picked=picked||pick;}
  if(!ZONES[myZone]){const [label,tz]=fixedZone();const pick=!picked&&tz===saved.tz;add(label,tz,label,pick);picked=picked||pick;}
  if(!picked) add(saved.zone+' (saved)',saved.tz,saved.zone,true);
  /* A bar that has never been told its zone is offered the browser's, but nothing is saved until Save or a change. */
  if(saved.tz==='UTC0'&&ZONES[myZone]) [...$('zone').options].forEach(o=>{if(o.dataset.zone===myZone)o.selected=true;});
}
/* Time zones as the rule strings the bar's clock understands (they carry the daylight-saving dates). The browser's own zone is picked if it is in the list; otherwise its current offset is offered, which will not follow daylight saving. */
const ZONES={'UTC':'UTC0','Australia/Melbourne':'AEST-10AEDT,M10.1.0,M4.1.0/3','Australia/Sydney':'AEST-10AEDT,M10.1.0,M4.1.0/3','Australia/Hobart':'AEST-10AEDT,M10.1.0,M4.1.0/3','Australia/Brisbane':'AEST-10','Australia/Adelaide':'ACST-9:30ACDT,M10.1.0,M4.1.0/3','Australia/Darwin':'ACST-9:30','Australia/Perth':'AWST-8','Pacific/Auckland':'NZST-12NZDT,M9.5.0,M4.1.0/3','Asia/Tokyo':'JST-9','Asia/Seoul':'KST-9','Asia/Shanghai':'CST-8','Asia/Hong_Kong':'HKT-8','Asia/Singapore':'<+08>-8','Asia/Kolkata':'IST-5:30','Asia/Dubai':'<+04>-4','Europe/London':'GMT0BST,M3.5.0/1,M10.5.0','Europe/Dublin':'GMT0IST,M3.5.0/1,M10.5.0','Europe/Lisbon':'WET0WEST,M3.5.0/1,M10.5.0','Europe/Paris':'CET-1CEST,M3.5.0,M10.5.0/3','Europe/Berlin':'CET-1CEST,M3.5.0,M10.5.0/3','Europe/Amsterdam':'CET-1CEST,M3.5.0,M10.5.0/3','Europe/Madrid':'CET-1CEST,M3.5.0,M10.5.0/3','Europe/Rome':'CET-1CEST,M3.5.0,M10.5.0/3','Europe/Stockholm':'CET-1CEST,M3.5.0,M10.5.0/3','Europe/Warsaw':'CET-1CEST,M3.5.0,M10.5.0/3','Europe/Helsinki':'EET-2EEST,M3.5.0/3,M10.5.0/4','Europe/Athens':'EET-2EEST,M3.5.0/3,M10.5.0/4','America/New_York':'EST5EDT,M3.2.0,M11.1.0','America/Toronto':'EST5EDT,M3.2.0,M11.1.0','America/Chicago':'CST6CDT,M3.2.0,M11.1.0','America/Denver':'MST7MDT,M3.2.0,M11.1.0','America/Phoenix':'MST7','America/Los_Angeles':'PST8PDT,M3.2.0,M11.1.0','America/Vancouver':'PST8PDT,M3.2.0,M11.1.0','America/Anchorage':'AKST9AKDT,M3.2.0,M11.1.0','Pacific/Honolulu':'HST10','America/Sao_Paulo':'<-03>3'};
/* A still of an effect in two colours, for a state's card: not the bar's drawing, just enough to tell them apart. */
function lookStrip(sw,fx,a,b){const dim='#1a2029',hue=i=>'hsl('+Math.round(i*14.4)+',90%,58%)';
  const at={solid:()=>a,breathe:i=>i%4<2?a:b,fill:i=>i<15?a:b?`color-mix(in srgb,${b} 40%,${dim})`:dim,flash:()=>a,chase:i=>i%8<2?a:dim,rainbow:hue,gradient:i=>i<12?a:b,waves:i=>i%5<3?a:b,scroll:i=>i%6<3?a:b,
    theatre:i=>i%3===0?a:b,scanner:i=>i>9&&i<15?a:dim,meteor:i=>i<9?(i>5?a:b):dim,fire:i=>['#ffe08a','#ffb347','#ff7a1a','#e53b10','#8a1b08','#3a0b04'][Math.min(5,Math.floor(i/4))],
    twinkle:i=>i%5===1?a:dim,sparkle:i=>i%4===2?'#ffffff':a,rain:i=>i%6===4?a:dim,aurora:i=>i%6<3?a:b,heartbeat:i=>i<12?a:b,strobe:i=>i%2?a:dim,candle:i=>i%3?a:b,ripple:i=>Math.abs(i-12)%4<2?a:b,stack:i=>i<10?a:b,fade:()=>a,plasma:i=>i%7<4?a:b,lava:i=>i%9<5?a:b,juggle:i=>i===4||i===13||i===20?a:dim,bounce:i=>i===2||i===9||i===17?a:dim,
    dissolve:i=>(i*7)%5<2?b:a,fireworks:i=>i>=5&&i<=7||i>=16&&i<=18?(i<10?a:b):dim,lightning:i=>i>=8&&i<15?'#ffffff':b,highlight:i=>i%6===3?b:a,drip:i=>i===24||i===11?a:dim,christmas:i=>i%8===5?'#ffffff':i%6<3?'#ff180c':'#14d22d',halloween:i=>i%7===3?'#3a1200':i%8<4?'#ff5000':'#6e00be',newyear:i=>i%6===2?'#fff2d0':i%9===5?'#ffd27a':'#4a3008',marquee:i=>i<15?(i>4&&i<9?a:`color-mix(in srgb,${a} 60%,${dim})`):b?`color-mix(in srgb,${b} 40%,${dim})`:dim};
  const f=at[fx]||(()=>a);[...sw.children].forEach((el,i)=>{el.style.background=f(i);});}
const myZone=(()=>{try{return Intl.DateTimeFormat().resolvedOptions().timeZone;}catch(e){return '';}})();
function fixedZone(){const m=-new Date().getTimezoneOffset(),h=Math.trunc(Math.abs(m)/60),mm=Math.abs(m)%60;const label='UTC'+(m<0?'-':'+')+h+(mm?':'+String(mm).padStart(2,'0'):'');return [label+' (no daylight saving)','<'+(m<0?'-':'+')+String(h).padStart(2,'0')+(mm?String(mm).padStart(2,'0'):'')+'>'+(m<0?'':'-')+h+(mm?':'+String(mm).padStart(2,'0'):'')];}
let schedOn=false;
function paintSched(){ $('schon').checked=schedOn; $('schrows').classList.toggle('off',!schedOn); }
$('schon').onchange=()=>{schedOn=$('schon').checked;paintSched();saveSched();};
$('tuplvl').onchange=async()=>{busy=Date.now();const v=Math.max(0,Math.min(100,parseInt($('tuplvl').value,10)||0));$('tuplvl').value=v;const r=await post('/api/config',{schedule:{timeUp:v}});$('schmsg').textContent=r.ok?'Saved':(r.message||'Not saved');};
$('lighton').onchange=async()=>{busy=Date.now();const r=await post('/api/config',{schedule:{light:$('lighton').checked}});$('schmsg').textContent=r.ok?'Saved':(r.message||'Not saved');};
async function saveSched(){busy=Date.now();const o=$('zone').selectedOptions[0];const r=await post('/api/config',{schedule:{enabled:schedOn,from:$('schfrom').value,to:$('schto').value,level:+$('schlvl').value},time:{tz:o.value,zone:o.dataset.zone}});$('schmsg').textContent=r.ok?'Saved':(r.message||'Not saved');}
/* Each change is kept as it is made, as in the other settings rows. */
for(const id of ['schfrom','schto','schlvl','zone'])$(id).onchange=saveSched;
/* The store is a folder on GitHub, read by this page (so it needs internet on the device showing the page, not on the bar). Using an add-on hands the bar its address; the bar fetches it from there each time it starts and keeps nothing else. */
const STORE='https://raw.githubusercontent.com/ImSammyTTV/Panda-State/main/addons/store/';
/* Bambu Lab printers the bar hears on the network, a row each: Use fills in the address and serial, so only the access
   code is left to type. The paired printer is left out while it is where the bar has it. */
let foundSig='';
function showFound(s){
  const p=s.printer||{},list=(s.printersFound||[]).filter(f=>!(p.paired&&f.serial===p.serial&&f.ip===p.ip));
  const sig=JSON.stringify(list);if(sig===foundSig)return;foundSig=sig;
  $('prfound').innerHTML=list.map((f,i)=>'<div class="srow2"><span class="nm"><b>'+esc(f.name||'Bambu Lab printer')+'</b><span class="ds">'+(p.paired&&f.serial===p.serial?'Your printer, now at ':'On your network at ')+esc(f.ip)+'</span></span><button data-i="'+i+'">Use</button></div>').join('');
  for(const b of $('prfound').querySelectorAll('button'))b.onclick=()=>{const f=list[+b.dataset.i];$('prip').value=f.ip;$('prsn').value=f.serial;$('prcode').focus();};
  const typing=[$('prip'),$('prsn')].includes(document.activeElement);
  if(!p.paired&&list.length===1&&!$('prip').value&&!$('prsn').value&&!typing){$('prip').value=list[0].ip;$('prsn').value=list[0].serial;}
}
const esc=(t)=>String(t??'').replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const ago=(n)=>n<60?n+' s':n<3600?Math.round(n/60)+' min':n<172800?Math.round(n/3600)+' h':Math.round(n/86400)+' days';
let last=null;
function pick(id){busy=Date.now();post('/api/config',{addon:{show:id}}).then(r=>{$('admsg').textContent=r.ok?'':(r.message||'Not saved');});}
/* The strip of the store add-on a tile came from, when it came from the store: it moves as the store card does. */
function adStrip(url){const idx=window.storeIdx;if(!idx||!url||url.indexOf(STORE))return '';const a=idx.addons.find(x=>STORE+x.file===url),cols=a&&(a.preview||'').match(/[0-9a-fA-F]{6}/g)||[];
  return cols.length===25?'<div class="sw" data-f="'+esc(a.file)+'">'+cols.map(c=>'<i style="background:#'+c+'"></i>').join('')+'</div>':'';}
function renderAddons(s){
  const f=s.addonFile, want=s.config.addon.show, tiles=[], turns=s.config.addon.rotate||[], keptIds=(s.library||[]).map(k=>k.id);
  if(f.from||f.loading||f.error){
    const posted=s.addons.find(a=>a.id===f.id);
    tiles.push({url:f.url,id:f.id,name:f.name||(f.loading?'Loading…':'Add-on file'),desc:f.error||f.description,tag:'',
      sub:[f.kind!=='none'?f.kind:'',f.kind==='maintenance'&&f.value!==undefined?(+f.value).toFixed(1)+' of '+f.every+' print hours'+(f.due?' · due now':''):f.value!==undefined?'reads '+Math.round(+f.value*10)/10+(f.unit?' '+f.unit:''):'',f.author?'by '+f.author:''].filter(Boolean).join(' · '),live:posted&&posted.fresh,bad:!!f.error,file:true,maint:f.kind==='maintenance',kept:keptIds.includes(f.id)});
  }
  /* The others kept on the bar: a tap swaps one in, with nothing to download. */
  for(const k of (s.library||[])){if(k.active||k.id===f.id)continue;tiles.push({url:k.url,id:k.id,name:k.name,desc:'',tag:'saved',sub:'kept on the bar · switches in without downloading',saved:true,kept:true});}
  for(const a of s.addons){if(f.from&&a.id===f.id)continue;if((s.library||[]).some(k=>k.id===a.id&&!k.active))continue;tiles.push({id:a.id,name:a.name,tag:'program',sub:a.kind+' · '+(a.fresh?'posted '+a.age+' s ago':'stopped posting'),live:a.fresh});}
  /* Picked but nothing is running it: replaced by another add-on file, or a program that stopped. Said plainly, with a way out. */
  if(want&&!tiles.some(t=>t.id===want))tiles.push({id:want,name:want,desc:'Picked, but nothing is running it now: it was replaced, or the program that posted it has stopped. Use it again from the store, or clear it.',tag:'not running',bad:true,missing:true});
  const html=tiles.length?tiles.map(t=>'<div class="tile'+(tiles.length===1?' wide':'')+'"'+(t.id&&t.id===want?' data-on':'')+'><div class="body"><div class="t"><i class="dot"'+(t.live?' data-live':'')+(t.bad?' data-bad':'')+'></i><span>'+esc(t.name)+'</span>'+(t.tag?'<em class="tag">'+t.tag+'</em>':'')+'</div>'+adStrip(t.url)
    +(t.desc?'<div class="d">'+esc(t.desc)+'</div>':'')+'<div class="sub">'+esc(t.sub||'')+(s.addonShowing&&s.addonShowing===t.id?' · on the bar now':'')+'</div></div>'
    +'<div class="acts">'+(t.kept?'<label class="tog turn" title="Take turns on the bar with the other ticked add-ons"><input type="checkbox" data-turn="'+esc(t.id)+'"'+(turns.includes(t.id)?' checked':'')+'> Take turns</label>':'')+(t.saved?'<button data-use="'+esc(t.id)+'">Show this</button><button data-forget="'+esc(t.id)+'">Remove</button>':t.missing?'<button data-pick="">Clear</button>':t.id?(t.id===want?'<button class="go" disabled>Picked</button>':'<button data-pick="'+esc(t.id)+'">Show this</button>'):'')+(t.maint?'<button data-maint="1" title="Start counting the print hours again">Done</button>':'')+(t.file?'<button data-remove="'+esc(t.id||'')+'">Remove</button>':'')+'</div></div>').join('')
    :'<div class="empty"><span class="kic" aria-hidden="true"><svg viewBox="0 0 24 24"><rect x="3.5" y="3.5" width="7" height="7" rx="2"/><rect x="13.5" y="3.5" width="7" height="7" rx="2"/><rect x="3.5" y="13.5" width="7" height="7" rx="2"/><path d="M17 13.5v7M13.5 17h7"/></svg></span><span><b>Nothing on the bar yet</b>Pick one from the store below<span class="adv">, or upload a file of your own</span>.</span></div>';
  if(html!==window.adHtml){window.adHtml=html;$('adtiles').innerHTML=html;}
  /* Nothing on the bar: there is nothing to show or take turns with, so the choices wait until there is. */
  document.querySelector('.adopts').hidden=!tiles.length;
  $('adnone').hidden=!want;
  /* Taking turns: shown once two or more are ticked. */
  const going=turns.filter(id=>keptIds.includes(id));$('turnrow').hidden=keptIds.length<2;
  if(Date.now()-busy>3000)$('turnevery').value=String(s.config.addon.every||20);
  $('turnnote').textContent=going.length>=2?'Taking turns: '+going.map(id=>{const k=s.library.find(x=>x.id===id);return k?k.name:id;}).join(' → '):'Tick "Take turns" on two or more add-ons to have the bar move between them';
  if(window.storeIdx&&storeKey(s)!==window.storeFor){last=s;drawStore();}
  const on=tiles.find(t=>t.id&&t.id===want);
  $('adsum').textContent=on?on.name+(s.addonShowing===on.id?' · on the bar now':''):'None picked';
}
/* What the store cards depend on: which add-on runs, and which are kept. */
const storeKey=(s)=>s?(s.addonFile.url||'')+'|'+(s.addonFile.id||'')+'|'+(s.library||[]).map(k=>k.id+(k.active?'*':'')+k.url).join(','):null;
/* Swaps in an add-on the bar already keeps. */
async function useKept(id){busy=Date.now();$('admsg').textContent='Switching…';const r=await post('/api/addonfile',{use:id});$('admsg').textContent=r.ok?'':(r.message||'Not switched');}
$('adtiles').onclick=async(e)=>{const b=e.target.closest('button');if(!b)return;if(b.dataset.pick!==undefined)pick(b.dataset.pick);
  if(b.dataset.use){useKept(b.dataset.use);return;}
  if(b.dataset.maint){const r=await post('/api/addonfile',{maintenanceDone:true});$('admsg').textContent=r.message||(r.ok?'Done':'Not saved');return;}
  if(b.dataset.remove!==undefined||b.dataset.forget){const card=b.closest('.tile'),name=card?card.querySelector('.t span').textContent:'this add-on',id=b.dataset.forget||b.dataset.remove||'';
    ask({title:'Remove '+name+'?',sub:'It comes off the bar and frees its slot. You can add it again from the store any time.',ok:'Remove',
      act:async()=>{const r=await post('/api/addonfile',id?{remove:true,id}:{remove:true});if(!r.ok)throw new Error(r.message||'The bar did not remove it');$('admsg').textContent='';}});}};
$('adnone').onclick=()=>pick('');
$('adtiles').onchange=(e)=>{const b=e.target;if(!b.dataset||!b.dataset.turn)return;busy=Date.now();
  const rotate=[...$('adtiles').querySelectorAll('input[data-turn]')].filter(x=>x.checked).map(x=>x.dataset.turn);
  post('/api/config',{addon:{rotate}}).then(r=>{$('admsg').textContent=r.ok?'':(r.message||'Not saved');});};
$('turnevery').onchange=()=>{busy=Date.now();post('/api/config',{addon:{every:+$('turnevery').value}}).then(r=>{$('admsg').textContent=r.ok?'':(r.message||'Not saved');});};
$('backup').onclick=()=>{location.href='/api/otherslot.bin';};
/* The fixed address: tried, then the page opens the bar there, which is what keeps it. */
let fixShown=null;
function paintFix(){$('fixrows').classList.toggle('off',!$('fixon').checked);}
$('fixon').onchange=async()=>{busy=Date.now();paintFix();
  if(!$('fixon').checked&&fixShown&&fixShown.fixed){const r=await post('/api/address',{fixed:false});$('fixmsg').textContent=r.message||(r.ok?'Saved':'Not saved');}};
$('fixuse').onclick=async()=>{busy=Date.now();
  const ip=$('fixip').value.trim(),body={fixed:true,ip,gateway:$('fixgw').value.trim(),mask:$('fixmask').value.trim()||'255.255.255.0',dns:$('fixdns').value.trim()};
  const r=await post('/api/address',body);$('fixmsg').textContent=r.message||(r.ok?'Saved':'Not saved');
  if(r.ok){$('fixmsg').textContent+=' Opening http://'+ip+'/ in a few seconds. If it does not open, the bar goes back by itself: open '+location.origin+' again in two minutes.';setTimeout(()=>{location.href='http://'+ip+'/';},4000);}};
$('pwsave').onclick=async()=>{const v=$('pagepw').value;if(v.length<4){$('pwmsg').textContent='The password is at least 4 characters';return;}
  busy=Date.now();const r=await post('/api/password',{password:v});$('pwmsg').textContent=r.message||(r.ok?'Saved':'Not saved');if(r.ok)$('pagepw').value='';};
$('pwoff').onclick=async()=>{busy=Date.now();const r=await post('/api/password',{password:''});$('pwmsg').textContent=r.message||(r.ok?'Removed':'Not saved');};
$('namesave').onclick=async()=>{const v=$('barname').value.trim();
  if([...v].length>32){$('namemsg').textContent='A name is up to 32 characters';return;}
  busy=Date.now();const r=await post('/api/name',{name:v});$('namemsg').textContent=r.message||(r.ok?'Saved':'Not saved');};
$('weakgo').onclick=async()=>{$('weakgo').disabled=true;const r=await post('/api/power',{full:true});$('weakgo').disabled=false;if(r.ok)$('weakpow').hidden=true;else $('weaktext').textContent=r.message||'Not saved';};
$('clashfix').onclick=async()=>{const n=last&&last.nameClash&&last.nameClash.free;if(!n)return;busy=Date.now();const r=await post('/api/hostname',{name:n});$('hosthint').textContent=r.message||(r.ok?'Saved':'Not saved');if(r.ok){$('clashrow').hidden=true;location.href='http://'+n+'.local'+location.pathname;}};
$('hostsave').onclick=async()=>{busy=Date.now();const r=await post('/api/hostname',{name:$('hostname').value.trim()});$('hosthint').textContent=r.message||(r.ok?'Saved':'Not saved');};
$('adup').onclick=()=>$('adfile').click();
$('adfile').onchange=async()=>{const file=$('adfile').files[0];$('adfile').value='';if(!file)return;let obj;
  try{obj=JSON.parse(await file.text());}catch(e){$('admsg').textContent='That file is not valid JSON';return;}
  const r=await post('/api/addonfile',{file:obj});$('admsg').textContent=r.ok?'Uploaded and kept on the bar. It shows as soon as it has loaded.':(r.message||'Not accepted');};
/* Always shown, so there is nothing to find. Read once when the page opens, and again after an add-on is picked so the card it came from says In use. */
async function openStore(){
  if(!$('storelist').children.length)$('storenote').textContent='Loading…';
  let idx;try{idx=await fetch(STORE+'index.json',{cache:'no-store'}).then(r=>{if(!r.ok)throw 0;return r.json();});}
  catch(e){$('storenote').textContent='Could not reach the store: it needs internet on this device';$('storelist').innerHTML='';return;}
  $('storenote').textContent=idx.addons.length+' from GitHub';
  window.storeIdx=idx; loadSims(idx); drawStore();
}
/* Drawn again whenever the bar's add-on changes, so the card it came from says In use even when the store was read before the bar first answered. */
function drawStore(){
  const idx=window.storeIdx;if(!idx)return;
  window.storeFor=storeKey(last);
  const kept=(last&&last.library)||[],slots=(last&&last.librarySlots)||0;
  $('storenote').textContent=idx.addons.length+' from GitHub'+(slots?' · '+kept.length+' of '+slots+' kept on the bar':last&&last.librarySlots===0?' · this bar cannot keep add-ons (its log says why)':'');
  /* Search, a category and pages, all in the page: nothing is fetched again. */
  const ORDER=['Printer','Weather','Prices','Reminders'],cats=[...new Set(idx.addons.map(storeCat))].sort((x,y)=>(ORDER.indexOf(x)+1||99)-(ORDER.indexOf(y)+1||99)),q=(window.storeQ||'').trim().toLowerCase();
  if(window.storeCats!==cats.join()){window.storeCats=cats.join();
    $('storecats').innerHTML=['All',...cats].map(c=>'<button data-cat="'+esc(c)+'">'+esc(c)+'</button>').join('');}
  const cat=window.storeCatOn||'All';[...$('storecats').children].forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.cat===cat)));
  const shown=idx.addons.filter(a=>(cat==='All'||storeCat(a)===cat)&&(!q||[a.name,a.description,a.kind,storeCat(a),a.author].join(' ').toLowerCase().includes(q)));
  const per=window.matchMedia('(max-width:560px)').matches?4:9,pages=Math.max(1,Math.ceil(shown.length/per));
  window.storePage=Math.min(Math.max(1,window.storePage||1),pages);
  const page=shown.slice((window.storePage-1)*per,window.storePage*per);
  $('storepager').innerHTML=pages<2?'':'<button data-page="'+(window.storePage-1)+'"'+(window.storePage===1?' disabled':'')+' aria-label="Previous page">‹</button>'
    +Array.from({length:pages},(_,i)=>'<button data-page="'+(i+1)+'"'+(i+1===window.storePage?' aria-current="page"':'')+'>'+(i+1)+'</button>').join('')
    +'<button data-page="'+(window.storePage+1)+'"'+(window.storePage===pages?' disabled':'')+' aria-label="Next page">›</button>';
  $('storelist').innerHTML=!page.length?'<div class="none">Nothing in the store matches'+(q?' "'+esc(q)+'"':'')+(cat!=='All'?' in '+esc(cat):'')+'.</div>':page.map(a=>{const url=STORE+a.file,saved=kept.find(k=>k.url===url),using=last&&(saved?saved.active:last.addonFile.url===url),cols=(a.preview||'').match(/[0-9a-fA-F]{6}/g)||[];
    return '<div class="tile"'+(using?' data-on':'')+'><div class="t"><span>'+esc(a.name)+'</span><em class="tag">'+esc(storeCat(a))+'</em></div>'
      +(cols.length===25?'<div class="sw" data-f="'+esc(a.file)+'">'+cols.map(c=>'<i style="background:#'+c+'"></i>').join('')+'</div>':'')
      +'<div class="d">'+esc(a.description)+'</div><div class="foot"><span class="sub">'+(a.author?'by '+esc(a.author):'')+'</span>'
      +'<span class="acts">'+(using?'<button class="go" disabled>In use</button>':saved?'<button data-use="'+esc(saved.id)+'" title="Already on the bar: nothing to download">Show this</button>':'<button data-url="'+esc(url)+'"'+(a.needs?' data-needs="'+esc(a.needs)+'"':'')+'>'+({place:'Use for my town',symbol:'Choose a stock',countdown:'Set the time'}[a.needs]||'Use this')+'</button>')+'</span></div></div>';}).join('');
}
/* Store cards that move the way the bar would. Looks run through a copy of the bar's own effects (the same sums as render() and paintEffect() in the firmware), animations play their frames at their own speed, and live meters fill up to the level in their picture. */
const SIMS={};
const hex3=(c)=>{c=(c||'#000000').replace('#','');return [parseInt(c.substr(0,2),16)||0,parseInt(c.substr(2,2),16)||0,parseInt(c.substr(4,2),16)||0];};
const hexRow=(h)=>((h||'').match(/[0-9a-fA-F]{6}/g)||[]).map(hex3);
function partner(c){const [r,g,b]=c.map(x=>x/255),hi=Math.max(r,g,b),lo=Math.min(r,g,b),sp=hi-lo;if(sp<0.08)return [0x40,0x60,0xff];
  let h=hi===r?((g-b)/sp)%6:hi===g?(b-r)/sp+2:(r-g)/sp+4;h=((h/6+1+1/6)%1)*6;
  const s=sp/hi,v=hi,f=h-Math.floor(h),p=v*(1-s),q=v*(1-s*f),u=v*(1-s*(1-f));
  return [[v,u,p],[q,v,p],[p,v,u],[p,q,v],[u,p,v],[v,p,q]][Math.floor(h)%6].map(x=>Math.floor(x*255));}
function hue(h){const x=h*6,f=x-Math.floor(x),q=1-f;return [[1,f,0],[q,1,0],[0,1,f],[0,q,1],[f,0,1],[1,0,q]][Math.floor(x)%6].map(v=>v*255);}
/* GLOW: the bar's "faint glow on unlit LEDs" setting, which breathe, flash, chase and fill follow. */
let GLOW=false;
function lookSim(look,fillPct){
  const N=25,c1=hex3(look.colour),c2=look.colour2&&look.colour2!=='auto'?hex3(look.colour2):partner(c1),fx=look.effect||'solid',speed=look.speed||50;
  const pal=[c1,c2],mix=(a,b,k)=>[0,1,2].map(i=>a[i]+(b[i]-a[i])*k),along=(x)=>{const f=(((x%1)+1)%1)*2,i=Math.floor(f);return mix(pal[i%2],pal[(i+1)%2],f-i);};
  const heat=new Array(N).fill(0),glow=new Array(N).fill(0),tint=[...Array(N)].map(()=>[0,0,0]),flick=new Array(N).fill(0),dis=new Array(N).fill(0),disTo=new Array(N).fill(false);let drops=[],flickAll=1,bolt=0,bFrom=0,bTo=0;
  const W=[255,255,255];
  const cyc=(x,p)=>((x%p)+p)%p;
  return (t,dt)=>{
    const rate=0.1+speed/100*1.9,s=0.5+speed/100*7.5;let lamp=null;
    if(fx==='fire'){const ticks=Math.max(1,Math.round(dt*30*Math.max(0.5,s/4)));
      for(let n=0;n<ticks;n++){for(let i=0;i<N;i++)heat[i]=Math.max(0,heat[i]-Math.random()*((55*10/N+2)/255));for(let i=N-1;i>=2;i--)heat[i]=(heat[i-1]+heat[i-2]+heat[i-2])/3;if(Math.random()<0.65){const a=Math.floor(Math.random()*4);heat[a]=Math.min(1,heat[a]+0.6+Math.random()*0.4);}}
      lamp=heat.map(h=>{const x=Math.min(1,Math.max(0,h))*3;return [[x<1?x*255:255,x<1?0:x<2?(x-1)*255:255,x<2?0:(x-2)*255],1];});}
    else if(fx==='twinkle'){lamp=[];for(let i=0;i<N;i++){glow[i]=Math.max(0,glow[i]-dt*0.9*s/4);if(Math.random()<dt*s*0.5){glow[i]=1;tint[i]=along(Math.random());}lamp.push([tint[i],glow[i]]);}}
    else if(fx==='sparkle'){lamp=[];for(let i=0;i<N;i++){glow[i]=Math.max(0,glow[i]-dt*6);if(Math.random()<dt*s*0.8)glow[i]=1;lamp.push([mix(c1,[255,255,255],glow[i]),0.55+0.45*glow[i]]);}}
    else if(fx==='rain'){drops=drops.map(d=>d-dt*s*5).filter(d=>d>=-4);if(drops.length<8&&Math.random()<dt*s*0.9)drops.push(N-1);
      const lv=new Array(N).fill(0);for(const d of drops)for(let j=0;j<4;j++){const i=Math.round(d+j);if(i>=0&&i<N)lv[i]=Math.max(lv[i],1-j/4);}lamp=lv.map(l=>[c1,l]);}
    else if(fx==='dissolve'){lamp=[];for(let i=0;i<N;i++){if(Math.random()<dt*s*0.25)disTo[i]=!disTo[i];dis[i]+=((disTo[i]?1:0)-dis[i])*Math.min(1,dt*4);lamp.push([mix(c1,c2,dis[i]),1]);}}
    else if(fx==='fireworks'){if(Math.random()<dt*s*0.6){const at=Math.floor(Math.random()*N),col=along(Math.random());for(let j=-2;j<=2;j++){const i=at+j;if(i<0||i>=N)continue;const v=j===0?1:Math.abs(j)===1?0.6:0.25;if(v>=glow[i]){glow[i]=v;tint[i]=col;}}}
      lamp=[];for(let i=0;i<N;i++){glow[i]=Math.max(0,glow[i]-dt*1.4);lamp.push([mix(tint[i],W,glow[i]>0.85?(glow[i]-0.85)*4:0),glow[i]]);}}
    else if(fx==='lightning'){if(bolt>0)bolt=Math.max(0,bolt-dt*7);else if(Math.random()<dt*s*0.25){bolt=1;bFrom=Math.floor(Math.random()*N);bTo=Math.min(N,bFrom+4+Math.floor(Math.random()*14));}
      else if(Math.random()<dt*1.2&&bTo>bFrom)bolt=0.7;if(bolt===0&&Math.random()<dt*1.5)bTo=bFrom;
      lamp=[];for(let i=0;i<N;i++){const lit=bolt>0&&i>=bFrom&&i<bTo;lamp.push(lit?[mix(c1,W,0.5),bolt]:[c2,0.25]);}}
    else if(fx==='highlight'){lamp=[];for(let i=0;i<N;i++){if(glow[i]<=0&&Math.random()<dt*s*0.12)glow[i]=2;if(glow[i]>0)glow[i]=Math.max(0,glow[i]-dt*0.8);const w=glow[i]>1?2-glow[i]:glow[i];lamp.push([mix(c1,c2,w),0.7+0.3*w]);}}
    else if(fx==='candle'){flickAll=Math.min(1,Math.max(0.55,flickAll+(Math.random()-0.5)*dt*s*2.2));flickAll+=(0.85-flickAll)*Math.min(1,dt*1.5);lamp=[];
      for(let i=0;i<N;i++){if(flick[i]<=0)flick[i]=0.8;flick[i]=Math.min(1,Math.max(0.5,flick[i]+(Math.random()-0.5)*dt*s*1.6));const v=Math.min(1,flickAll*flick[i]);lamp.push([mix(c2,c1,v),v]);}}
    const out=[];
    for(let i=0;i<N;i++){let col=c1,v=1;
      switch(fx){
        case 'breathe':v=(GLOW?0.10:0)+(GLOW?0.90:1)*(0.5-0.5*Math.cos(2*Math.PI*t*rate*0.5));break;
        case 'flash':v=((t*rate*2)%1)<0.5?1:(GLOW?0.15:0);break;
        case 'chase':{const lo=GLOW?0.2:0,head=(t*rate*N*0.5)%N,behind=(head-i+N)%N;v=Math.max(lo,behind<6?1-behind/6:lo);break;}
        case 'fill':case 'marquee':{const lo=GLOW?0.2:0,to=(fillPct===undefined?60:fillPct)/100*N,lit=to-i;let m=1;
          if(fx==='marquee'&&lit>0){const head=(t*rate*8)%(to+6)-3;m=0.55+0.45*Math.max(0,1-Math.abs(i-head)/3);}
          v=lit>=1?m:lit>0?Math.max(lit*m,lo):lo;
          if(look.colour2&&look.colour2!=='auto'){const k0=Math.min(1,Math.max(0,lit)),k=k0*m;col=[0,1,2].map(j=>c1[j]*k+c2[j]*(1-k0)*0.1225);v=1;}break;}
        case 'heartbeat':{const h=cyc(t*s*0.25,1),beat=(x,at)=>{const d=(x-at)/0.045;return Math.exp(-d*d);},b=Math.max(beat(h,0.08),0.7*beat(h,0.28));col=mix(c2,c1,b);v=Math.sqrt(0.04+0.96*b);break;}
        case 'strobe':{const on=cyc(t*s*0.6,1)<0.12;col=on?c1:c2;v=on?1:0;break;}
        case 'ripple':{const w=0.5+0.5*Math.sin(Math.abs(i-(N-1)/2)*0.9-cyc(t*s*1.6,2*Math.PI));col=mix(c2,c1,w);v=0.3+0.7*w;break;}
        case 'fade':col=mix(c1,c2,0.5-0.5*Math.cos(cyc(t*s*0.4,2*Math.PI)));break;
        case 'plasma':{const x=0.5+0.25*(Math.sin(i*0.4+cyc(t*s*0.9,2*Math.PI))+Math.sin(i*0.23-cyc(t*s*0.6,2*Math.PI)));col=along(0.5*x+cyc(t*0.03*s,1));v=0.55+0.45*x;break;}
        case 'lava':{const raw=0.5+0.5*Math.sin(i*0.31+cyc(t*s*0.15,2*Math.PI))*Math.cos(i*0.13-cyc(t*s*0.11,2*Math.PI)),m=Math.min(1,Math.max(0,(raw-0.35)/0.3)),sm=m*m*(3-2*m);col=mix(c2,c1,sm);v=0.45+0.55*sm;break;}
        case 'juggle':case 'bounce':{let k=0;for(let n=0;n<3;n++){const p=fx==='juggle'?(N-1)*(0.5+0.5*Math.sin(cyc(t*s*(0.55+0.21*n)+n*2.1,2*Math.PI))):(N-1)*Math.abs(Math.sin(cyc(t*s*(0.45+0.13*n)+n*0.9,Math.PI)));
          const d=(i-p)/(fx==='juggle'?1.3:0.8),g=Math.exp(-d*d);if(g>k){k=g;col=along(n/3);}}v=Math.sqrt(k);break;}
        case 'halloween':{const O=[255,80,0],P=[110,0,190],p=cyc(i/4+cyc(t*s*0.1,2),2),w=0.5-0.5*Math.cos(Math.PI*p);col=mix(O,P,w);const h=Math.sin(i*78.233)*43758.5453,sd=h-Math.floor(h),fl=cyc(t*s*(0.2+0.1*sd)+sd*5,1);v=fl<0.08?0.8*(1-0.85*Math.sin(fl/0.08*Math.PI)):0.8;break;}
        case 'newyear':{const h=Math.sin(i*39.3467)*43758.5453,sd=h-Math.floor(h),b=cyc(t*s*(0.15+0.08*sd)+sd*9,1),g=b<0.15?1-b/0.15:0;col=mix([255,175,40],W,g*0.6);v=0.35+0.65*g;break;}
        case 'christmas':{const R=[255,24,12],G=[20,210,45],p=cyc(i/3+cyc(t*s*0.15,2),2),w=0.5-0.5*Math.cos(Math.PI*p);col=mix(R,G,w);v=0.85;const h=Math.sin(i*12.9898)*43758.5453,sd=h-Math.floor(h),tw=cyc(t*s*(0.12+0.05*sd)+sd*7,1);if(tw<0.06){const g=Math.sin(tw/0.06*Math.PI);col=mix(col,W,g);v=0.85+0.15*g;}break;}
        case 'drip':{const dp=cyc(t*s*0.2,1);let k=0;if(dp<0.5){if(i===N-1)k=Math.sqrt(dp*2);}else{const f=(dp-0.5)*2,pos=(N-1)*(1-f*f),b=i-pos;k=b<-0.5?0:b<0.5?1:b<3?1-b/3:0;if(f>0.9&&i<3){k=Math.max(k,(1-(f-0.9)*10)*(1-i/3));col=mix(c1,c2,0.5);}}v=Math.sqrt(Math.min(1,Math.max(0,k)));break;}
        case 'stack':{const st=cyc(t*s*0.12,2),edge=st<1?st*N:(2-st)*N,on=Math.min(1,Math.max(0,edge-i));col=mix(c2,c1,on);v=0.35+0.65*on;break;}
        case 'rainbow':col=hue((i/N+t*rate*0.2)%1);break;
        case 'gradient':col=mix(c1,c2,i/(N-1));break;
        case 'waves':col=along(i/N+t*0.05*s+0.12*Math.sin(t*0.6*s+i/3));v=0.55+0.45*Math.sin(i/2.5-t*0.9*s);break;
        case 'scroll':col=along(i/N+t*0.07*s);break;
        case 'theatre':{const on=(i+Math.floor(t*s*3))%3===0;col=on?c1:c2;v=on?1:0.25;break;}
        case 'scanner':{const pos=(N-1)*(0.5-0.5*Math.cos(t*s*1.5)),m=Math.min(1,Math.max(0,1-Math.abs(i-pos)/3));col=mix(c2,c1,m);v=0.25+0.75*m;break;}
        case 'meteor':{const pos=(t*s*2.6)%(N+14),b=pos-i,g=b<0?Math.exp(-(b*b)/2.2):Math.exp(-b/4.5);col=along(1-i/N*0.6);v=Math.sqrt(Math.min(1,Math.max(0,g)));break;}
        case 'aurora':{const w=Math.min(1,Math.max(0,0.5+0.5*Math.sin(i*0.35+t*s*0.35)*Math.sin(i*0.17-t*s*0.25+1.7)+0.15));col=along(0.5*w+i/N*0.3+t*0.02*s);v=0.5+0.5*w;break;}
        default:if(lamp){col=lamp[i][0];v=lamp[i][1];}
      }
      const k=v*v;out.push([col[0]*k,col[1]*k,col[2]*k]);}
    return out;};
}
function storeSim(file,entry){
  if(file.look)return lookSim(file.look);
  /* The filament add-on shows whatever is loaded, so the card steps through a few common filament colours. */
  /* A countdown empties over its time, then shows its done look. */
  if(file.countdown){const c=hex3(file.countdown.colour||'#22C55E'),dark=[17,20,24],done=lookSim({colour:file.countdown.colour,effect:file.countdown.done||'rainbow',speed:50});
    return (t,dt)=>{const p=(t%7)/5;if(p>=1)return done(t,dt);const n=25*(1-p);return Array.from({length:25},(_,i)=>i<Math.floor(n)?c:i<n?c.map((x,j)=>dark[j]+(x-dark[j])*(n-i)):dark);};}
  if(file.filament){const cols=['F72323','FEC600','00AE42','0086D6','FFFFFF'].map(hex3);return (t)=>Array(25).fill(cols[Math.floor(t/1.6)%cols.length]);}
  if(file.frames&&file.frames.list&&file.frames.list.length){const rows=file.frames.list.map(hexRow),fps=file.frames.fps||4;return (t)=>rows[Math.floor(t*fps)%rows.length];}
  const pic=hexRow(entry.preview);if(pic.length!==25)return null;
  if(!file.source)return ()=>pic;
  /* A live meter: rise to the level in the picture, hold, start again. Lit is anything brighter than the picture's unlit grey. */
  const lit=pic.filter(c=>c[0]+c[1]+c[2]>90).length,dark=[17,20,24];
  return (t)=>{const p=Math.min(1,(t%4)/1.4),n=lit*(1-Math.pow(1-p,3));return pic.map((c,i)=>i<Math.floor(n)?c:i<n?c.map((x,j)=>dark[j]+(x-dark[j])*(n-i)):dark);};
}
function loadSims(idx){for(const a of idx.addons){if(SIMS[a.file]!==undefined)continue;SIMS[a.file]=null;
  fetch(STORE+a.file,{cache:'no-store'}).then(r=>r.json()).then(j=>{SIMS[a.file]=storeSim(j,a);}).catch(()=>{});}}
let simLast=0;
function simTick(now){
  requestAnimationFrame(simTick);
  if(document.hidden||now-simLast<33)return;
  const dt=simLast?Math.min(0.1,(now-simLast)/1000):0.033;simLast=now;
  /* Each state's card plays its look as the bar would, from a copy of the bar's own effects. */
  if($('fold-looks').open)document.querySelectorAll('#rows .sw.live').forEach(sw=>{if(!sw.sim)return;const px=sw.sim(now/1000,dt);
    [...sw.children].forEach((el,i)=>{const c=px[i];el.style.background=c[0]+c[1]+c[2]<15?'':'rgb('+Math.round(c[0])+','+Math.round(c[1])+','+Math.round(c[2])+')';});});
  if(!$('fold-addons').open)return;
  document.querySelectorAll('#storelist .sw[data-f],#adtiles .sw[data-f]').forEach(sw=>{const sim=SIMS[sw.dataset.f];if(!sim)return;const px=sim(now/1000,dt);if(!px)return;
    [...sw.children].forEach((el,i)=>{const c=px[i];el.style.background=c[0]+c[1]+c[2]<15?'':'rgb('+Math.round(c[0])+','+Math.round(c[1])+','+Math.round(c[2])+')';});});
}
requestAnimationFrame(simTick);
openStore();
/* Adding from the store. Every add-on that needs an answer (a town, a stock, a time) asks in one pop-up over the page, with proper inputs (a real date and time picker for a countdown), and the pop-up stays open with a progress bar until the bar says the add-on is running, so nothing is left wondering whether the click worked. */
function ask(o){
  wnSeq++;$('modal').querySelector('.sheet').classList.remove('wide');$('mbody').className='';$('mok').hidden=false;$('mcancel').textContent='Cancel';
  $('mtitle').textContent=o.title;$('msub').textContent=o.sub||'';$('mmsg').textContent='';$('mprog').hidden=true;$('mok').textContent=o.ok||'Add';$('mok').disabled=false;$('mok').className=o.warn?'go warn':'go';
  $('mbody').innerHTML=(o.fields||[]).map(f=>'<div class="field"><label for="mf-'+f.id+'">'+esc(f.label)+'</label><input id="mf-'+f.id+'" type="'+(f.type||'text')+'"'+(f.min?' min="'+f.min+'"':'')+' placeholder="'+esc(f.placeholder||'')+'" value="'+esc(f.value||'')+'" autocomplete="off" spellcheck="false">'+(f.hint?'<div class="sub">'+esc(f.hint)+'</div>':'')+'</div>').join('');
  $('modal').hidden=false;const first=$('mbody').querySelector('input');if(first)setTimeout(()=>first.focus(),50);
  const close=()=>{$('modal').hidden=true;$('modal').onclick=null;document.onkeydown=null;};
  const go=async()=>{const v={};(o.fields||[]).forEach(f=>{v[f.id]=$('mf-'+f.id).value.trim();});
    $('mok').disabled=true;$('mmsg').textContent='';
    try{await o.act(v,(pct,text)=>{$('mprog').hidden=false;$('mprog').firstChild.style.width=pct+'%';$('mmsg').textContent=text;});close();}
    catch(err){$('mmsg').textContent=err.message||'That did not work';$('mprog').hidden=true;$('mok').disabled=false;}};
  $('mok').onclick=go;$('mcancel').onclick=close;
  /* Only a press that starts and ends on the backdrop closes it, so selecting text and letting go outside does not. */
  let downOut=false;$('modal').onmousedown=(e)=>{downOut=e.target===$('modal');};
  $('modal').onclick=(e)=>{if(e.target===$('modal')&&downOut)close();};
  document.onkeydown=(e)=>{if(e.key==='Escape')close();else if(e.key==='Enter'&&!$('mok').disabled)go();};
}
/* Hands the bar a file, then follows it until it is running: loaded, and for a live meter its first reading in. */
async function sendAddon(body,step){
  step(30,'Sending it to the bar…');
  const r=await post('/api/addonfile',body);if(!r.ok)throw new Error(r.message||'The bar did not take it');
  /* Each look at the bar has its own time limit, so one dropped answer cannot leave the pop-up waiting for ever (it did, on a live meter). */
  const look=async()=>{const c=new AbortController(),t=setTimeout(()=>c.abort(),3000);try{return await fetch('/api/status',{signal:c.signal}).then(x=>x.json());}catch(e){return null;}finally{clearTimeout(t);}};
  let loadedAt=0;
  for(let i=0;i<60;i++){
    await new Promise(res=>setTimeout(res,500));
    const s=await look();if(!s)continue;
    const f=s.addonFile;
    if(f.loading){step(50,'Loading it…');continue;}
    if(f.error&&!/^Waiting/.test(f.error)&&f.kind==='none')throw new Error(f.error);
    /* A live meter is on the bar once it has loaded; its first reading is waited for a little, not without end. */
    if(f.kind==='source'&&f.value===undefined){if(!loadedAt)loadedAt=Date.now();
      if(Date.now()-loadedAt<15000){step(75,f.error?f.error:'Getting its first reading…');continue;}
      step(100,f.error&&!/^Waiting/.test(f.error)?'On the bar, but its first reading failed: '+f.error:'On the bar. Its first reading is on its way.');await new Promise(res=>setTimeout(res,1200));setTimeout(openStore,300);return;}
    step(100,'On the bar');await new Promise(res=>setTimeout(res,400));setTimeout(openStore,300);return;
  }
  throw new Error('The bar is still working on it; it will appear once it has loaded');
}
async function storeText(url){const r=await fetch(url,{cache:'no-store'});if(!r.ok)throw new Error('Could not read it from the store');return r.text();}
const fillIn=(text,fill)=>{for(const [k,v] of Object.entries(fill))text=text.split(k).join(v);return JSON.parse(text);};
const pad2=(n)=>String(n).padStart(2,'0'),localStamp=(d)=>d.getFullYear()+'-'+pad2(d.getMonth()+1)+'-'+pad2(d.getDate())+'T'+pad2(d.getHours())+':'+pad2(d.getMinutes());
/* The same, on a clock in the bar's time zone, which is where the bar reads a countdown's times. That need not be this browser's zone: a bar never told its zone keeps UTC, and its countdowns ended hours out (0.7.11). A zone the browser does not know by name is one of the fixed offsets this page offered, which came from the browser's own clock. */
const barStamp=(d)=>{try{const p={};new Intl.DateTimeFormat('en-CA',{timeZone:last.config.time.zone,year:'numeric',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit',hourCycle:'h23'}).formatToParts(d).forEach(x=>{p[x.type]=x.value;});return p.year+'-'+p.month+'-'+p.day+'T'+p.hour+':'+p.minute;}catch(e){return localStamp(d);}};
/* The store's category: from the index, or worked out from its kind for an index that has none. */
const storeCat=(a)=>a.category||({printer:'Printer',maintenance:'Reminders',countdown:'Reminders',look:'Looks',animation:'Looks'}[a.kind])||(/weather|rain|uv|wind|storm|air/i.test(a.file)?'Weather':'Prices');
$('storeq').oninput=()=>{window.storeQ=$('storeq').value;window.storePage=1;drawStore();};
$('storecats').onclick=(e)=>{const b=e.target.closest('button');if(!b)return;window.storeCatOn=b.dataset.cat;window.storePage=1;drawStore();};
$('storepager').onclick=(e)=>{const b=e.target.closest('button');if(!b||b.disabled)return;window.storePage=+b.dataset.page;drawStore();$('storepanel').scrollIntoView({behavior:'smooth',block:'start'});};
$('storelist').onclick=(e)=>{const b=e.target.closest('button');if(b&&b.dataset.use){useKept(b.dataset.use);return;}if(!b||!b.dataset.url)return;
  const url=b.dataset.url,card=b.closest('.tile'),name=card?card.querySelector('.t span').textContent:'Add-on';
  /* A place (weather, air): the town is found with Open-Meteo's free place search, and only its coordinates go to the bar. */
  if(b.dataset.needs==='place')return ask({title:name,sub:'Which town or suburb is the bar in?',fields:[{id:'town',label:'Town or suburb',placeholder:'e.g. Geelong'}],
    act:async(v,step)=>{if(!v.town)throw new Error('Type a town or suburb');step(10,'Finding '+v.town+'…');
      const g=await fetch('https://geocoding-api.open-meteo.com/v1/search?count=1&name='+encodeURIComponent(v.town)).then(r=>r.json());
      const at=g.results&&g.results[0];if(!at)throw new Error('Could not find "'+v.town+'"');
      const file=fillIn(await storeText(url),{'{lat}':at.latitude.toFixed(3),'{lon}':at.longitude.toFixed(3),'{place}':at.name.replace(/"/g,'')});
      await sendAddon({file},step);$('admsg').textContent='Added for '+at.name+(at.admin1?', '+at.admin1:'')+(at.country?', '+at.country:'')+'.';}});
  if(b.dataset.needs==='symbol')return ask({title:name,sub:'Which share should the bar follow?',fields:[{id:'code',label:'Stock code',placeholder:'e.g. AAPL',hint:'Add the exchange for markets outside the US: BHP.AX for the ASX, VOD.L for London.'}],
    act:async(v,step)=>{const code=v.code.toUpperCase();if(!/^[A-Z0-9.^=-]{1,12}$/.test(code))throw new Error(code?'"'+code+'" does not look like a stock code':'Type a stock code');
      await sendAddon({file:fillIn(await storeText(url),{'{symbol}':code})},step);$('admsg').textContent='Following '+code+'. Its price is checked every 5 minutes.';}});
  if(b.dataset.needs==='countdown'){const soon=new Date(Date.now()+864e5);soon.setMinutes(0);
    return ask({title:name,sub:'The bar starts full and empties as the time gets closer.',fields:[{id:'label',label:'Counting down to',value:'Countdown'},{id:'when',label:'Ends at',type:'datetime-local',value:localStamp(soon),min:localStamp(new Date())}],
      act:async(v,step)=>{if(!v.label)throw new Error('Give it a name');const end=v.when?new Date(v.when):null;
        if(!end||isNaN(end))throw new Error('Pick when it ends');if(end<=new Date())throw new Error('That time has already passed');
        await sendAddon({file:fillIn(await storeText(url),{'{label}':v.label.replace(/["\\]/g,'').slice(0,27),'{from}':barStamp(new Date()),'{to}':barStamp(end)})},step);
        $('admsg').textContent='Counting down to '+v.label+', '+end.toLocaleString()+'.';}});}
  /* Everything else: no questions, but the same pop-up shows it going on. The file is read here and handed over with its address, so the bar does not have to fetch it again. */
  ask({title:name,sub:'Put this on the bar?',ok:'Add',act:async(v,step)=>{step(10,'Reading it from the store…');let file=null;try{file=JSON.parse(await storeText(url));}catch(e){}
    await sendAddon(file?{url,file}:{url},step);$('admsg').textContent='';}});
};
/* What's new: the release notes, in a box on this page instead of a trip to GitHub. This browser asks GitHub for them
   (as the add-on store does), so the bar spends nothing on it; without internet here the box says so and links there.
   With an update waiting, every release between this version and it, newest first; otherwise this version's own. */
const baseVersion=v=>String(v||'').replace(/^v/,'').replace(/-.*$/,'');
const verNum=v=>baseVersion(v).split('.').map(n=>parseInt(n,10)||0);
const verCmp=(a,b)=>{const x=verNum(a),y=verNum(b);for(let i=0;i<3;i++)if((x[i]||0)!==(y[i]||0))return (x[i]||0)-(y[i]||0);return 0;};
/* Release notes are written in a little Markdown: headings, bullets, bold, italics, code and links. Everything is
   escaped first, so nothing in a release's text can become markup on this page; links only to https addresses. */
function mdInline(t){
  return esc(t).replace(/`([^`]+)`/g,'<code>$1</code>').replace(/\*\*([^*]+)\*\*/g,'<b>$1</b>').replace(/(^|[^*\w])\*([^*\s][^*]*?)\*(?![*\w])/g,'$1<i>$2</i>')
    .replace(/\[([^\]]+)\]\((https:\/\/[^)\s]+)\)/g,'<a href="$2" target="_blank" rel="noopener">$1</a>');}
function mdLite(text){
  let out='',list=false;const end=()=>{if(list){out+='</ul>';list=false;}};
  for(const raw of String(text||'').replace(/\r/g,'').split('\n')){const line=raw.trim();
    if(!line||line.startsWith('<!--')||/^-{3,}$/.test(line)){end();continue;}
    if(/^#{1,6} /.test(line)){end();out+='<h5>'+mdInline(line.replace(/^#+ /,''))+'</h5>';continue;}
    if(/^[-*] /.test(line)){if(!list){out+='<ul>';list=true;}out+='<li>'+mdInline(line.slice(2))+'</li>';continue;}
    end();out+='<p>'+mdInline(line)+'</p>';}
  end();return out;}
/* The part of a release's notes worth showing here: from its first heading on, without "Fixes and changes since ..."
   (the version heading says as much) and without the lines on how to install it and which file to take, which this page already does. */
function notesBody(body){
  const b=String(body||'').replace(/\r/g,''),at=b.search(/^## /m);
  return mdLite((at<0?b:b.slice(at)).replace(/^## Fixes and changes since.*$/m,'').replace(/^\*\*Which file\?\*\*.*$/m,''));}
let relCache=null,wnSeq=0;
async function whatsNew(which){
  const u=(last&&last.update)||{},repo=/^[\w.-]+\/[\w.-]+$/.test(u.repo||'')?u.repo:'ImSammyTTV/Panda-State',mine=last?last.version:'';
  const all='https://github.com/'+repo+'/releases';
  ask({title:which==='next'?'What\u2019s new in '+baseVersion(u.latest):'What\u2019s new in '+baseVersion(mine),sub:'',ok:'',act:async()=>{}});
  $('modal').querySelector('.sheet').classList.add('wide');$('mbody').className='notes';$('mok').hidden=true;$('mcancel').textContent='Close';
  document.onkeydown=e=>{if(e.key==='Escape')$('mcancel').click();};
  /* Keys go to the box, not the page behind it: arrows and Space scroll the notes, Enter closes. */
  $('mcancel').focus({preventScroll:true});const me=wnSeq,mine2=()=>me===wnSeq&&!$('modal').hidden;
  const more='<p><a class="allrel" href="'+esc(all)+'" target="_blank" rel="noopener">Every release on GitHub</a></p>';
  $('mbody').innerHTML='<p>Getting the notes from GitHub\u2026</p>';
  try{
    const stale=!relCache||relCache.repo!==repo||Date.now()-relCache.at>600000||(which==='next'&&!relCache.list.some(r=>r&&verCmp(r.tag_name,u.latest)===0));
    if(stale){const c=new AbortController(),t=setTimeout(()=>c.abort(),10000);
      try{const r=await fetch('https://api.github.com/repos/'+repo+'/releases?per_page=30',{signal:c.signal,headers:{Accept:'application/vnd.github+json'}});
        if(!r.ok)throw new Error(r.status===403||r.status===429?'busy':'http');const list=await r.json();relCache={repo,at:Date.now(),list:Array.isArray(list)?list:[]};}finally{clearTimeout(t);}}
    if(!mine2())return;
    const rels=relCache.list.filter(r=>r&&!r.draft&&!r.prerelease&&/^v?\d+\.\d+\.\d+$/.test(r.tag_name||''))
      .filter(r=>which==='next'?verCmp(r.tag_name,mine)>0&&verCmp(r.tag_name,u.latest)<=0:verCmp(r.tag_name,mine)===0)
      .sort((a,b)=>verCmp(b.tag_name,a.tag_name));
    if(!rels.length){$('mbody').innerHTML='<p>GitHub has no notes for this version.</p>'+more;return;}
    if(which==='next'&&rels.length>1){$('mtitle').textContent='What\u2019s new since '+baseVersion(mine);$('msub').textContent=rels.length+' releases since the version on this bar, newest first.';}
    $('mbody').innerHTML=rels.map(r=>{const d=r.published_at?new Date(r.published_at).toLocaleDateString(undefined,{day:'numeric',month:'short',year:'numeric'}):'';
      return '<h4>Version '+esc(baseVersion(r.tag_name))+(d?'<span>'+esc(d)+'</span>':'')+'</h4>'+notesBody(r.body);}).join('')+more;
  }catch(e){if(!mine2())return;
    $('mbody').innerHTML='<p>'+(e.message==='busy'?'GitHub is not answering this device just now. Try again in a few minutes, or read them there.':'The notes come from GitHub, which this device could not reach. It needs internet: on the bar\u2019s own hotspot it has none.')+'</p>'+more;}
}
$('updsub').addEventListener('click',e=>{const a=e.target.closest('[data-wn]');if(!a)return;e.preventDefault();whatsNew(a.dataset.wn);});
function renderUpdate(s){
  const u=s.update,v=(t)=>String(t).replace(/^v/,'');
  /* Up top too, beside the version: a new release is easy to miss folded away under Firmware. */
  $('newv').hidden=!(u.phase==='available'||u.phase==='downloading');
  $('newv').textContent=u.phase==='downloading'?'Installing v'+v(u.latest)+' · '+u.percent+'%':'v'+v(u.latest)+' available · update';
  $('updtitle').textContent=u.phase==='downloading'?'Installing '+v(u.latest)+' · '+u.percent+'%':u.phase==='installed'?u.message
    :u.phase==='available'?'Version '+v(u.latest)+' is available':u.phase==='checking'?'Looking on GitHub…'
    :u.phase==='current'?'Up to date · '+s.version:'Version '+s.version;
  const sub=u.phase==='failed'?esc(u.message)
    :u.phase==='available'?'It goes into the other slot (replacing what is there) and starts on trial. <a href="#" data-wn="next">What\'s new</a>'
    :u.phase==='downloading'?'Downloading from GitHub and checking it against the release\'s checksum. The bar restarts when it is done.'
    :'<span id="updago"></span> · <a href="#" data-wn="this">What\'s new in '+esc(baseVersion(s.version))+'</a>';
  if(sub!==window.updSub){window.updSub=sub;$('updsub').innerHTML=sub;}
  if($('updago'))$('updago').textContent=u.checkedAgo!==null?'Checked GitHub '+ago(u.checkedAgo)+' ago':'Releases come from github.com/'+u.repo;
  $('updinstall').hidden=u.phase!=='available';$('updinstall').textContent='Install '+v(u.latest);
  $('updcheck').disabled=u.phase==='checking'||u.phase==='downloading';
  $('updprog').hidden=u.phase!=='downloading';$('updprog').firstChild.style.width=u.percent+'%';
  if(Date.now()-busy>3000){$('updauto').checked=u.auto;$('updself').checked=!!u.self;if(u.from&&document.activeElement!==$('updfrom'))$('updfrom').value=u.from;if(u.to&&document.activeElement!==$('updto'))$('updto').value=u.to;}
  $('updwin').hidden=!u.auto||!$('updself').checked;
  /* Installing by itself rides on the daily look, so it waits while that is off. */
  $('updself').disabled=!u.auto;$('updselfrow').classList.toggle('dep',!u.auto);
  const stock=s.otherSlot&&s.otherSlot.ours===false;
  $('updselfds').hidden=u.auto&&!stock;$('updselfds').textContent=!u.auto?'Needs the daily look above.':stock?'Not the first update: install that one yourself, after saving the '+(plainName(s.otherSlot)?'old':'stock')+' firmware, as it writes over it.':'At the time below, and only when nothing is printing. A release that will not start is undone.';
}
/* Every bar updated from this page: found, ticked, then one at a time. The bar does the work, so the page can be closed meanwhile. */
const flOff=new Set();
function flPicked(s){const f=s.fleet,stock=s.otherSlot&&s.otherSlot.ours===false;
  return {bars:(f.bars||[]).filter(b=>b.state==='can'&&!flOff.has(b.id)).map(b=>b.id),self:s.update.phase==='available'&&!stock&&!flOff.has('self')};}
function renderFleet(s){
  const f=s.fleet||{phase:'idle'},u=s.update,v=t=>String(t||'').replace(/^v/,''),bs=f.bars||[],ready=f.phase==='ready',run=f.phase==='running',stock=s.otherSlot&&s.otherSlot.ours===false;
  $('fleetbox').hidden=!((s.barsKnown||0)+(s.group&&s.group.members?s.group.members.length:0)||bs.length||f.message);
  if($('fleetbox').hidden)return;
  const own=u.phase==='downloading'||u.phase==='installed',p=ready?flPicked(s):{bars:[],self:false},n=p.bars.length+(p.self?1:0),can=bs.some(b=>b.state==='can')||u.phase==='available'&&!stock;
  const mine=bs.filter(b=>['queued','installing','restarting','done','failed'].includes(b.state)),at=mine.findIndex(b=>b.state==='installing'||b.state==='restarting');
  $('fltitle').textContent=f.phase==='looking'?'Looking for your bars\u2026':run?'Updating your bars'+(at>=0?' \u00b7 '+(at+1)+' of '+(mine.length+(f.self?1:0)):''):ready?(can?'Version '+v(f.latest)+' is ready to install':bs.length?'Nothing to install':'No other bars found'):f.phase==='stopped'?'Not finished':f.message?'Done':'Update them all from here';
  $('flsub').textContent=f.phase==='looking'?'And for the newest version on GitHub.':run?(f.stopping?'Stopping after this one.':'You can close this page: the bar carries on.'):ready?(can?'One at a time. If one fails, the rest are left alone.':bs.length?'':'They need to be on, on this network, and on Panda State 1.0 or later.'):f.message||'Finds the bars on your network and updates them one at a time.';
  const g=$('flgo');g.textContent=run?'Stop':ready&&can?'Update '+n+(n===1?' bar':' bars'):ready||f.phase==='done'||f.phase==='stopped'?'Look again':'Find bars';
  g.className=ready&&can?'go':run?'warnb':'';g.disabled=f.phase==='looking'||own||run&&f.stopping||ready&&can&&!n;
  $('updinstall').disabled=run;
  const say=b=>({current:'Up to date',can:'Can go to '+v(f.latest)+(b.printing?' \u00b7 following a print':''),stock:'Its first update is done on its own page, where you can save its old firmware first',trial:'Just updated: still on trial, try again in a minute',away:'Not answering',locked:'Its page password differs',queued:'Waiting its turn',installing:'Installing'+(b.percent?' \u00b7 '+b.percent+'%':'\u2026'),restarting:'Restarting and checking the new version\u2026',done:'Updated',failed:b.why||'Failed',notstarted:'Not started'})[b.state]||'';
  const rows=bs.map(b=>({...b,key:b.id}));
  if(rows.length||ready)rows.push({key:'self',name:(s.barName||s.boardName||'This bar')+' (this bar)',version:s.version,state:u.phase==='downloading'?'installing':u.phase==='installed'?'restarting':u.phase==='failed'&&!ready?'failed':u.phase!=='available'?'current':stock?'stock':run&&f.self?'queued':'can',percent:u.percent,why:u.message});
  const h=f.phase==='looking'?'':rows.map(b=>'<label class="srow2"><span class="nm"><b>'+esc(b.name)+'</b><span class="ds">'+(b.version?esc(b.version)+' \u00b7 ':'')+esc(say(b))+'</span></span>'
    +(ready&&b.state==='can'?'<span class="swt"><input type="checkbox" role="switch" data-fl="'+esc(b.key)+'" aria-label="Update '+esc(b.name)+'"'+(flOff.has(b.key)?'':' checked')+'><i></i></span>':'')+'</label>').join('');
  if(h!==$('flrows').dataset.h){$('flrows').dataset.h=h;$('flrows').innerHTML=h;
    $('flrows').querySelectorAll('[data-fl]').forEach(c=>c.onchange=()=>{c.checked?flOff.delete(c.dataset.fl):flOff.add(c.dataset.fl);if(last)renderFleet(last);});}
}
$('flgo').onclick=async()=>{const s=last,f=s&&s.fleet;if(!f)return;$('flmsg').textContent='';
  const send=async b=>{const r=await post('/api/update/all',b);if(!r.ok)$('flmsg').textContent=r.message||'That did not work';return r;};
  if(f.phase==='running')return send({stop:true});
  const p=f.phase==='ready'?flPicked(s):{bars:[]},n=p.bars.length+(p.self?1:0);
  if(!n){flOff.clear();if((await send({look:true})).ok){f.phase='looking';renderFleet(s);}return;}
  const busyOnes=(f.bars||[]).some(b=>p.bars.includes(b.id)&&b.printing)||p.self&&['printing','paused','preparing'].includes(s.state);
  ask({title:'Update '+n+(n===1?' bar':' bars')+' to '+String(f.latest).replace(/^v/,'')+'?',sub:'Each downloads it from GitHub, checks it and restarts into it'+(n>1?', one bar after another':'')+(p.self&&n>1?', this one last':'')+'. Allow about two minutes a bar.'
    +(busyOnes?' A print that is running carries on: only the lights stop following it for a moment.':''),ok:'Update',act:async()=>{const r=await post('/api/update/all',{install:true,bars:p.bars,self:p.self});if(!r.ok)throw new Error(r.message||'It did not start');}});};
let tryAt=0,tryKey='';
function renderWifi(s){
  /* How the last network given went, said once: not joined (the bar is back on the old one), or joined, to the page that gave it. */
  const t=s.wifiTry,k=t?t.ssid+t.state:'';
  if(t&&k!==tryKey&&t.ago<600&&(t.state==='failed'||(t.state==='joined'&&tryAt))){tryKey=k;
    $('wifimsg').textContent=t.state==='failed'?'Couldn\u2019t join "'+t.ssid+'": '+t.why+'. The bar went back to "'+s.wifiName+'".':'Joined "'+t.ssid+'" and kept it.';}
  $('wifititle').textContent=s.wifiConnected?'Connected to '+s.wifiName:s.wifiName?'Not connected to '+s.wifiName:'No Wi-Fi network saved';
  $('wifisub').textContent=s.wifiConnected?s.ip+' · signal '+s.rssi+' dBm':'Trying again every 30 seconds. Its own hotspot comes up after a minute without Wi-Fi.';
  const a=s.ap;
  $('aptitle').textContent=a.up?'On: '+a.ssid:'Off until Wi-Fi fails';
  const sub=a.up?'Join "'+a.ssid+'"'+(a.defaultPassword?' (password '+a.defaultPassword+')':'')+', then open http://'+a.ip+' · '+a.clients+' connected'+(a.moved?'. Not at 192.168.4.1 because your home network uses those addresses':'')
    :'If the bar cannot reach Wi-Fi for a minute it starts "'+a.ssid+'"'+(a.defaultPassword?', password '+a.defaultPassword:'')+', at http://'+a.ip+'. Holding the button for five seconds starts it too.';
  $('apsub').textContent=sub;
  if(Date.now()-busy>3000&&document.activeElement!==$('apssid')){$('apmode').value=a.always?'always':'fallback';if(!$('apssid').value)$('apssid').value=a.ssid;}
}
/* What a scan found, drawn as a list: strongest first, each name once (a mesh answers from several points), the bar's own network marked. A row picks its name and moves on to the password. */
let nets=null,netPick='';
const sigWord=r=>r>=-60?'Strong':r>=-70?'Good':r>=-80?'Fair':'Weak',sigBars=r=>r>=-60?4:r>=-70?3:r>=-80?2:1;
function drawNets(){
  const L=$('netlist');
  if(nets===null)return;
  if(nets==='busy'){L.innerHTML='<div class="netbusy"><i class="spin"></i>Looking for networks\u2026</div>';return;}
  if(nets==='failed'){L.innerHTML='<div class="netempty"><span class="nm"><b>The scan did not finish</b><span class="ds">The bar may have been busy. Try again.</span></span><button class="go" id="netscan">Scan again</button></div>';$('netscan').onclick=()=>scanNets(true);return;}
  const here=last&&last.wifiConnected?last.wifiName:'';
  const lock='<svg class="netlock" viewBox="0 0 24 24" aria-hidden="true"><rect x="5" y="11" width="14" height="10" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/></svg>';
  L.innerHTML='<div class="nethead"><span>'+(nets.length?nets.length+(nets.length===1?' network':' networks')+' in range':'No networks in range')+'</span><button id="netscan">Scan again</button></div><div class="rows">'
    +nets.map((n,i)=>'<button class="netrow'+(n.ssid===netPick?' sel':'')+'" data-i="'+i+'"><span class="bars" aria-hidden="true">'+[1,2,3,4].map(b=>'<i'+(b<=sigBars(n.rssi)?' class="on"':'')+'></i>').join('')+'</span><span class="nm"><b>'+esc(n.ssid)+'</b><span class="ds">'+sigWord(n.rssi)+' signal'+(n.open?' \u00b7 no password':'')+'</span></span>'+(n.ssid===here?'<span class="nettag">Connected</span>':'')+(n.open?'':lock)+'</button>').join('')+'</div>';
  $('netscan').onclick=()=>scanNets(true);
  L.querySelectorAll('.netrow').forEach(b=>b.onclick=()=>{const n=nets[+b.dataset.i];netPick=n.ssid;$('ssid').value=n.ssid;$('pass').value='';$('pass').placeholder=n.open?'None needed':'';drawNets();if(!n.open)$('pass').focus();});
}
$('ssid').oninput=()=>{netPick=$('ssid').value;if(Array.isArray(nets))drawNets();};
/* Said under a list the bar kept rather than made fresh: a new scan would take its hotspot off the air for a moment. */
const heldNote=a=>'Found '+(a<90?'just now':Math.round(a/60)+' min ago')+'. The bar doesn\u2019t look again while you\u2019re on its hotspot: that would drop you from it.';
async function scanNets(again){
  $('scan').disabled=true;nets='busy';drawNets();$('wifimsg').textContent='';
  /* The bar's radio leaves its channel while it scans, so a request now and then goes unanswered: keep asking. */
  for(let i=0;i<20;i++){let r={};try{r=await fetch('/api/wifi/scan'+(again&&i===0?'?again=1':'')).then(x=>x.json());}catch(e){}
    if(r.networks){const seen=new Set();nets=r.networks.filter(n=>n.ssid&&!seen.has(n.ssid)&&seen.add(n.ssid)).sort((a,b)=>b.rssi-a.rssi);drawNets();$('scan').disabled=false;if(r.held)$('wifimsg').textContent=heldNote(r.age);return;}
    await new Promise(z=>setTimeout(z,800));}
  nets='failed';drawNets();$('scan').disabled=false;
}
$('netscan').onclick=()=>scanNets(true);
$('scan').onclick=()=>scanNets(true);
$('apsave').onclick=async()=>{busy=Date.now();const body={always:$('apmode').value==='always',ssid:$('apssid').value.trim()};if($('appass').value)body.password=$('appass').value;
  /* Always on with the default password, which is in the README: suggest one of their own. */
  const dflt=body.always&&!body.password&&last&&last.ap&&last.ap.defaultPassword;
  const r=await post('/api/ap',body);$('apmsg').textContent=(r.message||(r.ok?'Saved':'Not saved'))+(r.ok&&dflt?' It still has the default password, so anyone nearby can join it: set your own under New password.':'');if(r.ok)$('appass').value='';};
$('apmode').onchange=$('apsave').onclick;
$('updcheck').onclick=()=>post('/api/update',{check:true});
/* Firmware questions are asked in the page's own pop-up, in plain words: what happens, and how to undo it. */
$('newv').onclick=()=>{if(phone.matches){showTab('settings','fold-fw');return;}const f=$('fold-fw');f.open=true;f.scrollIntoView({behavior:'smooth',block:'start'});};
$('updinstall').onclick=()=>{const ver=$('updinstall').textContent.replace('Install ',''),stock=last&&last.otherSlot.project&&!last.otherSlot.ours,was=stock&&plainName(last.otherSlot)?'old':'stock';
  ask({title:'Install '+ver+'?',sub:'The bar downloads it from GitHub, checks it, and restarts into it. This takes about a minute.'
    +(stock?' It goes where the '+was+' firmware is kept, so the '+was+' firmware will no longer be on the bar. To keep a copy, press Cancel and use '+(was==='old'?'Save the old firmware':'Dump stock firmware')+' first.':' The version running now stays on the bar, to go back to if needed.'),
    ok:'Install',warn:stock,act:async()=>{const r=await post('/api/update',{install:true});if(!r.ok)throw new Error(r.message||'It did not start');}});};
$('updauto').onchange=()=>{busy=Date.now();post('/api/update',{auto:$('updauto').checked});};
$('updself').onchange=()=>{busy=Date.now();$('updwin').hidden=!$('updself').checked;post('/api/update',{self:$('updself').checked});};
for(const id of ['updfrom','updto'])$(id).onchange=()=>{busy=Date.now();post('/api/update',{from:$('updfrom').value,to:$('updto').value});};
$('adwhen').onchange=()=>{busy=Date.now();post('/api/config',{addon:{when:$('adwhen').value}});};
$('mstatus').onclick=()=>{busy=Date.now();post('/api/config',{mode:'status'});};
$('mmusic').onclick=()=>{busy=Date.now();post('/api/config',{mode:'music'});};
$('musicidle').onchange=async()=>{busy=Date.now();const r=await post('/api/config',{music:{idle:$('musicidle').checked}});$('musicmsg').textContent=r.ok?'Saved':(r.message||'Not saved');};
$('sens').onchange=()=>{busy=Date.now();post('/api/config',{music:{sensitivity:$('sens').value}});};
const mstyleNow=()=>(document.querySelector('input[name=mstyle]:checked')||{}).value||'meter';
document.querySelectorAll('input[name=mstyle]').forEach(x=>x.onchange=()=>{busy=Date.now();post('/api/config',{music:{style:x.value}});});
/* The Music section's own little preview: a made-up song drawn the way the bar draws music, in the style and colours chosen. */
(()=>{const rows=[...document.querySelectorAll('.mst')].map(l=>({sty:l.querySelector('input').value,dots:[...l.querySelector('.mps').children]})),N=25;const flow=new Array(25).fill(0),spark=new Array(25).fill(0),rings=[9,9,9,9];let soft=0,facc=0;let lv=0,peak=0,hold=0,avg=0,pulse=0,since=1,wave=-9,t0=performance.now(),last=t0;
 const hsl=(h)=>'hsl('+Math.round(((h%1)+1)%1*360)+',100%,55%)',meter=(a)=>{const st=[[0,0,255],[0,255,0],[255,255,0],[255,128,0],[255,0,0]],x=Math.min(1,Math.max(0,a))*4,i=Math.min(3,Math.floor(x)),f=x-i;return st[i].map((c,j)=>c+(st[i+1][j]-c)*f);};
 const hex3=(h)=>[1,3,5].map(i=>parseInt(h.substr(i,2),16));
 setInterval(()=>{if(!$('fold-music').open||!$('fold-music').offsetParent||document.hidden)return;const now=performance.now(),k=0.25+(+$('mspeed').value||50)/100*1.5,t=(now-t0)/1000,dt0=Math.min(.1,(now-last)/1000),dt=dt0*k;last=now;
  const beat=Math.pow(Math.max(0,Math.sin(t*Math.PI*2*1.9)),8),x=Math.min(1,Math.max(0,0.35+0.25*Math.sin(t*1.3)*Math.sin(t*0.6)+0.45*beat));
  lv=x>lv?x:lv*0.88+x*0.12;if(lv>=peak){peak=lv;hold=.4;}else if((hold-=dt)<0)peak=Math.max(lv,peak-dt*.35);
  since+=dt;for(let n=0;n<4;n++)rings[n]+=dt;if(lv>avg+.18&&lv>.3&&since>.18){pulse=1;since=0;wave=0;let o=0;for(let n=1;n<4;n++)if(rings[n]>rings[o])o=n;rings[o]=0;}
  for(facc+=dt;facc>=.04;facc-=.04){flow.pop();flow.unshift(lv);}for(let i=0;i<N;i++){spark[i]*=Math.exp(-dt*6);if(Math.random()<lv*lv*dt*14)spark[i]=1;}soft+=(lv-soft)*Math.min(1,dt*4);avg+=(lv-avg)*Math.min(1,dt*3);pulse*=Math.exp(-dt*5);wave+=dt;
  const col=$('mcols').value,c1=hex3($('mc1').value||'#00c8ff'),c2=hex3($('mc2').value||'#ff2a6d');
  for(const {sty,dots} of rows)dots.forEach((d,i)=>{const a=i/(N-1);let rgb=col==='own'?c1.map((c,j)=>c+(c2[j]-c)*a):col==='across'?null:col==='cycle'?null:meter(a);
   let v;if(sty==='pulse')v=.08+.92*Math.max(pulse,lv*.35);
   else if(sty==='centre'){const l=lv*(N/2+.5)-Math.abs(i-(N-1)/2);v=l>=1?1:l>0?l:0;}
   else if(sty==='flow')v=flow[i];
   else if(sty==='ripple'){const dd=Math.abs(i-(N-1)/2);let w=0;for(const g of rings){if(g>1.2)continue;const o=Math.abs(dd-g*20);if(o<1.5)w=Math.max(w,(1-o/1.5)*(1-g/1.2));}v=Math.max(w,lv*.15);}
   else if(sty==='sparkle')v=Math.max(spark[i],lv*.1);
   else if(sty==='glow')v=.06+.94*soft;else if(sty==='wave'){const b=wave*N/.65-i;v=Math.max(b>-2&&b<8?(b<0?1+b/2:1-b/8):0,lv*.25);}
   else{const l=lv*N-i;v=l>=1?1:l>0?l:0;if(peak>.04&&i===Math.min(N-1,Math.floor(peak*N)))v=1;}
   const base=rgb?'rgb('+rgb.map(Math.round).join(',')+')':hsl(col==='across'?0.78*0.25*a:t*0.03+0.1*a);
   d.style.background=v<.04?'':'color-mix(in srgb,'+base+' '+Math.round(v*100)+'%,var(--off))';});},40);})();
$('mspeed').oninput=()=>{$('mspeedv').textContent=$('mspeed').value;};
$('mspeed').onchange=()=>{busy=Date.now();post('/api/config',{music:{speed:+$('mspeed').value}});};
$('mcols').onchange=()=>{busy=Date.now();$('mownrow').hidden=$('mcols').value!=='own';post('/api/config',{music:{colours:$('mcols').value}});};
const paintMcf=()=>{for(const id of ['mc1','mc2']){const l=$(id).parentNode;l.querySelector('i').style.background=$(id).value;l.querySelector('.hx').textContent=$(id).value.toUpperCase();}};
for(const id of ['mc1','mc2'])$(id).oninput=paintMcf;
for(const id of ['mc1','mc2'])$(id).onchange=()=>{busy=Date.now();paintMcf();post('/api/config',{music:{colour:$('mc1').value,colour2:$('mc2').value}});};
$('mpart').onchange=()=>{busy=Date.now();post('/api/config',{musicPart:$('mpart').value});};
/* Music sensitivity as four buttons; the hidden list underneath still does the saving. */
function paintSens(){document.querySelectorAll('#sensseg button').forEach(b=>b.setAttribute('aria-checked',b.dataset.v===$('sens').value?'true':'false'));}
document.querySelectorAll('#sensseg button').forEach(b=>b.onclick=()=>{$('sens').value=b.dataset.v;$('sens').onchange();paintSens();});
$('factory').onclick=()=>ask({title:'Reset all settings?',sub:'Clears everything Panda State has saved: looks, mode, schedule, add-ons, printer pairing and Wi-Fi. The bar restarts and comes back on the Wi-Fi and printer the stock firmware had saved, if any.',
  ok:'Reset',warn:true,act:async()=>{const r=await post('/api/factory');if(!r.ok)throw new Error(r.message||'The bar did not reset');$('fwmsg').textContent=r.message||'';}});
function showPrType(){const k=$('prtype').value==='klipper';$('klrow').hidden=!k;$('bbrow').hidden=k;/* Pair sits beside the last box of the kind of printer shown. */(k?$('klkey'):$('prcode')).after($('pair'));$('prhelp').textContent=k?'The address of the machine running Moonraker (Mainsail or Fluidd use the same one), or a Snapmaker U1\u2019s own address. Port 7125 unless you changed it.':'On the printer: Settings, then LAN Only or Network, shows the address and the access code.';}
$('prtype').onchange=showPrType;
let haOn=false;
function paintCtrl(s){if(Date.now()-busy>3000)$('ctrlon').checked=s.config.controllers!==false;$('ctrlsub').textContent='A dashboard or an automation sending the bar what to show'+(s.config.controllers!==false&&s.source==='controller'?' (one is, right now)':'')+'. Off, the bar turns them away and follows the printer itself.';}
function paintHa(){$('haon').checked=haOn;}
async function saveHa(){busy=Date.now();const body={on:haOn,host:$('hahost').value.trim(),port:+($('haport').value||1883),user:$('hauser').value.trim(),prefix:$('haprefix').value.trim()||'homeassistant'};if($('hapass').value)body.password=$('hapass').value;
  const r=await post('/api/ha',body);$('hamsg').textContent=r.message||(r.ok?'Saved':'Not saved');if(r.ok)$('hapass').value='';else{haOn=last&&last.homeAssistant?last.homeAssistant.on:false;paintHa();}}
/* Other bars: a group whose members pass every change to how they look on to each other. */
let bars=null;
function renderGroup(s){
  const g=s.group;if(!g)return;
  const m=g.members||[],n=m.length,behind=m.filter(x=>!x.inStep);
  $('grtitle').textContent=n?'Kept in step with '+(n===1?'one other bar':n+' other bars'):'Not linked with other bars';
  $('grsub').textContent=n?(behind.length?behind.length+' not caught up yet: '+behind.map(x=>x.name).join(', '):'All showing the same looks. A change on any of them reaches the others.'):'Link bars on other printers so they share one set of looks.';
  $('grsum').textContent=n?(n+1)+' bars linked'+(behind.length?' \u00b7 '+behind.length+' catching up':''):'Not linked';
  if($('sl-group'))$('sl-group').textContent=n?(n+1)+' bars':'Off';
  const h=m.map(x=>'<div class="srow2 grrow"><span class="nm"><b>'+esc(x.name||x.id)+'</b><span class="ds">'+esc(x.ip)+(x.why?' \u00b7 '+esc(x.why):'')+'</span></span><span class="grtag'+(x.inStep?'':' wait')+'">'+(x.inStep?'In step':'Catching up')+'</span><button class="warnb" data-rm="'+esc(x.id)+'">Unlink</button></div>').join('');
  if(h!==$('grmembers').dataset.h){$('grmembers').dataset.h=h;$('grmembers').innerHTML=h;
    $('grmembers').querySelectorAll('[data-rm]').forEach(b=>b.onclick=()=>{const x=m.find(y=>y.id===b.dataset.rm);ask({title:'Unlink '+(x?x.name:'this bar')+'?',sub:'It keeps the looks it has now, and stops taking changes from this group.',ok:'Unlink',warn:true,act:async()=>{const r=await post('/api/group',{remove:b.dataset.rm});if(!r.ok)throw new Error(r.message||'Not unlinked');}});});}
  $('grleavebox').hidden=!n;
  /* Mirror: this bar shows one linked bar's lights, LED for LED. Each bar chooses for itself. */
  $('mirbox').hidden=!n;
  const mo='<option value="">No, its own lights</option>'+m.map(x=>'<option value="'+esc(x.id)+'">'+esc(x.name||x.id)+'</option>').join('');
  if(mo!==$('mirror').dataset.h){$('mirror').dataset.h=mo;$('mirror').innerHTML=mo;}
  if(document.activeElement!==$('mirror')&&Date.now()-busy>2000)$('mirror').value=g.mirror||'';
  const mx=m.find(x=>x.id===g.mirror);
  $('mirhint').hidden=!g.mirror;$('mirhint').textContent=!g.mirror?'Show another linked bar\'s lights, LED for LED, instead of this one\'s own.':g.mirrorLive?'Showing '+(mx?mx.name:'that bar')+'\'s lights.':'Not reaching '+(mx?mx.name:'that bar')+', so it shows its own lights for now. Both need Panda State 1.0.';
  if(g.message&&Date.now()-busy>2000)$('grmsg').textContent=g.message;
  $('graddbtn').disabled=g.busy;
  if(Array.isArray(bars))drawBars(m);
}
/* ------------------------------------------------------------ First set-up guide
   Opens by itself on a bar fresh from the stock firmware (the bar decides that once, on its first start), and again
   from Firmware. Four steps: board, Wi-Fi, printer, lights. The bar keeps the step, so after it joins Wi-Fi the page,
   opened again on that network, carries on where it was. Skip set-up, or the last step, closes it for good. */
const SU={open:false,closed:false,step:1,board:'',wifiJoin:false,nets:null,net:'',hid:false,hidden:null,kind:'',form:false,pairing:false,foundSig:'',look:'',lk:null};
/* A board with a microphone of its own; the original Panda Status once its chip has answered. */
const ownMic=s=>s.board==='p2'||s.board==='popstatus'||s.board==='creator'||(s.board==='status'&&!!s.mic&&s.mic.found);
const SUBOARDS={p2:['Panda Status P2','25 LEDs and a microphone'],status:['Panda Status (original)','25 LEDs and a microphone'],lux:['Panda Lux RGB','16 RGBW LEDs'],rgb:['Panda RGB Controller','Two 24 V channels'],popstatus:['PopStatus','27 LEDs and a microphone'],aura:['Panda Aura A1','60 LEDs along the gantry'],auramini:['Panda Aura A1 mini','42 LEDs along the gantry'],creator:['Creator Status','24, 29 or 34 LEDs (K2, K2 Pro, K2 Plus) and a microphone'],custom:['My own board','']};
const SUTICK='<span class="suic" aria-hidden="true"><svg viewBox="0 0 20 20"><path d="M4 10.5l4 4 8-9"/></svg></span>';
/* The usage count: asked once, with two equal answers and nothing chosen for the owner, then a switch under Firmware. */
let countAsked=false;
async function countShow(){const c=await fetch('/api/count').then(r=>r.json()).catch(()=>null);if(!c)return '';
  const BN={p2:'Panda Status P2',status:'Panda Status',lux:'Panda Lux RGB',rgb:'Panda RGB Controller',popstatus:'PopStatus',aura:'Panda Aura A1',auramini:'Panda Aura A1 mini',creator:'Creator Status',custom:'My own board'};
  const HW={stock:'Read from the stock firmware',panda:'Kept from an earlier Panda State',owner:'Chosen by you'};
  const CN={id:['Random ID'],board:['Board'],version:['Version'],boardHow:['How the board was found'],restart:['Last restart'],crashes:['Crashes since the last report'],
    crash:['Last crash'],features:['Features turned on'],printer:['Printer model']};
  const RS={'power on':'Power on',restart:'Normal restart',crash:'A crash',watchdog:'Froze, and was restarted',brownout:'Power dipped',other:'Other'};
  const FN={music:'Music mode',homeAssistant:'Home Assistant',addOn:'An add-on',autoUpdate:'Installs updates by itself'};
  const val=(k,v)=>k==='board'?(BN[v]||v):k==='boardHow'?(HW[v]||v):k==='restart'?(RS[v]||v)
    :k==='features'?(Object.keys(v).filter(x=>v[x]).map(x=>FN[x]||x).join(', ')||'None')
    :k==='crash'?((RS[v.reason]||v.reason)+(v.part?', in '+v.part+', '+v.upFor+' after starting. Code addresses '+[v.at].concat(v.trace||[]).join(' ')+', '+v.memoryKB+' KB free':''))
    :String(v);
  const rows=Object.entries(c.sends||{}).map(([k,v])=>'<tr><td>'+esc((CN[k]||[k])[0])+'</td><td>'+esc(val(k,v))+'</td></tr>').join('');
  return'<p>What would be shared:</p><table class="cntab">'+rows+'</table>'
    +'<p>Nothing about you or your network. Turn it off any time under <b>Firmware</b>.</p>';}
async function countAsk(){countAsked=true;const body=await countShow();
  ask({title:'Help make Panda State better',sub:'Share crash and usage reports from your bar, so crashes get found and fixed and new releases are tested on the boards and printers people really use.',ok:'Share reports',act:async()=>{const r=await post('/api/count',{on:true});if(!r.ok)throw new Error(r.message||'Not saved');}});
  $('mbody').innerHTML=body;$('mbody').className='notes';$('mok').className='';$('mcancel').textContent='No thanks';
  $('mcancel').onclick=async()=>{$('modal').hidden=true;$('modal').onclick=null;document.onkeydown=null;await post('/api/count',{on:false});};}
function countCheck(s){if(!s.count)return;if(document.activeElement!==$('counton'))$('counton').checked=s.count.on;
  if(!s.count.asked&&!countAsked&&(!s.setup||s.setup.done)&&!SU.open&&$('modal').hidden)countAsk();}
$('counton').onchange=async()=>{busy=Date.now();const r=await post('/api/count',{on:$('counton').checked});$('fwmsg').textContent=r.message||'';};
$('countsee').onclick=async(e)=>{e.preventDefault();e.stopPropagation();const body=await countShow();
  ask({title:'What the count sends, and why',ok:''});$('mbody').innerHTML=body;$('mbody').className='notes';$('mok').hidden=true;$('mcancel').textContent='Close';};
function suCheck(s){if(!s.setup||SU.closed)return;if(!s.setup.done&&!SU.open)suOpen(s.setup.step||1);if(SU.open)suLive(s);}
function suOpen(n){SU.lk=null;SU.open=true;SU.closed=false;SU.step=Math.min(5,Math.max(1,n));SU.board='';SU.wifiJoin=false;SU.form=false;SU.pairing=false;$('su').prepend(document.querySelector('.glow'));$('su').hidden=false;document.body.classList.add('insu');suDraw();}
function suClose(){SU.open=false;SU.closed=true;$('pin').before(document.querySelector('.glow'));$('su').hidden=true;document.body.classList.remove('insu');}
function suGo(n){SU.step=n;if(!SU.lk||SU.lk.st!=='busy')SU.lk=null;SU.wifiJoin=false;SU.form=false;SU.pairing=false;post('/api/setup',{step:n});suDraw();$('su').scrollTop=0;}
$('suskip').onclick=async()=>{await post('/api/setup',{done:true});suClose();};
function suSet(title,sub,body,note,back,next){
  $('sut').textContent=title;$('susub').textContent=sub;$('subody').innerHTML=body;$('sunote').textContent=note||'';$('sunote').hidden=!note;
  $('suback').textContent=back||'';$('suback').hidden=!back;$('suback').onclick=null;$('sunext').textContent=next;$('sunext').disabled=false;$('sunext').parentNode.classList.remove('eq');$('suprev').textContent='Back';$('suprev').removeAttribute('aria-label');$('sunext').onclick=null;$('sumsg').textContent='';
}
function suDraw(){
  const s=last||{},n=SU.step;
  $('suver').textContent=s.version||'';
  $('suprog').innerHTML=[1,2,3,4,5].map(i=>'<i'+(i<=n?' class="on"':'')+'></i>').join('');
  $('sustep').textContent='Step '+n+' of 5 \u00b7 '+['Board','Wi-Fi','Printer','Lights','Share'][n-1];
  [suBoard,suWifi,suPrinter,suLights,suShare][n-1](s);
  $('suprev').hidden=n===1;$('suprev').onclick=()=>suGo(n-1);
}
/* 1. Board: what the bar took itself for, to confirm or change; and, while the stock firmware is still in the other slot, a copy of it to keep. */
function suBoard(s){
  chipFill(s);const only=onlyOwn(s),pick=SU.board||s.board||(only?'custom':'');
  suSet(only?'Set up your strip':s.board?'Is this your board?':'Which board is this?',
    only?'Say how the light strip is wired to the board, and the lights come on.':s.board?(s.boardHow==='owner'?'This is what you chose. ':'The bar worked this out from the firmware it replaced. ')+'Check it matches what you have, so the right lights are driven.':(s.otherSlot&&s.otherSlot.project?'The bar could not tell from the firmware it replaced.':'Nothing on the bar says which board it is.')+' Pick the one you have, so the right lights are driven.',
    (only?'':'<div class="suopts">'+Object.entries(SUBOARDS).map(([k,[nm,d]])=>'<label class="suopt'+(k===pick?' sel':'')+'"><input type="radio" name="suboard" value="'+k+'"'+(k===pick?' checked':'')+'><span class="sn"><b>'+nm+'</b><span>'+(d||'An '+chipOf(s)+' with a light strip on it')+'</span></span></label>').join('')+'</div>')
    +(pick==='custom'?'<div class="sugrid"><label class="sufld"><span>Data pin</span><select id="suownpin">'+$('ownpin').innerHTML+'</select></label><label class="sufld"><span>Power pin</span><select id="suownpower">'+$('ownpower').innerHTML+'</select></label></div>'
      +'<label class="sufld"><span>Strip type</span><select id="suownstrip">'+STRIP_OPTS+'</select></label><label class="sufld"><span id="suownledb">Number of LEDs</span><input id="suownleds" type="text" inputmode="numeric" maxlength="5" autocomplete="off"></label><div class="suownt"><p id="suowntip"></p><p id="suownledds"></p></div>':'')
    +(s.otherSlot&&s.otherSlot.project&&!s.otherSlot.ours?'<div class="suwarn"><span class="suic" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M12 4v11M7 11l5 5 5-5M5 20h14"/></svg></span><span class="suwt"><em>BEFORE YOUR FIRST UPDATE</em><b>Save the '+(plainName(s.otherSlot)?'firmware it had before':'stock firmware')+'</b><span>It is still on the bar, but the first update writes over it. Save a copy now and you can always go back.</span></span><button id="susave">Save a copy</button></div>':''),
    pick==='custom'?'The data pin is the GPIO number the strip\u2019s data wire goes to. Leave the power pin at None unless your controller\u2019s guide names a relay pin.':'Not sure? The name is printed on the board itself.','',pick&&(pick!==s.board||pick==='custom')?'Set and restart':'Yes, that is it');
  for(const r of document.getElementsByName('suboard'))r.onchange=()=>{SU.board=r.value;suBoard(last||s);const c=document.querySelector('[name=suboard]:checked');if(c)c.focus({preventScroll:true});};
  if(pick==='custom'){const btn=()=>{const w=ownRead('suown');ownTips('suown');$('sunext').textContent=ownSame(last||s,w)?'Yes, that is it':'Set and restart';};
    ownPut('suown',s);$('suownpin').onchange=$('suownpower').onchange=$('suownstrip').onchange=$('suownleds').oninput=btn;btn();}
  if($('susave'))$('susave').onclick=()=>{location.href='/api/otherslot.bin';};
  $('sunext').onclick=async()=>{
    if(!pick){$('sumsg').textContent='Pick the board you have.';return;}
    const own=pick==='custom'?ownRead('suown'):null;
    if(own&&own.bad){$('sumsg').textContent=own.bad;$('suown'+(own.at||'leds')).focus();return;}
    if(own?ownSame(last||s,own):pick===s.board)return suGo(2);
    $('sunext').disabled=true;
    /* The step first: the bar answers nothing more once it has the board, as it restarts. As another board it comes back to a page that loads afresh, at that step. */
    await post('/api/setup',{step:2});
    const r=await post('/api/board',own?ownBody(own):{board:pick});
    if(!r.ok){post('/api/setup',{step:1});$('sumsg').textContent=r.message||'Not changed';$('sunext').disabled=false;return;}
    /* The hotspot's own name goes with the board, unless the owner gave it one: only the P2 has another. */
    const was=!s.wifiConnected&&s.ap&&s.ap.ssid,ap=was==='PandaState-Setup'&&pick==='p2'?'PandaP2-Setup':was==='PandaP2-Setup'&&pick!=='p2'?'PandaState-Setup':was;
    if(pick===s.board){SU.board='';SU.step=2;suDraw();$('su').scrollTop=0;}
    $('sumsg').textContent='The bar is restarting as '+(own?'your own board':'a '+SUBOARDS[pick][0])+'. This page catches up when it is back.'+(ap?' If this device drops off its Wi-Fi, join '+ap+'.':'');
  };
}
/* 2. Wi-Fi: the network the bar is on, to keep; or a list to join one from. */
function suWifi(s){
  if(s.wifiConnected&&!SU.wifiJoin){
    suSet('Your Wi-Fi is already set',s.nameClash?'The bar is on this network. One thing to change: its address.':'The bar is on this network. Nothing to type.',
      '<div class="sulist"><div class="suok">'+SUTICK+'<span class="sn"><b>'+esc(s.wifiName||'Your network')+'</b><span class="okt">Connected</span></span><span class="bars" aria-hidden="true">'+[1,2,3,4].map(b=>'<i'+(b<=sigBars(s.rssi)?' class="on"':'')+'></i>').join('')+'</span></div>'
      +'<div class="surow"><span>Signal</span><b>'+sigWord(s.rssi)+'</b></div><div class="surow"><span>Password</span><b>Saved on the bar, hidden</b></div></div>'
      /* Another bar already answers to this one's address: it gets its own here, before the page is opened by name again. */
      +(s.nameClash?'<div class="sulist suaddr"><p><b>'+esc(s.nameClash.with||'Another bar')+'</b> already opens at '+esc(s.hostname)+'.local. Give this bar its own address so each page is easy to find.</p><label class="suaddrin"><input id="suhost" type="text" value="'+esc(s.nameClash.free||'')+'" aria-label="This bar\u2019s address" autocomplete="off" spellcheck="false" autocapitalize="off"><span>.local</span></label></div>':''),'','Use another','Keep this network');
    $('suback').onclick=()=>{SU.wifiJoin=true;suDraw();};
    $('sunext').onclick=async()=>{
      const h=$('suhost')&&$('suhost').value.trim();
      if(!h||h===s.hostname){suGo(3);return;}
      $('sunext').disabled=true;await post('/api/setup',{step:3});
      const r=await post('/api/hostname',{name:h});
      if(!r.ok){post('/api/setup',{step:2});$('sumsg').textContent=r.message||'Not saved';$('sunext').disabled=false;return;}
      location.href='http://'+h+'.local'+location.pathname;
    };
    return;
  }
  const host=(s.hostname||'pandastate')+'.local';
  suSet('Join your Wi-Fi','Pick your network. It has to be a 2.4 GHz one; the bar cannot see 5 GHz networks.',
    '<div class="sulist" id="sunets"></div><label class="sufld" id="suhidf"'+(SU.hid?'':' hidden')+'><span>Network name</span><input id="suname" type="text" placeholder="Its exact name, as your router shows it" autocomplete="off" spellcheck="false" autocapitalize="off"></label><label class="sufld"><span>Password</span><input id="supw" type="password" placeholder="Your Wi-Fi password" autocomplete="off"></label>',
    'The bar joins it. Put this device back on the same network and open '+host+', and the set-up carries on there.','Scan again','Join');
  suNets();
  if(!Array.isArray(SU.nets)&&SU.nets!=='busy')suScan(false);
  $('suback').onclick=()=>suScan(true);
  $('sunext').onclick=async()=>{
    const nm=SU.hid?$('suname').value.trim():SU.net;
    if(!nm){$('sumsg').textContent=SU.hid?'Type your network\u2019s name.':'Pick your network.';if(SU.hid)$('suname').focus();return;}
    if(new TextEncoder().encode(nm).length>32){$('sumsg').textContent='A network name is at most 32 characters.';return;}
    $('sunext').disabled=true;await post('/api/setup',{step:3});
    const r=await post('/api/wifi',{ssid:nm,password:$('supw').value});
    $('sumsg').textContent=r.message||(r.ok?'Joining it now.':'Not saved');if(!r.ok)$('sunext').disabled=false;
  };
}
function suNets(){
  const L=$('sunets');if(!L)return;
  if(SU.nets==='busy'||SU.nets===null){L.innerHTML='<div class="sunone"><i class="spin"></i> Looking for networks\u2026</div>';return;}
  /* A hidden network sends no name, so it cannot be listed by one: a last row asks for it. With one in range it says so, with its signal. */
  const heard=typeof SU.hidden==='number';
  const hid='<label class="surad"><input type="radio" name="sunet" value=""'+(SU.hid?' checked':'')+'><span class="sn"><b>'+(heard?'Hidden network':'Not listed?')+'</b><span>Type its name</span></span>'+(heard?'<span class="bars" aria-hidden="true">'+[1,2,3,4].map(b=>'<i'+(b<=sigBars(SU.hidden)?' class="on"':'')+'></i>').join('')+'</span>':'')+'</label>';
  if(SU.nets==='failed'||!SU.nets.length)L.innerHTML='<div class="sunone">'+(SU.nets==='failed'?'The scan did not finish. Try Scan again.':'No 2.4 GHz networks found. Try Scan again.')+'</div>'+hid;
  else L.innerHTML=(typeof SU.held==='number'?'<div class="sunone">'+heldNote(SU.held)+'</div>':'')+SU.nets.slice(0,8).map(n=>'<label class="surad"><input type="radio" name="sunet" value="'+esc(n.ssid)+'"'+(n.ssid===SU.net?' checked':'')+'><span class="sn"><b>'+esc(n.ssid)+'</b>'+(n.open?'<span>No password</span>':'')+'</span><span class="bars" aria-hidden="true">'+[1,2,3,4].map(b=>'<i'+(b<=sigBars(n.rssi)?' class="on"':'')+'></i>').join('')+'</span></label>').join('')+hid;
  for(const r of document.getElementsByName('sunet'))r.onchange=()=>{SU.hid=!r.value;SU.net=r.value;const f=$('suhidf');if(f){f.hidden=!SU.hid;if(SU.hid)$('suname').focus();}};
}
async function suScan(again){
  SU.nets='busy';suNets();
  for(let i=0;i<20;i++){let r={};try{r=await fetch('/api/wifi/scan'+(again&&i===0?'?again=1':'')).then(x=>x.json());}catch(e){}
    if(r.networks){const seen=new Set();SU.held=r.held?r.age:null;SU.hidden=typeof r.hidden==='number'?r.hidden:null;SU.nets=r.networks.filter(n=>n.ssid&&!seen.has(n.ssid)&&seen.add(n.ssid)).sort((a,b)=>b.rssi-a.rssi);suNets();return;}
    await new Promise(z=>setTimeout(z,800));}
  SU.nets='failed';suNets();
}
/* 3. Printer: the one the bar is paired with, to keep; or Bambu Lab (offering the printers it hears) or Klipper, with a check that it answers. */
function suPrinter(s){
  const p=s.printer||{};
  if(p.paired&&!SU.form&&!SU.pairing){
    const nm=p.model||(p.type==='klipper'?'Klipper':'Bambu Lab printer');
    suSet('Your printer is paired',p.connected?'The bar is following it. Nothing to type.':'The bar has it saved, but cannot reach it right now.',
      '<div class="sugood'+(p.connected?'':' bad')+'">'+SUTICK+'<span class="sn"><b>'+esc(nm)+'</b><span>'+(p.connected?'Connected at ':'Saved at ')+esc(p.ip)+'</span></span></div>','','Use another','Keep this printer');
    $('suback').onclick=()=>{SU.form=true;suDraw();};
    $('sunext').onclick=()=>suGo(4);
    return;
  }
  const k=SU.kind||(p.type==='klipper'?'klipper':'bambu');SU.kind=k;
  const seg='<div class="suseg"><button data-k="bambu"'+(k==='bambu'?' class="on"':'')+'>Bambu Lab</button><button data-k="klipper"'+(k==='klipper'?' class="on"':'')+'>Klipper or U1</button></div>';
  if(k==='bambu'){
    suSet('Pair your printer','The bar listens to the printer over your network. Nothing goes through the cloud.',
      seg+'<div id="sufound"></div><label class="sufld"><span>Printer address</span><input id="suip" type="text" placeholder="192.168.1.50" autocomplete="off"></label>'
      +'<div class="sugrid"><label class="sufld"><span>Serial number</span><input id="susn" type="text" placeholder="From the printer" autocomplete="off" spellcheck="false"></label><label class="sufld"><span>Access code</span><input id="sucode" type="password" placeholder="8 characters" autocomplete="off"></label></div><div id="suprres"></div>',
      'All three are on the printer\u2019s screen, in its network settings. A printer the bar hears is offered above.','Skip for now','Pair');
    SU.foundSig='';suFound(s);
  }else{
    suSet('Connect your printer','The bar asks Moonraker every two seconds how the print is going. Nothing goes through the cloud.',
      seg+'<label class="sufld"><span>Moonraker address</span><input id="suip" type="text" placeholder="192.168.1.60" autocomplete="off"></label>'
      +'<div class="sugrid port"><label class="sufld"><span>Port</span><input id="suport" type="text" inputmode="numeric" value="7125"></label><label class="sufld"><span>API key</span><input id="sukey" type="password" placeholder="Only if it asks for one" autocomplete="off"></label></div><div id="suprres"></div>',
      'Most installs need no API key, a Snapmaker U1 included: use the address on its screen. If yours does need one, it is in your Klipper web page\u2019s settings.','Skip for now','Use this printer');
  }
  for(const b of document.querySelectorAll('.suseg button'))b.onclick=()=>{SU.kind=b.dataset.k;SU.pairing=false;suDraw();};
  $('suback').onclick=()=>suGo(4);
  $('sunext').onclick=async()=>{
    $('sunext').disabled=true;
    const body=k==='klipper'?{type:'klipper',host:$('suip').value.trim(),port:+($('suport').value||7125),key:$('sukey').value}:{ip:$('suip').value.trim(),serial:$('susn').value.trim(),code:$('sucode').value};
    const r=await post('/api/printer',body);
    if(!r.ok){$('sumsg').textContent=r.message||'Not saved';$('sunext').disabled=false;return;}
    SU.pairing=true;SU.pairIp=body.ip||body.host;SU.pairAt=Date.now();$('suprres').innerHTML='<div class="sugood"><span class="suic" aria-hidden="true"><i class="spin"></i></span><span class="sn"><b>'+(k==='klipper'?'Asking Klipper\u2026':'Connecting to the printer\u2026')+'</b><span>This takes a few seconds.</span></span></div>';
  };
}
/* The Bambu Lab printers the bar hears, offered to pick; drawn again only when that list changes, so what is typed stays. */
function suFound(s){
  const F=$('sufound');if(!F)return;
  const list=s.printersFound||[],sig=JSON.stringify(list);if(sig===SU.foundSig)return;SU.foundSig=sig;
  F.innerHTML=list.length?'<div class="sulist">'+list.map((f,i)=>'<label class="surad"><input type="radio" name="sufound" value="'+i+'"><span class="sn"><b>'+esc(f.name||'Bambu Lab printer')+'</b><span>On your network at '+esc(f.ip)+'</span></span></label>').join('')+'</div>':'';
  for(const r of document.getElementsByName('sufound'))r.onchange=()=>{const f=list[+r.value];$('suip').value=f.ip;$('susn').value=f.serial;$('sucode').focus();};
  if(list.length===1&&!$('suip').value&&!$('susn').value){const r=document.getElementsByName('sufound')[0];r.checked=true;$('suip').value=list[0].ip;$('susn').value=list[0].serial;}
}
/* A new bar beside others: on the Lights step it is offered a place in their group, as the looks are what a group shares.
   Offered, never done by itself: it replaces this bar's looks, and two homes can share a network. */
/* The bars found, sorted into the groups they are in; a bar linked with none is one by itself. Bars that have missed a change may not list each other both ways, so either way counts. */
function barGroups(list){const left=new Map(list.map(b=>[b.id,b])),out=[];
  while(left.size){const g=[left.values().next().value];left.delete(g[0].id);
    for(let i=0;i<g.length;i++)for(const b of [...left.values()])if((g[i].with||[]).includes(b.id)||(b.with||[]).includes(g[i].id)){g.push(b);left.delete(b.id);}
    const best=g.reduce((a,b)=>(b.links||0)>(a.links||0)?b:a),n=Math.max(g.length,(best.links||0)+1);
    out.push({n,ip:best.ip,ids:g.map(b=>b.id),names:nameList(g.map(b=>b.name),n-g.length),locked:!!best.locked});}
  return out.sort((a,b)=>b.n-a.n);}
function nameList(a,more){const l=a.slice();if(more>0)l.push(more+' more');return l.length<2?l.join(''):l.slice(0,-1).join(', ')+' and '+l[l.length-1];}
async function suNear(){
  const L=SU.lk={st:'look',groups:[]};
  for(let i=0;i<50&&SU.open&&SU.lk===L;i++){let r={};try{r=await fetch('/api/bars'+(i===0?'?again=1':'')).then(x=>x.json());}catch(e){}
    if(r.bars){L.groups=barGroups(r.bars);break;}
    await new Promise(z=>setTimeout(z,1000));}
  if(SU.lk===L&&L.st==='look'){L.st='offer';suLinkDraw(last||{});}
}
function suLinkDraw(s){
  const E=$('sulink'),L=SU.lk;if(!E||!L)return;
  const m=s.group&&s.group.members||[];let h='';
  if(m.length)h='<div class="sugood">'+SUTICK+'<span class="sn"><b>Linked with '+esc(nameList(m.map(x=>x.name||x.id),0))+'</b><span>It shows their looks. A change here now changes them all.</span></span></div>';
  else if(L.st==='look')h=s.barsKnown?'<div class="netbusy"><i class="spin"></i>Looking for your other bars\u2026</div>':'';
  else if(L.groups.length)h='<div class="sulkh"><b>Link with your other bars?</b><span>This bar takes their looks, and a change on any of them reaches them all.</span></div><div class="suopts one">'
    +L.groups.map((g,i)=>'<div class="suopt"><span class="sn"><b>'+esc(g.names)+'</b><span>'+(g.locked?'Has a page password. Give this bar the same one in Settings, then link them there.':g.n>1?g.n+' bars linked together':'Not linked with other bars yet')+'</span></span>'
      +(g.locked?'':'<button class="go" data-i="'+i+'"'+(L.st==='busy'?' disabled':'')+'>'+(L.st==='busy'&&L.i===i?'Linking\u2026':'Link')+'</button>')+'</div>').join('')+'</div>'+(L.msg?'<div class="sulkm" role="status">'+esc(L.msg)+'</div>':'');
  if(h===E.dataset.h)return;E.dataset.h=h;E.innerHTML=h;
  for(const b of E.querySelectorAll('[data-i]'))b.onclick=async()=>{L.i=+b.dataset.i;L.st='busy';L.msg='';L.at=Date.now();suLinkDraw(last||{});
    const r=await post('/api/group',{join:L.groups[L.i].ip});if(!r.ok){L.st='offer';L.msg=r.message||'Not linked';suLinkDraw(last||{});}};
}
function suLinkLive(s){
  const L=SU.lk,g=s.group;if(!L||!g)return;
  const n=(g.members||[]).length;
  if(L.st==='busy'&&!n&&!g.busy&&Date.now()-L.at>4000){L.st='offer';L.msg=g.message||'Not linked';}
  if(L.was===0&&n){L.st='done';L.doneAt=Date.now();L.rev=-1;}
  L.was=n;
  /* The looks arrive just after the link: the step is drawn again so its brightness and times are the group's. */
  if(L.doneAt&&Date.now()-L.doneAt<60000&&L.rev!==g.rev&&!TP.el){L.rev=g.rev;SU.look='';suLights(s);}
  suLinkDraw(s);
}
/* What changes while a step is open: the printers heard, and whether the one just paired answers. */
function suLive(s){
  if(SU.step===4)suLinkLive(s);
  if(SU.step===3&&SU.kind==='bambu'&&!SU.pairing)suFound(s);
  if(SU.step===3&&SU.pairing&&$('suprres')){
    const p=s.printer||{};
    /* The bar takes a moment to let the old printer go: only what it says about the one just entered, a few seconds on, counts. */
    if(p.ip!==SU.pairIp||Date.now()-SU.pairAt<3000)return;
    if(p.connected){
      $('suprres').innerHTML='<div class="sugood">'+SUTICK+'<span class="sn"><b>Found it: '+esc(p.model||(p.type==='klipper'?'Klipper':'the printer'))+' is talking</b><span>'+(p.state?cap(p.state):'Connected')+(p.bed!==undefined?' \u00b7 bed '+Math.round(p.bed)+'\u00b0C':'')+'</span></span></div>';
      $('sunext').textContent='Next';$('sunext').disabled=false;$('sunext').onclick=()=>suGo(4);
    }else if(p.error){
      $('suprres').innerHTML='<div class="sugood bad">'+SUTICK.replace('M4 10.5l4 4 8-9','M6 6l8 8M14 6l-8 8')+'<span class="sn"><b>Not answering yet</b><span>'+esc(p.error)+'</span></span></div>';
      $('sunext').textContent='Try again';$('sunext').disabled=false;
    }
  }
}
/* 4. Lights: a ready-made look, the states to try, brightness, dark at night, and music where the bar has a microphone. */
function suLights(s){
  const c=s.config||{},sc=c.schedule||{},mic=s.mic&&s.mic.found;
  suSet('Set the lights','Apply a look, or tap a state to try it. Change anything later on the main page.',
    '<div class="sustrip" id="sustrip" aria-hidden="true">'+'<i></i>'.repeat(25)+'</div><div id="sulink"></div>'
    +'<div class="sulooks">'+Object.entries(LOOKS).map(([nm,L])=>'<div class="sulook'+(nm===SU.look?' sel':'')+'"><span><b>'+nm+'</b><span class="sud" aria-hidden="true">'+['idle','printing','paused','finished','error'].map(x=>'<i style="background:'+L[x]+'"></i>').join('')+'</span></span><button data-look="'+nm+'">'+(nm===SU.look?'Applied':'Apply')+'</button></div>').join('')+'</div>'
    +'<div class="suchips" role="group" aria-label="Try a state">'+STATES.map(x=>'<button data-s="'+x+'"><i style="background:'+ROWS[x].colour.value+'"></i>'+cap(x)+'</button>').join('')+'</div>'
    +'<label class="subri"><span>Brightness</span><input id="subri" type="range" min="0" max="100" value="'+(c.brightness||0)+'"><b id="subriv">'+(c.brightness||0)+'%</b></label>'
    +'<div class="suopts one"><div class="suopt"><span class="sn"><b>Dark at night</b><span class="sutimes"><input type="time" id="sufrom" aria-label="Dark from" value="'+esc(sc.from||'22:00')+'"> to <input type="time" id="suto" aria-label="Dark until" value="'+esc(sc.to||'07:00')+'"></span></span><label class="swt"><input type="checkbox" id="sudark" role="switch" aria-label="Dark at night"'+(sc.enabled?' checked':'')+'><i></i></label></div>'
    +(mic?'<label class="suopt"><span class="sn"><b>Dance to music</b><span>Uses the microphone on the bar</span></span><span class="swt"><input type="checkbox" id="sumusic" role="switch"'+(c.mode==='music'?' checked':'')+'><i></i></span></label>':'')+'</div>',
    '','Skip for now','Looks good');
  if(!SU.lk)suNear();
  suLinkDraw(last||s);
  for(const b of document.querySelectorAll('.sulook button'))b.onclick=async()=>{await applyLook(b.dataset.look);SU.look=b.dataset.look;suLights(last||s);};
  /* The state tapped stays lit for the 8 seconds the bar shows it. */
  for(const b of document.querySelectorAll('.suchips button'))b.onclick=()=>{post('/api/preview',{state:b.dataset.s,progress:60,seconds:8});
    for(const o of document.querySelectorAll('.suchips button'))o.classList.toggle('on',o===b);clearTimeout(SU.chipT);SU.chipT=setTimeout(()=>b.classList.remove('on'),8000);};
  tpWire($('subody'));
  $('subri').oninput=()=>{$('subriv').textContent=$('subri').value+'%';};
  $('subri').onchange=()=>{busy=Date.now();post('/api/config',{brightness:+$('subri').value});};
  const dark=()=>{busy=Date.now();post('/api/config',{schedule:{enabled:$('sudark').checked,from:$('sufrom').value||'22:00',to:$('suto').value||'07:00',level:sc.level||0}});};
  $('sudark').onchange=dark;$('sufrom').onchange=dark;$('suto').onchange=dark;
  if($('sumusic'))$('sumusic').onchange=()=>{busy=Date.now();post('/api/config',{mode:$('sumusic').checked?'music':'status'});};
  const next=()=>suGo(5);
  $('suback').onclick=next;$('sunext').onclick=next;
}
/* 5. Share: the crash and usage reports, asked here so a new bar is asked once, at the end, and not by a pop-up later. */
async function suShare(s){
  suSet('Help make Panda State better','Share crash and usage reports from your bar, so crashes get found and fixed and new releases are tested on the boards and printers people really use.',
    '<div class="notes" id="sushare">Loading…</div>','','No thanks','Share reports');
  $('sunext').parentNode.classList.add('eq');$('suprev').textContent='\u2190';$('suprev').setAttribute('aria-label','Back');
  const finish=async(on)=>{$('sunext').disabled=true;await post('/api/count',{on});countAsked=true;await post('/api/setup',{done:true});suClose();showTab('bar');};
  $('suback').onclick=()=>finish(false);$('sunext').onclick=()=>finish(true);
  try{$('sushare').innerHTML=await countShow();}catch(e){$('sushare').textContent='';}
}
function SUSTRIP(hex){const S=$('sustrip');if(!S)return;[...S.children].forEach((el,i)=>{const c='#'+hex.substr(i*6,6),off=c==='#000000';el.style.backgroundColor=off?'':c;el.style.color=off?'transparent':c;});}
$('suagain').onclick=async()=>{await post('/api/setup',{again:true});SU.closed=false;suOpen(1);};
/* ------------------------------------------------------------ Time picker
   Every time box on the page is read-only (so a phone does not open its own picker) and opens this list instead:
   hours, minutes in fives (and the time's own minute, if it is between), and AM/PM where this device shows 12-hour
   times. Choosing sets the box and fires change, as typing into it would; a minute closes the list. */
const TP={el:null,input:null},TPH12=!!new Intl.DateTimeFormat(undefined,{hour:'numeric'}).resolvedOptions().hour12;
const tpText=v=>{if(!v)return '--:--';let [h,m]=v.split(':').map(Number);return TPH12?((h%12)||12)+':'+String(m).padStart(2,'0')+(h<12?' AM':' PM'):String(h).padStart(2,'0')+':'+String(m).padStart(2,'0');};
/* Each time box gets its button; setting the box's value from code shows on the button too. */
const TPVAL=Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value');
function tpWire(root){for(const inp of root.querySelectorAll('input[type=time]:not([hidden])')){
  const b=document.createElement('button');b.type='button';b.className='tbox';b.setAttribute('aria-label',inp.getAttribute('aria-label')||'Time');b.tpInput=inp;inp.tpBox=b;
  inp.hidden=true;inp.after(b);b.textContent=tpText(TPVAL.get.call(inp));
  Object.defineProperty(inp,'value',{configurable:true,get(){return TPVAL.get.call(this);},set(v){TPVAL.set.call(this,v);b.textContent=tpText(TPVAL.get.call(this));}});}}
function tpClose(){if(TP.el){TP.el.remove();TP.el=null;TP.input=null;}}
function tpOpen(inp){
  tpClose();const box=inp.tpBox;
  let [h,m]=(inp.value||'00:00').split(':').map(Number);
  const pad=n=>String(n).padStart(2,'0'),mins=[...Array(12).keys()].map(i=>i*5);if(!mins.includes(m)){mins.push(m);mins.sort((a,b)=>a-b);}
  const cols=TPH12?[['h',[12,1,2,3,4,5,6,7,8,9,10,11]],['m',mins],['p',['AM','PM']]]:[['h',[...Array(24).keys()]],['m',mins]];
  const el=document.createElement('div');el.className='tpop';el.setAttribute('role','dialog');el.setAttribute('aria-label',inp.getAttribute('aria-label')||'Time');
  const on=(c,v)=>c==='h'?(TPH12?((h%12)||12)===v:h===v):c==='m'?m===v:(h<12?'AM':'PM')===v;
  const draw=()=>{for(const b of el.querySelectorAll('button'))b.classList.toggle('on',on(b.dataset.c,b.dataset.c==='p'?b.dataset.v:+b.dataset.v));};
  el.innerHTML=cols.map(([c,vals])=>'<div class="col">'+vals.map(v=>'<button type="button" data-c="'+c+'" data-v="'+v+'">'+(c==='p'?v:c==='h'&&TPH12?v:pad(v))+'</button>').join('')+'</div>').join('');
  el.onclick=e=>{const b=e.target.closest('button');if(!b)return;const c=b.dataset.c,v=b.dataset.v;
    if(c==='h')h=TPH12?(+v%12)+(h>=12?12:0):+v;else if(c==='m')m=+v;else h=(h%12)+(v==='PM'?12:0);
    inp.value=pad(h)+':'+pad(m);inp.dispatchEvent(new Event('change'));draw();if(c==='m'){tpClose();box.focus();}};
  document.body.appendChild(el);TP.el=el;TP.input=inp;draw();
  const r=box.getBoundingClientRect(),w=el.offsetWidth,ht=el.offsetHeight;
  el.style.left=Math.max(8,Math.min(r.left,innerWidth-w-8))+'px';
  el.style.top=(r.bottom+6+ht<innerHeight||r.top-6-ht<0?r.bottom+6:r.top-6-ht)+'px';
  for(const col of el.querySelectorAll('.col')){const b=col.querySelector('.on');if(b)col.scrollTop=b.offsetTop-col.offsetTop-col.clientHeight/2+17;}
  (el.querySelector('.on')||el.querySelector('button')).focus({preventScroll:true});
}
document.addEventListener('click',e=>{const t=e.target.closest?e.target.closest('.tbox'):null;
  if(t){if(TP.input===t.tpInput)tpClose();else tpOpen(t.tpInput);return;}
  if(TP.el&&!TP.el.contains(e.target))tpClose();});
document.addEventListener('keydown',e=>{
  if(e.key==='Escape'&&TP.el){const i=TP.input;tpClose();i.tpBox.focus();return;}
  if(e.key==='ArrowDown'&&e.target.tpInput){e.preventDefault();tpOpen(e.target.tpInput);}});
tpWire(document);
addEventListener('scroll',e=>{if(TP.el&&!TP.el.contains(e.target))tpClose();},true);
addEventListener('resize',tpClose);
$('mirror').onchange=async()=>{busy=Date.now();const r=await post('/api/mirror',{id:$('mirror').value});$('grmsg').textContent=r.ok?'':(r.message||'Not changed');};
function drawBars(members){
  const L=$('barlist');
  if(bars==='busy'){L.innerHTML='<div class="netbusy"><i class="spin"></i>Looking for bars\u2026</div>';return;}
  if(!Array.isArray(bars))return;
  const ids=new Set((members||[]).map(x=>x.id));
  L.innerHTML='<div class="nethead"><span>'+(bars.length?bars.length+(bars.length===1?' other bar':' other bars')+' found':'No other bars found. A bar on Panda State 0.7 or earlier is not listed: update it first.')+'</span><button id="barscan">Look again</button></div><div class="rows">'
    +bars.map(b=>'<div class="netrow barrow"><span class="nm"><b>'+esc(b.name)+'</b><span class="ds">'+esc(b.ip)+(b.version?' \u00b7 '+esc(b.version):'')+'</span></span>'+(ids.has(b.id)?'<span class="grtag">In the group</span>':!ids.size&&b.links?'<button class="join go" data-id="'+esc(b.id)+'">Join</button>':'<button class="add go" data-ip="'+esc(b.ip)+'">Add</button>')+'</div>').join('')+'</div>';
  $('barscan').onclick=()=>scanBars(true);
  L.querySelectorAll('.add').forEach(b=>b.onclick=()=>addBar(b.dataset.ip));
  /* This bar is linked with none and that one is: it is this one that joins, so it is this one's looks that go. */
  L.querySelectorAll('.join').forEach(b=>b.onclick=()=>{const x=bars.find(y=>y.id===b.dataset.id),g=x&&barGroups(bars).find(y=>y.ids.includes(x.id));if(!x)return;
    ask({title:'Link with '+(g?g.names:x.name)+'?',sub:'This bar takes their looks, and a change on any of them reaches them all.',ok:'Link',act:async()=>{busy=Date.now();const r=await post('/api/group',{join:x.ip});if(!r.ok)throw new Error(r.message||'Not linked');$('grmsg').textContent='Asking '+x.name+'\u2026';}});});
}
async function scanBars(again){
  bars='busy';drawBars();
  for(let i=0;i<12;i++){let r={};try{r=await fetch('/api/bars'+(again&&i===0?'?again=1':'')).then(x=>x.json());}catch(e){}
    if(r.bars){bars=r.bars;drawBars(last&&last.group?last.group.members:[]);return;}
    await new Promise(z=>setTimeout(z,700));}
  bars=[];drawBars(last&&last.group?last.group.members:[]);
}
async function addBar(ip){
  busy=Date.now();const r=await post('/api/group',{add:ip});$('grmsg').textContent=r.ok?'Asking '+ip+'\u2026':(r.message||'Not added');if(r.ok)$('graddr').value='';
}
$('barscan').onclick=()=>scanBars(true);
$('graddbtn').onclick=()=>{const a=$('graddr').value.trim();if(!a){$('grmsg').textContent='Type the other bar\u2019s address first';return;}addBar(a);};
$('grleave').onclick=()=>ask({title:'Unlink this bar?',sub:'It keeps the looks it has now. The other bars stay linked with each other.',ok:'Unlink',warn:true,act:async()=>{const r=await post('/api/group',{leave:true});if(!r.ok)throw new Error(r.message||'Not unlinked');}});
$('ctrlon').onchange=async()=>{busy=Date.now();const r=await post('/api/config',{controllers:$('ctrlon').checked});$('hamsg').textContent=r.ok?($('ctrlon').checked?'Other apps can set the state again.':'Other apps are turned away. The bar follows the printer.'):(r.message||'Not saved');};
$('haon').onchange=()=>{haOn=$('haon').checked;saveHa();};
$('hasave').onclick=saveHa;
/* How many LEDs, on every bar with a strip. A strip that is plugged in has no number of its own, so there the number is its length; the others come with one, and the owner's own is kept beside it (0: none). */
/* The most the chip has memory for, and how often the strip is redrawn (the firmware's frameGap): said once it is under the usual 40 times a second by enough to see, and only of a strip long enough to be the reason (segments with effects of their own take time too). */
const ledMax=()=>last&&last.strip&&last.strip.max||8000;
const ledPace=(n,s)=>{const f=Math.round(1000/(s.strip&&s.strip.every||25));return f<30&&n>=500?' Like this it redraws about '+f+(f===1?' time':' times')+' a second.':'';};
let ledOwn=0,ledPlug=false,ledK2=false,ledTm=0,ledOut=0,ledAt=0;
function paintLeds(s){
  const g=s.strip||{lit:0,own:0},k2=s.board==='creator',c=s.config;ledOwn=g.own;ledPlug=s.board==='status'||s.board==='lux'||s.board==='custom';
  $('ledrow').hidden=!g.own;$('k2row').hidden=!k2;
  const none=k2&&c.stripLength===25,mine=!!c.ledOverride&&(none||g.lit!==g.own);ledK2=none;
  if(!g.own||ledTm||ledOut||Date.now()-ledAt<700)return;   // a number being set here is not written over by the one before it
  if(document.activeElement!==$('ledn'))$('ledn').value=g.lit;
  const own=s.board==='custom'&&s.own&&STRIPS[s.own.strip];$('ledb').textContent=own&&own.chips?'Number of sections':'Number of LEDs';
  $('ledds').textContent=(own?(own.chips||'However many your strip has.'):ledPlug?(s.board==='status'?'5V strips only. Past about 1.5A, a strip needs its own power.':'However many your strip has. A long one needs its own power.'):none?(mine?'Your own number.':'Choose your printer above, or set your own number.'):mine?'Your own number. This bar comes with '+g.own+'.'+(g.lit>g.own?' Extra LEDs may need their own power.':''):'This bar comes with '+g.own+'. Set your own number if yours has more or fewer.')+ledPace(g.lit,s);
  $('ledds').hidden=!(mine||ledPlug&&!k2||ledPace(g.lit,s));   // as it came, the number says it
  if(k2){$('k2ds').hidden=!s.k2Found;$('k2ds').textContent=s.k2Found?'Worked out from your printer. Change it if it is wrong.':'Sets how many LEDs the bar lights.';
    if(document.activeElement!==$('k2sel'))$('k2sel').value=mine?'own':none?'':String([24,29,34].reduce((a,b)=>Math.abs(b-c.stripLength)<Math.abs(a-c.stripLength)?b:a));}
}
/* Segments: the strip in stretches, one after another, each with something of its own to show: the bar, an effect or a music style. */
const SEGSHOW={bar:'The whole bar',more:'The bar, carried on',state:'The state\u2019s colour',off:'Dark'},SEGMAX=8,MSTYLES=['meter','pulse','wave','centre','flow','ripple','sparkle','glow'];
/* Which colours an effect uses, so only those are asked for: none, or the first alone; the rest use both. */
const FXNOCOL=['rainbow','fire','christmas','halloween','newyear'],FXONECOL=['solid','breathe','flash','chase','fill','marquee','sparkle','rain','strobe'],FXSTILL=['solid','gradient','fill'];
const segNew=g=>({leds:1,show:'bar',reversed:false,effect:'rainbow',colour:'#3BA3FF',colour2:'',speed:50,style:'meter',...g});
let SEGS=[],segN=0,segAt=0,segTm=0,segChips=false,lastHex='';
/* What is sent, and what the bar's own list is held against: only what counts for what is shown. */
const segOut=L=>L.map((g,k)=>({...(k<L.length-1?{leds:g.leds}:{}),show:g.show,reversed:g.reversed,...(g.show==='effect'?{effect:g.effect,colour:g.colour,...(g.colour2&&!FXNOCOL.includes(g.effect)&&!FXONECOL.includes(g.effect)?{colour2:g.colour2}:{}),speed:g.speed}:g.show==='music'?{style:g.style}:{})}));
const segIn=L=>L.map(g=>segNew({...g,leds:g.leds||1,show:SEGSHOW[g.show]||g.show==='effect'||g.show==='music'?g.show:'bar',colour:(g.colour||'#3BA3FF').toUpperCase(),colour2:(g.colour2||'').toUpperCase()}));
function segSizes(){let at=0;return SEGS.map((g,k)=>{const z=k===SEGS.length-1?segN-at:Math.min(g.leds,segN-at),r={from:at,n:z};at+=z;return r;});}
const segSecond=g=>g.colour2||'#'+partner(hex3(g.colour)).map(v=>Math.round(v).toString(16).padStart(2,'0')).join('').toUpperCase();
function paintSegs(s){
  const n=s.strip&&s.strip.own?s.strip.lit:0;$('segbox').hidden=!n;if(!n)return;
  const own=s.board==='custom'&&s.own&&STRIPS[s.own.strip],chips=!!(own&&own.chips),at=document.activeElement,here=$('seglist').contains(at);
  /* Not over a change on its way, a number being typed, a slider being moved, an open list or an open colour picker. */
  if(segTm||Date.now()-segAt<1500||DD.el||document.querySelector('.cpk:not([hidden])')||here&&at.tagName==='INPUT')return;
  const next=segIn(s.config.segments||[]);if(n===segN&&chips===segChips&&JSON.stringify(segOut(next))===JSON.stringify(segOut(SEGS))&&$('segaddb').textContent)return;
  const row=here&&at.closest('.segr'),key=row&&[row.dataset.k,[...row.querySelectorAll('button,select')].indexOf(at)];
  segN=n;segChips=chips;SEGS=next;segDraw();
  if(key){const r=$('seglist').children[key[0]],c=r&&r.querySelectorAll('button,select')[key[1]];if(c)c.focus({preventScroll:true});}
}
const segOpt=(v,t,cur)=>'<option value="'+v+'"'+(v===cur?' selected':'')+'>'+t+'</option>';
function segList(g,k){const cur=g.show==='effect'?'fx:'+g.effect:g.show==='music'?'mu:'+g.style:g.show,led=SEGS.slice(0,k).some(x=>x.show==='bar'||x.show==='more'),sound=!$('fold-music').hidden;
  return '<optgroup label="The bar">'+Object.entries(SEGSHOW).filter(([v])=>v!=='more'||led||g.show==='more').map(([v,t])=>segOpt(v,t,cur)).join('')+'</optgroup>'
    +(sound||g.show==='music'?'<optgroup label="Music">'+MSTYLES.map(m=>segOpt('mu:'+m,'Music: '+cap(m),cur)).join('')+'</optgroup>':'')
    +'<optgroup label="Effects">'+((last&&last.effects)||[g.effect]).map(e=>segOpt('fx:'+e,fxName(e,''),cur)).join('')+'</optgroup>';}
const segSwatch=(c,l,w)=>'<label class="mcf"><input type="color" data-c="'+w+'" value="'+c.toLowerCase()+'" aria-label="'+l+'"><i style="background:'+c+'"></i><span class="hx">'+l+'</span></label>';
function segMore(g,k){
  if(g.show==='music')return '<div class="sego"><span class="segs">Its colours, speed and sensitivity are the ones under Music.</span></div>';
  if(g.show!=='effect')return '';
  const none=FXNOCOL.includes(g.effect),one=FXONECOL.includes(g.effect),still=FXSTILL.includes(g.effect);if(none&&still)return '';
  return '<div class="sego">'+(none?'':segSwatch(g.colour,'Colour',1)+(one?'':segSwatch(segSecond(g),'Second colour',2)))
    +(still?'':'<label class="segsp"><span>Speed</span><input type="range" min="1" max="100" value="'+g.speed+'" aria-label="Speed of segment '+(k+1)+'"><b>'+g.speed+'</b></label>')+'</div>';}
const segWhat=k=>{const g=SEGS[k]||{};if(g.show==='music')return 'Music, '+g.style+': '+(MUINFO[g.style]||'');
  return g.show==='effect'?cap(fxName(g.effect,''))+': '+lowFirst(FXINFO[g.effect]||''):({bar:'The full picture of the bar, on this part.',more:'The bar goes on here from where the part before left it, so it can go round a corner.',state:'A steady light in the colour of what is showing.',off:'No light on this part.'})[g.show]||'';};
function segDraw(){
  const end=SEGS.length-1;tipShut();
  $('seglist').innerHTML=SEGS.map((g,k)=>'<div class="srow2 segr" data-k="'+k+'"><span class="segn" aria-hidden="true">'+(k+1)+'</span><span class="nm"><b><span class="segb"></span></b></span>'
    +(k<end?'<span class="ledstep" role="group" aria-label="Length of segment '+(k+1)+'"><button type="button" data-d="-1" aria-label="One shorter">\u2212</button><input type="text" inputmode="numeric" maxlength="5" autocomplete="off" aria-label="Length of segment '+(k+1)+'"><button type="button" data-d="1" aria-label="One longer">+</button></span>':'<span class="segrest">All the rest</span>')
    +'<select aria-label="What segment '+(k+1)+' shows">'+segList(g,k)+'</select>'
    +'<span class="segt">'+(g.show==='state'||g.show==='off'?'':'<button type="button" class="segv" aria-pressed="'+g.reversed+'" aria-label="Run segment '+(k+1)+' the other way" title="Run the other way"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 8.5h14M14.5 5 18 8.5 14.5 12M20 15.5H6M9.5 12 6 15.5 9.5 19"/></svg></button>')+'</span>'
    +'<button type="button" class="segx" aria-label="Remove segment '+(k+1)+'" title="Remove"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M7 7l10 10M17 7 7 17"/></svg></button>'+segMore(g,k)+'</div>').join('');
  $('segaddb').textContent=SEGS.length?SEGS.length+(SEGS.length===1?' segment':' segments'):'The whole strip is one bar';
  $('segaddds').textContent=SEGS.length>=SEGMAX?'That is as many as there can be.':SEGS.length?'Drag the lines above to move where they meet. A new one takes half of the last.':'Split it to give each part something of its own, or to show the bar twice.';
  $('segadd').textContent=SEGS.length?'Add one':'Split the strip';$('segadd').disabled=SEGS.length>=SEGMAX;
  segText();
  for(const r of $('seglist').children){const k=+r.dataset.k,i=r.querySelector('.ledstep input');
    infoAdd(r.querySelector('.nm b'),()=>segWhat(k));
    if(i){i.onchange=()=>segLen(k,parseInt(i.value,10)||segSizes()[k].n);i.onkeydown=e=>{const d={ArrowUp:1,ArrowDown:-1}[e.key];if(d){e.preventDefault();segLen(k,segSizes()[k].n+d,400);}};}
    for(const b of r.querySelectorAll('[data-d]'))b.onclick=()=>segLen(k,segSizes()[k].n+ +b.dataset.d,400);
    r.querySelector('select').onchange=e=>{const [a,b]=e.target.value.split(':'),g=SEGS[k];if(a==='fx'){g.show='effect';g.effect=b;}else if(a==='mu'){g.show='music';g.style=b;}else g.show=a;
      segDraw();$('seglist').children[k].querySelector('select').focus({preventScroll:true});segSave();};
    for(const c of r.querySelectorAll('input[type=color]'))c.oninput=c.onchange=e=>{SEGS[k][c.dataset.c==='2'?'colour2':'colour']=c.value.toUpperCase();c.parentElement.querySelector('i').style.background=c.value;
      const two=r.querySelector('[data-c="2"]');if(two&&!SEGS[k].colour2){two.value=segSecond(SEGS[k]).toLowerCase();two.parentElement.querySelector('i').style.background=two.value;}segSave(e.type==='input'?250:0);};
    const v=r.querySelector('.segv');if(v)v.onclick=()=>{const g=SEGS[k];g.reversed=!g.reversed;v.setAttribute('aria-pressed',g.reversed);segSave();};
    const sp=r.querySelector('.segsp input');if(sp)sp.oninput=sp.onchange=e=>{SEGS[k].speed=+sp.value;sp.nextElementSibling.textContent=sp.value;segSave(e.type==='input'?250:0);};
    r.querySelector('.segx').onclick=()=>{const z=segSizes(),to=SEGS[k?k-1:1];if(to&&k<SEGS.length-1)to.leds=Math.max(1,z[k?k-1:1].n+z[k].n);SEGS.splice(k,1);if(SEGS.length<2)SEGS=[];segDraw();$('segadd').focus();segSave();};}
}
/* The words and the picture for the lengths as they are, without making the rows afresh: so both follow while a length is being changed. */
function segText(){const w=segChips?['Section ','Sections ']:['LED ','LEDs '],size=segSizes(),cells=Math.min(48,segN);
  size.forEach((z,k)=>{const r=$('seglist').children[k],i=r.querySelector('.ledstep input');r.querySelector('.segb').textContent=!z.n?'No LEDs left':z.n===1?w[0]+(z.from+1):w[1]+(z.from+1)+' to '+(z.from+z.n);if(i)i.value=z.n;});
  const M=$('segmap');M.hidden=!SEGS.length;while(M.children.length>size.length)M.lastChild.remove();while(M.children.length<size.length)M.insertAdjacentHTML('beforeend','<span><span></span><b></b></span>');
  size.forEach((z,k)=>{const box=M.children[k],row=box.firstChild,n=z.n?Math.max(1,Math.round(cells*z.n/segN)):0;box.style.flexGrow=Math.max(z.n,segN/24);box.lastChild.textContent=k+1;while(row.children.length>n)row.lastChild.remove();while(row.children.length<n)row.appendChild(document.createElement('i'));});
  if(lastHex)SEGMAP(lastHex);}
/* One stretch longer or shorter: the last gives or takes, and keeps one LED. */
function segLen(k,n,wait){const z=segSizes();if(!z[k].n){segText();return;}SEGS[k].leds=Math.max(1,Math.min(Math.max(z[k].n,z[k].n+z[z.length-1].n-1),n));segText();segSave(wait);}
function segSave(wait){clearTimeout(segTm);segTm=setTimeout(async()=>{segTm=0;segAt=Date.now();busy=Date.now();const r=await post('/api/config',{segments:segOut(SEGS)});segAt=r.ok?Date.now():0;$('segmsg').textContent=r.ok?'Saved':(r.message||'Not saved');},wait||1);}
$('segadd').onclick=()=>{const z=segSizes(),n=SEGS.length?z[z.length-1].n:segN;if(n<2){$('segmsg').textContent='The last segment is too short to split.';return;}
  if(!SEGS.length)SEGS=[segNew()];SEGS[SEGS.length-1].leds=Math.ceil(n/2);SEGS.push(segNew());segDraw();segSave();};
/* The gap between two segments can be dragged: one grows and the other gives. The buttons in the rows do the same by keyboard. */
{const M=$('segmap');let pull=-1;const near=e=>{const b=[...M.children];let k=-1,d=e.pointerType==='mouse'?9:22;b.slice(0,-1).forEach((x,i)=>{const at=(x.getBoundingClientRect().right+b[i+1].getBoundingClientRect().left)/2,far=Math.abs(e.clientX-at);if(far<d){d=far;k=i;}});return k;};
M.addEventListener('pointerdown',e=>{pull=near(e);if(pull<0)return;e.preventDefault();M.classList.add('pull');try{M.setPointerCapture(e.pointerId);}catch(x){}});
M.addEventListener('pointermove',e=>{if(pull<0){M.style.cursor=near(e)<0?'':'ew-resize';return;}
  const z=segSizes(),k=pull,sum=z[k].n+z[k+1].n;if(sum<2)return;const l=M.children[k].getBoundingClientRect().left,r=M.children[k+1].getBoundingClientRect().right,n=Math.max(1,Math.min(sum-1,Math.round((e.clientX-l)/(r-l)*sum)));
  if(n===z[k].n)return;SEGS[k].leds=n;if(k+1<SEGS.length-1)SEGS[k+1].leds=sum-n;segText();segSave(400);});
const drop=()=>{if(pull<0)return;pull=-1;M.classList.remove('pull');if(segTm)segSave();};M.addEventListener('pointerup',drop);M.addEventListener('pointercancel',drop);}
/* The colours of the picture: after the bar's own 25, the bar sends 25 places along each segment. */
const segLive=()=>SEGS.length&&$('fold-led').open&&(!phone.matches||$('fold-led').classList.contains('shown'));
function SEGMAP(hex){lastHex=hex;if(!segLive())return;
  SEGS.forEach((g,k)=>{const box=$('segmap').children[k],from=150*(k+1);if(!box)return;const cs=box.firstChild.children;
    for(let c=0;c<cs.length;c++){const x=hex.substr(from+Math.floor((c+.5)*25/cs.length)*6,6);cs[c].style.backgroundColor=x.length<6||x==='000000'?'':'#'+x;}});
}
async function saveLeds(change,n){clearTimeout(ledTm);ledTm=0;ledOut++;busy=Date.now();const r=await post('/api/config',change);ledOut--;ledAt=r.ok?Date.now():0;$('ledmsg').textContent=r.ok?'Saved: '+n+($('ledb').textContent==='Number of sections'?n===1?' section':' sections':n===1?' LED':' LEDs'):(r.message||'Not saved');if(r.ok&&last&&last.board==='custom')$('ownleds').value=n;}
/* Typed, it is saved at once; stepped, once the steps stop for a moment, so a held key or quick clicks send one change and not one each. */
function setLeds(n,wait){n=Math.max(1,Math.min(ledMax(),n));$('ledn').value=n;const change=ledPlug?{stripLength:n,ledOverride:0}:{ledOverride:n===ledOwn&&!ledK2?0:n};
  clearTimeout(ledTm);if(wait)ledTm=setTimeout(()=>saveLeds(change,n),wait);else saveLeds(change,n);}
const ledStep=d=>setLeds((parseInt($('ledn').value,10)||(last&&last.strip?last.strip.lit:ledOwn))+d,400);
$('ledless').onclick=()=>ledStep(-1);$('ledmore').onclick=()=>ledStep(1);
$('ledn').onchange=()=>{const n=parseInt($('ledn').value,10);if(n>0)setLeds(n);else if(last&&last.strip)$('ledn').value=last.strip.lit;};
$('ledn').onkeydown=e=>{const d={ArrowUp:1,ArrowDown:-1}[e.key];if(d){e.preventDefault();ledStep(d);}};
$('k2sel').onchange=()=>{const n=+$('k2sel').value;if(n)saveLeds({stripLength:n,ledOverride:0},n);};
$('split').onchange=()=>{busy=Date.now();post('/api/config',{split:$('split').checked});};
$('pair').onclick=async()=>{const k=$('prtype').value==='klipper';const r=await post('/api/printer',k?{type:'klipper',host:$('klhost').value,port:+($('klport').value||7125),key:$('klkey').value}:{ip:$('prip').value,serial:$('prsn').value,code:$('prcode').value});if(r.ok)$('klkey').value='';$('prmsg').textContent=r.message||(r.ok?'Saved':'Not saved');if(r.ok)$('prcode').value='';};
$('unpair').onclick=()=>ask({title:'Unpair from the printer?',sub:'The bar stops following the printer until you pair it again here.',ok:'Unpair',warn:true,
  act:async()=>{const r=await post('/api/printer',{forget:true});if(!r.ok)throw new Error(r.message||'It did not unpair');$('prmsg').textContent=r.message||'';$('prip').value='';$('prsn').value='';$('klhost').value='';}});
$('prfollow').onchange=()=>post('/api/config',{followPrinter:$('prfollow').checked}).then(r=>{$('prmsg').textContent=r.ok?'Saved':(r.message||'Not saved');});
$('pauseerr').onchange=()=>post('/api/config',{pauseError:$('pauseerr').checked}).then(r=>{$('prmsg').textContent=r.ok?'Saved':(r.message||'Not saved');});
$('doorend').onchange=()=>post('/api/config',{doorEndsFinish:$('doorend').checked}).then(r=>{$('prmsg').textContent=r.ok?'Saved':(r.message||'Not saved');});
/* Kept as each is changed, as in the other settings rows. */
$('coolon').onchange=async()=>{busy=Date.now();$('coolrows').classList.toggle('off',!$('coolon').checked);const r=await post('/api/config',{states:{cooling:{on:$('coolon').checked}}});$('prmsg').textContent=r.ok?'Saved':(r.message||'Not saved');};
$('cmin').onchange=$('cbed').onchange=async()=>{const r=await post('/api/config',{cool:{minutes:+$('cmin').value,target:+$('cbed').value}});$('prmsg').textContent=r.ok?'Saved':(r.message||'Not saved');};
$('order').onchange=()=>{busy=Date.now();post('/api/config',{order:$('order').value});};
$('rev').onchange=()=>post('/api/config',{reversed:$('rev').checked});
$('glow').onchange=()=>{GLOW=$('glow').checked;document.querySelectorAll('#rows .sw.live').forEach(sw=>{if(sw.repaint)sw.repaint();});post('/api/config',{glow:$('glow').checked});};
function briPaint(){const v=+$('bri').value;$('briv').textContent=v+'%';$('brirow').style.setProperty('--v',v/100);}
$('bri').oninput=()=>{busy=Date.now();briPaint();};
/* By finger the row works itself (the field under it is out of the way then, see #bri): an iPhone moves a slider only by its knob, and this one has none to take hold of. Up or down still scrolls the page. */
{const row=$('brirow'),i=$('bri');let from=null,on=false;const to=e=>{const r=row.getBoundingClientRect();i.value=Math.round(Math.max(0,Math.min(1,(e.clientX-r.left)/r.width))*100);i.oninput();};
row.addEventListener('pointerdown',e=>{if(e.button||e.target===i)return;from={x:e.clientX,y:e.clientY};on=false;});
row.addEventListener('pointermove',e=>{if(!from)return;if(!e.buttons){from=null;return;}const x=Math.abs(e.clientX-from.x),y=Math.abs(e.clientY-from.y);if(!on&&x>5&&x>y){on=true;try{row.setPointerCapture(e.pointerId);}catch(x){}}if(on)to(e);});
row.addEventListener('pointerup',e=>{if(!from)return;if(on||Math.abs(e.clientY-from.y)<6){to(e);i.onchange();}from=null;});
row.addEventListener('pointercancel',()=>{if(on)i.onchange();from=null;});}
$('bri').onchange=()=>{busy=Date.now();post('/api/config',{brightness:+$('bri').value});};
/* A name the last scan did not see is asked about once before it is used: it may be a hidden network, or a name typed into the wrong box. */
let wifiWarned='';
$('wifi').onclick=async()=>{const v=$('ssid').value;
  if(Array.isArray(nets)&&v&&!nets.some(n=>n.ssid===v)&&wifiWarned!==v){wifiWarned=v;const like=nets.find(n=>n.ssid.toLowerCase()===v.toLowerCase());
    $('wifimsg').textContent='The bar can\u2019t see a network called "'+v+'".'+(like?' Did you mean "'+like.ssid+'"?':' Network names must match exactly.')+' Press Save and join again to use it anyway.';return;}
  wifiWarned='';const r=await post('/api/wifi',{ssid:v,password:$('pass').value});$('wifimsg').textContent=r.message||(r.ok?'Saved':'Not saved');if(r.ok)tryAt=Date.now();};
$('report').onclick=()=>{location.href='/api/log';$('fwmsg').innerHTML='Saved as panda-state-report.txt. It holds no passwords, codes or serial numbers. To report a problem, attach it to a <a href="https://github.com/ImSammyTTV/Panda-State/issues/new" target="_blank" rel="noopener">new issue on GitHub</a>.';};
/* The kinds of strip an own board may have, by the name on the box (the firmware's STRIPS). The voltage is for the wiring, not
   the firmware. chips: one chip lights a whole section of the strip at once, so it is the sections that are counted. */
const HV=v=>'Needs its own supply, '+(v==='12V'?'12V':'of the voltage printed on the strip (12V or 24V)')+'. On a bare board, join only the grounds: more than 5V kills it. A controller made for '+v+' handles this itself.';
const STRIPS={ws2812:{n:'WS2812, WS2813 or SK6812 (5V)',tip:'The usual kind. A long one needs its own 5V supply, with the grounds joined.'},
  ws2815:{n:'WS2815 (12V)',hv:1,tip:HV('12V')},
  ws2811:{n:'WS2811 (12V or 24V)',hv:1,tip:HV('12V or 24V')+' For a 5V one, choose WS2812.',chips:'Count the sections between the cut marks, not the LEDs. A 12V strip usually has 3 LEDs in each, a 24V one 6.'},
  cob:{n:'COB or FCOB, RGB (12V or 24V)',hv:1,tip:HV('12V or 24V')+' For a 5V one, choose WS2812.',chips:'Count the sections between the cut marks, not the LEDs: each has dozens.'},
  sk6812w:{n:'SK6812 RGBW (5V)',white:1,tip:'Has white LEDs too. A long one needs its own 5V supply, with the grounds joined.'},
  ws2814:{n:'WS2814 or COB, RGBW (12V or 24V)',white:1,hv:1,tip:HV('12V or 24V')+' Colours wrong? Try the other WS2814.',chips:'Count the sections between the cut marks, not the LEDs. A 12V strip usually has 3 LEDs in each, a 24V one 6.'},
  ws2814l:{n:'WS2814 RGBW, white last (12V or 24V)',white:1,hv:1,tip:HV('12V or 24V')+' Colours wrong? Try the other WS2814.',chips:'Count the sections between the cut marks, not the LEDs. A 12V strip usually has 3 LEDs in each, a 24V one 6.'}};
const STRIP_OPTS=Object.entries(STRIPS).map(([k,x])=>'<option value="'+k+'">'+x.n+'</option>').join('');$('ownstrip').innerHTML=STRIP_OPTS;
/* The pins a strip may be on, by chip (the firmware's ownPinOk). BIQU's boards all have an ESP32-C3, so a bar with another chip can only be an own board. */
const PINS={'ESP32-C3':[0,1,2,3,4,5,6,7,8,10,20,21],ESP32:[1,2,3,4,5,12,13,14,15,16,17,18,19,21,22,23,25,26,27,32,33]};
const chipOf=s=>s&&s.chip||'ESP32-C3',onlyOwn=s=>chipOf(s)!=='ESP32-C3';
function chipFill(s){if($('ownpin').options.length)return;const o=(PINS[chipOf(s)]||PINS.ESP32).filter(p=>!(s.noPins||[]).includes(p)).map(p=>'<option value="'+p+'">GPIO '+p+'</option>').join('');$('ownpin').innerHTML=o;$('ownpower').innerHTML='<option value="-1">None</option>'+o;
  for(const e of [...$('boardsel').options]){if(e.value==='custom')e.textContent='My own board ('+chipOf(s)+')';else if(e.value&&onlyOwn(s))e.remove();}}
/* Your own board: its pin, its kind of strip and how many LEDs, the same three under Firmware and in the first set-up (p: the ids' start). */
function ownTips(p){const x=STRIPS[$(p+'strip').value]||STRIPS.ws2812;$(p+'tip').textContent=x.tip;$(p+'ledb').textContent=x.chips?'Number of sections':'Number of LEDs';$(p+'ledds').textContent=x.chips||'You can change the number later under LED options.';}
function ownPut(p,s){const o=s.own||{pin:onlyOwn(s)&&!s.noPins?16:2};$(p+'pin').value=o.pin;$(p+'power').value=o.power>=0?o.power:-1;$(p+'strip').value=STRIPS[o.strip]?o.strip:o.rgbw?'sk6812w':'ws2812';$(p+'leds').value=s.board==='custom'&&s.strip?s.strip.lit:30;ownTips(p);}
function ownFill(s){ownPut('own',s);$('ownrows').hidden=$('boardsel').value!=='custom';}
function ownRead(p){const n=$(p+'leds').value.trim(),w={pin:+$(p+'pin').value,strip:$(p+'strip').value,power:+$(p+'power').value,leds:/^\d+$/.test(n)?+n:0};const most=STRIPS[w.strip].white?6138:8186;if(w.leds<1)w.bad='Type how many '+(STRIPS[w.strip].chips?'sections':'LEDs')+' the strip has.';else if(w.leds>most)w.bad='That is more than the chip has memory for: '+most+' at most.';else if(w.power===w.pin){w.bad='The power pin and the data pin can\u2019t be the same one.';w.at='power';}return w;}
const ownBody=w=>({board:'custom',pin:w.pin,power:w.power,strip:w.strip,leds:w.leds}),ownSame=(s,w)=>s.board==='custom'&&!!s.own&&s.own.pin===w.pin&&(s.own.power>=0?s.own.power:-1)===w.power&&s.own.strip===w.strip&&s.strip.lit===w.leds;
$('ownstrip').onchange=()=>ownTips('own');
$('boardsel').onchange=()=>{$('ownrows').hidden=$('boardsel').value!=='custom';};
for(const b of $('ownledrow').querySelectorAll('[data-step]'))b.onclick=()=>{$('ownleds').value=Math.max(1,Math.min(9999,(parseInt($('ownleds').value,10)||0)+ +b.dataset.step));};
$('boardsave').onclick=()=>{const v=$('boardsel').value;if(!v)return;const name=$('boardsel').selectedOptions[0].textContent;
  const WHAT={p2:'a strip of 25 LEDs, and the microphone for Music mode.',status:'a strip of 25 LEDs, and the microphone for Music mode.',lux:'a strip of 16 LEDs, and no microphone, so no Music mode.',rgb:'no LED strip: two 24 V RGB light outputs instead, and no microphone. On any other board this drives pins that are something else.',
    popstatus:'a strip of 27 LEDs, and the microphone for Music mode.',aura:'60 LEDs along the gantry and 9 more, and no microphone, so no Music mode.',auramini:'42 LEDs along the gantry and 9 more, and no microphone, so no Music mode.',creator:'a strip of 24, 29 or 34 LEDs, whichever K2 it fits, and the microphone for Music mode.'};
  const was=last&&last.board?(($('boardsel').querySelector('option[value="'+last.board+'"]')||{}).textContent||''):'',cur=!was?'':last.board==='custom'?'This bar is set as your own board. ':'This bar is set as a '+was+'. ';
  if(v==='custom'){const w=ownRead('own');if(w.bad){$('boardmsg').textContent=w.bad;$('own'+(w.at||'leds')).focus();return;}
    if(last&&ownSame(last,w)){$('boardmsg').textContent='It is set like that already.';return;}
    ask({title:'Restart as your own board?',sub:cur+'It then drives a '+STRIPS[w.strip].n+' strip on GPIO '+w.pin+(w.power<0?'':' and keeps GPIO '+w.power+' switched on')+'. Check the pin'+(w.power<0?' first: if something else is wired to it, that gets the signal instead.':'s first: anything else wired to them gets the signal instead.')+(STRIPS[w.strip].hv?' On a bare board, check too that the strip\u2019s supply does not reach it.':''),ok:'Set and restart',warn:true,
      act:async()=>{const r=await post('/api/board',ownBody(w));if(!r.ok)throw new Error(r.message||'Not saved');$('boardmsg').textContent=r.message||'';boardShown=null;}});return;}
  if(last&&v===last.board){$('boardmsg').textContent='This bar is already set as a '+name+'.';return;}
  ask({title:'Restart as a '+name+'?',sub:cur+'As a '+name+' it drives '+WHAT[v]+' Change it only if the lights do not work as they are: on the wrong board they stay dark or misbehave until you set it back here.',ok:'Set and restart',warn:true,
    act:async()=>{const r=await post('/api/board',{board:v});if(!r.ok)throw new Error(r.message||'Not saved');$('boardmsg').textContent=r.message||'';boardShown=null;}});};
$('reboot').onclick=async()=>{const r=await post('/api/reboot');$('fwmsg').textContent=r.message||'';};
$('newsave').onclick=()=>{location.href='/api/otherslot.bin';};
$('newtell').onclick=()=>{const o=newBoard||{},v=o.project+(o.version?' '+o.version:'');
  window.open('https://github.com/ImSammyTTV/Panda-State/issues/new?title='+encodeURIComponent('New board: '+v)+'&body='+encodeURIComponent('Stock firmware: '+v+'\nWhat the board is called and where it came from: \n\nI have a copy of its stock firmware. Please reply with how to send it (do not attach it here).'),'_blank','noopener');};
$('newback').onclick=()=>$('other').click();
$('other').onclick=()=>{const stock=last&&!last.otherSlot.ours,plain=last&&plainName(last.otherSlot);
  const act=async()=>{const r=await post('/api/slot');if(!r.ok)throw new Error(r.message||'The bar did not switch');$('fwmsg').textContent=r.message||'';};
  ask(plain?{title:'Switch to the old firmware?',sub:'The bar restarts into the firmware it had before Panda State, which is still kept on it. Panda State stays on the bar too, with all your settings. To come back, install the Panda State file from that firmware\'s own update page.',ok:'Switch',act}
    :stock?{title:'Switch to the stock firmware?',sub:'The bar restarts into the original firmware it came with, which is still kept on it. Panda State stays on the bar too, with all your settings. To come back, open the stock firmware\'s page and install the Panda State file for your board through its firmware update.',ok:'Switch',act}
    :{title:'Go back to the previous version?',sub:'The bar restarts into the Panda State version it ran before this one, which is still kept on it. You can switch again here the same way.',ok:'Go back',act});};
/* While a file goes out the page asks the bar nothing: it cannot answer until it has the whole file, and every question waiting takes room from the upload. */
let sending=false;
function sendFirmware(file,anyBoard){
  sending=true;const over=()=>{sending=false;};
  const form=new FormData(); form.append('firmware',file,file.name);
  const xhr=new XMLHttpRequest(); xhr.open('POST',anyBoard?'/update?anyboard=1':'/update');
  xhr.upload.onprogress=(e)=>{$('fwmsg').textContent='Sending '+Math.round(e.loaded*100/e.total)+'%';};
  xhr.onload=()=>{over();let r={};try{r=JSON.parse(xhr.responseText);}catch(e){} const msg=r.message||(xhr.status===200?'Installed':'The bar refused the file'); $('fwmsg').textContent=msg;
    /* An earlier version's file, made for one board, is turned away where that is not this bar's; it can still be installed on purpose, after a warning. */
    if(!anyBoard&&/^That file is Panda State for another board/.test(msg)) ask({title:'Install it anyway?',sub:msg.replace(' Nothing was written.','')+' Only do this if that is what this bar really is (if so, set the board below to match as well). A file for the wrong board can leave the lights dark or misbehaving until another is installed.',ok:'Install anyway',warn:true,act:async()=>{sendFirmware(file,true);}});};
  xhr.timeout=180000;xhr.onerror=xhr.ontimeout=()=>{over();$('fwmsg').textContent='The upload did not finish. The bar keeps the version it has; you can try again in a minute.';};
  xhr.send(form);
}
/* Install file is the plain button of the rows below until there is a file to install, then the white one. */
/* Why a paired printer may not be reachable: said once, where the owner looks. */
function reachHint(p){
  if(!p.paired||p.connected||!/not reachable/i.test(p.error||''))return '';
  return 'The bar cannot get through to '+esc(p.ip)+'. Check the printer is switched on and that the address is still its own'+(p.type==='klipper'?'':' (shown on the printer under Settings, then LAN Only or Network)')+'. If it is, the bar and the printer may be kept apart by the router: a <b>guest network</b>, or a setting often called <b>client isolation</b> or <b>AP isolation</b>, stops devices on Wi-Fi from seeing each other. Put both on your main network, or turn that setting off.';
}
function showBin(){const f=$('bin').files[0];$('up').classList.toggle('go',!!f);$('binname').textContent=f?f.name:'Choose a .bin file';$('binsize').textContent=f?Math.round(f.size/1024)+' KB':'or drop it here';}
$('bin').onchange=showBin;
{const z=$('bin').parentNode;['dragenter','dragover'].forEach(e=>z.addEventListener(e,()=>z.classList.add('over')));['dragleave','drop'].forEach(e=>z.addEventListener(e,()=>z.classList.remove('over')));z.addEventListener('drop',()=>setTimeout(showBin,0));}
$('up').onclick=()=>{
  const file=$('bin').files[0]; if(!file){$('fwmsg').textContent='Choose a .bin file first';return;}
  sendFirmware(file,false);
};

/* How long the bar has been running since it last started, in the largest two units that matter. */
function upFor(u){u=u||0;const d=Math.floor(u/86400),h=Math.floor(u/3600)%24,m=Math.floor(u/60)%60;return d?d+' d '+h+' h':h?h+' h '+m+' min':m?m+' min':'under a minute';}
let loadedVersion='';
/* The status, once a second: a new request only once the last has answered, so a slow moment on the bar never has
   several of them queued up at once, each holding memory there. One that gets no answer is given up after 8 s. A tab
   nobody is looking at asks every 15 s, and catches up the moment it is shown again. */
let tickBusy=false,tickAt=0;
async function tick(){if(tickBusy||sending)return;tickBusy=true;tickAt=Date.now();try{await tickOnce();}finally{tickBusy=false;}}
async function tickOnce(){
  let s; try{const c=new AbortController(),t=setTimeout(()=>c.abort(),8000);try{s=await fetch('/api/status',{signal:c.signal}).then(r=>{if(!r.ok)throw r.status;return r.json();});}finally{clearTimeout(t);}}catch(e){$('net').textContent='not answering';$('dot').dataset.s='bad';return;}
  if(CP.on())busy=Date.now();   // a colour is being picked: nothing below puts the old one back meanwhile
  /* A page left open across an update would go on running the old script against the new firmware: reload when the version changes. */
  if((loadedVersion&&s.version!==loadedVersion)||(built&&s.board!==builtBoard)){location.reload();return;}   // another version, or it is another board now: much of the page depends on which
  loadedVersion=s.version;
  if(!built) build(s);
  /* Capitalised for show only: other programs recognise the firmware by its lower-case name in /api/status. */
  $('fw').textContent=s.version;
  /* The board's own name sits with the address: the heading is the firmware's name, the same on every board. */
  $('capboard').textContent=s.barName||s.boardName||'Board not yet known';
  {const t=s.barName?s.barName+' \u00b7 Panda State':'Panda State';if(document.title!==t)document.title=t;}
  $('sl-name').textContent=s.barName||'';$('namesum').textContent=s.barName?s.barName:'Goes by '+(s.hostname||'its network name');
  {const w=s.weakPower;$('weakpow').hidden=!w;if(w)$('weaktext').textContent='The power dipped and restarted the bar several times, so its lights are held to '+w.dimmedTo+'% of their brightness. Try another supply or cable, and give a long strip its own power. Then go back to full brightness.';}
  {const c=s.nameClash;$('clashrow').hidden=!c;if(c){$('clashds').textContent=(c.with||'Another bar')+' is also at '+s.hostname+'.local, so that address opens whichever answers first. Give this one its own.';$('clashfix').textContent=c.free?'Use '+c.free+'.local':'Choose below';$('clashfix').disabled=!c.free;}}
  $('barname').placeholder=s.hostname||'';if(document.activeElement!==$('barname')&&Date.now()-busy>3000)$('barname').value=s.barName||''; $('net').textContent=(s.setupNetwork?'Hotspot on \u00b7 ':'')+s.ip; $('dot').dataset.s=s.setupNetwork&&!s.wifiConnected?'warn':'ok';
  {const can=(s.barsKnown||0)+(s.group&&s.group.members?s.group.members.length:0)>0;$('barbtn').classList.toggle('can',can);$('barcaret').toggleAttribute('hidden',!can);$('barbtn').title=[s.barName?s.boardName:'',can?'Other bars on your network':''].filter(Boolean).join(' \u00b7 ');if(!can&&BM.open)bmOpen(false);}
  /* Four bars like a phone's, coloured by how usable the link is: -60 dBm and better is solid, below -80 the page and updates start to struggle. */
  const r=s.rssi||-200,bars=r>=-60?4:r>=-70?3:r>=-80?2:r>-200?1:0,col=bars===4?'#22c55e':bars===3?'#eab308':bars===2?'#f97316':'#ef4444';
  [...$('sig').children].forEach((el,i)=>{el.style.background=i<bars?col:'';}); $('sig').hidden=!s.rssi; /* off Wi-Fi there is no signal to show: its divider goes with it, so two never stand side by side */ $('sigbox').hidden=$('sigsep').hidden=!s.rssi; $('sigword').textContent=['','Poor','Weak','Good','Strong'][bars]; $('sigbox').title=s.rssi?'Wi-Fi signal, '+s.rssi+' dBm':'';
  $('state').textContent=s.state;
  const look=s.config.states[s.state]; paintInk(look?look.colour:'#64748b');
  const pct=(s.state==='printing'||s.state==='cooling'||s.state==='paused'||s.state==='preparing')?' · '+Math.round(s.progress)+'%':'';
  $('pct').textContent=pct?Math.round(s.progress)+'%':'';
  const musicMode=s.mode==='music',idleOn=!!(s.config.music&&s.config.music.idle),music=s.musicNow!==undefined?s.musicNow:musicMode;
  document.body.classList.toggle('music',musicMode||idleOn);
  $('mstatus').setAttribute('aria-checked',!musicMode);$('mmusic').setAttribute('aria-checked',musicMode);
  if(Date.now()-busy>3000){$('musicidle').checked=idleOn;const cool=!s.config.states.cooling||s.config.states.cooling.on!==false;$('coolon').checked=cool;$('coolrows').classList.toggle('off',!cool);}
  if(Date.now()-busy>3000) $('sens').value=s.config.music.sensitivity; paintSens();
  /* Music together: the style and colours are the group's, which part this bar follows is its own. */
  {const mg=s.musicGroup||{},sty=s.config.music.style||'meter';$('mtrow3').hidden=(mg.of||1)<2;
   if(Date.now()-busy>3000){$('mcols').value=s.config.music.colours||'meter';$('mspeed').value=s.config.music.speed||50;$('mspeedv').textContent=$('mspeed').value;$('mpart').value=s.config.musicPart||'auto';document.querySelectorAll('input[name=mstyle]').forEach(x=>x.checked=x.value===sty);$('mc1').value=(s.config.music.colour||'#00c8ff').toLowerCase();$('mc2').value=(s.config.music.colour2||'#ff2a6d').toLowerCase();paintMcf();}
   $('mownrow').hidden=$('mcols').value!=='own';
   $('musicsum').textContent=(musicMode?'On':idleOn?'Between prints':'Off')+' \u00b7 '+sty[0].toUpperCase()+sty.slice(1);$('sl-music').textContent=$('musicsum').textContent;
   const part={bass:'the bass',mids:'the mids',highs:'the highs',whole:'the whole sound'}[mg.part];
   $('mtsub').hidden=mg.sound!=='none';$('mtsub').textContent=mg.sound==='none'?'No sound coming: this bar needs a P2, PopStatus or Creator Status in its group to hear for it. It follows the printer meanwhile.'
     :mg.of<2?'Alone, the bar follows the whole sound. Link bars under Other bars and each follows its own part, low to high.'
     :'Bar '+mg.place+' of '+mg.of+' in name order, following '+(part||(mg.place===1?'the lowest part':mg.place===mg.of?'the highest part':'part '+mg.place+' from the bottom'))+(mg.sound==='group'?', with sound from another bar':'')+'. Rename bars to change the order.';}
  {const mg=s.musicGroup||{},hear=s.mic&&s.mic.running&&s.mic.found;
   $('mic').textContent=s.mic.blocked?'Microphone off':hear?Math.round(s.mic.db)+' dB':mg.sound==='group'?'From the group':s.mic.running?'No microphone chip':ownMic(s)?'Starting':'No sound';
   const b=mg.bands&&mg.bands.length?Math.max(...mg.bands)/100:0;$('mlvbar').style.width=Math.round(100*(hear?Math.max(s.mic.level,b):b))+'%';}
  if(music&&s.source!=='preview'){$('state').textContent='music';$('pct').textContent='';}
  $('said').textContent=music&&s.source!=='preview'?(musicMode?'Music mode: the bar follows the sound in the room':'Music between prints: the bar follows the sound until the next print')
    :s.lightOff?'Switched off from Home Assistant'
    :s.source==='homeassistant'?'Set from Home Assistant; pick &ldquo;Follow the printer&rdquo; there to hand it back'.replace(/&ldquo;|&rdquo;/g,'"')
    :s.source==='preview'?'Trying a look for a few seconds'
    :s.source==='controller'?'Told by a controller '+s.linkAge+' s ago'
    :s.source==='printer'?(s.printer.model||'The printer')+', paired and talking'
    :s.printer.paired?'Not hearing from the printer'+(s.printer.error?': '+s.printer.error:'')
    :'Not paired with a printer, and no controller is speaking';
  if(s.state==='error'&&s.source==='printer'&&s.printer.errorKind){const k=KINDS.find(x=>x[0]===s.printer.errorKind);if(k)$('said').textContent=k[1]+(s.printer.model?' \u00b7 '+s.printer.model:'');}
  $('clock').textContent=s.clock.known?'The bar makes it '+s.clock.now+(s.clock.dark?' · dark spell on now':''):'The bar has not got the time from the internet yet, so the schedule is waiting';
  $('pinst').textContent=$('state').textContent;$('pinpct').textContent=$('pct').textContent;
  last=s; renderAddons(s); renderUpdate(s); renderFleet(s); renderWifi(s);
  if(Date.now()-busy>3000) $('adwhen').value=s.config.addon.when;
  if(s.addonShowing){const a=s.addons.find(x=>x.id===s.addonShowing);$('state').textContent=a?a.name:s.addonShowing;$('said').textContent='An add-on has the bar';$('pct').textContent='';}
  const p=s.printer;
  const pk=p.type==='klipper'?'Klipper at ':'';
  $('prstate').textContent=!p.paired?'Not paired.'
    :p.connected?'Linked to '+pk+p.ip+(p.gcode?' · printer says '+p.gcode+(p.percent!==undefined?' '+p.percent+'%':'')+(p.bed!==undefined?' · bed '+Math.round(p.bed)+'°':'')+(p.filament?' · '+(p.filament.loaded?'':'last used ')+(p.filament.type||'filament')+' '+p.filament.colour:''):' · '+(p.error||'waiting for its first message'))
    :'Paired with '+p.ip+', not linked'+(p.error?': '+p.error:'')+'.';
  if(Date.now()-busy>3000)$('bri').value=s.config.brightness;briPaint();
  const o=s.otherSlot;
  {const h='<div class="pst"><span>Running now · '+esc(s.slot)+'</span><b>'+esc(s.build)+(s.onTrial?'<br><em>On trial until it has been on Wi-Fi for 20 s</em>':'')+'</b></div><div class="pst"><span>Other slot · '+esc(o.label)+'</span><b>'+esc(o.panda?'Panda State '+o.panda+((o.fits===undefined?o.board!=='all'&&o.board!==s.board:!o.fits)?' for another board ('+o.board+')':''):unnamed(o)?'Other firmware, built '+o.built:o.project?o.project+' '+o.version+', built '+o.built:'Empty')+'</b></div>';if(h!==$('slots').dataset.h){$('slots').dataset.h=h;$('slots').innerHTML=h;}}
  $('other').disabled=!o.project; $('backup').disabled=!o.project;
  // A build on trial takes no new firmware: the other slot is its way back. Said on the buttons, rather than after a whole file has been sent.
  const waitTrial=s.onTrial?'This version is still on trial. It takes new firmware once it has been on Wi-Fi for 20 seconds.':'';
  $('up').disabled=s.onTrial; $('up').title=waitTrial; $('updinstall').disabled=s.onTrial; $('updinstall').title=waitTrial;
  // Named for what is there: stock after the first install, an earlier Panda State once an update has replaced it.
  const plain=plainName(o);   // firmware that does not name its maker is "the old firmware", not "stock"
  $('other').textContent=o.project&&o.ours?'Go back to the previous version':plain?'Switch to the old firmware':'Switch to the stock firmware';
  // The dump button is always there, and says which firmware it would save: it copies whatever the other slot holds.
  $('backup').textContent=o.project&&o.ours?'Dump previous version':plain?'Save the old firmware':'Dump stock firmware';
  $('backup').title=!o.project?'There is no firmware in the other slot to copy.':o.ours?'Saves a copy of the firmware in the other slot to this device. That is the Panda State that ran before this one: the stock firmware is no longer on the bar.':'Saves a copy of the '+(plain?'firmware this bar had before':'stock firmware')+' to this device. Keep it: an update later writes over where it is kept, and Install file puts it back.';
  /* What a closed section says about itself. */
  {const st=s.config.states,match=Object.keys(LOOKS).find(k=>STATES.every(n=>st[n]&&st[n].colour.toUpperCase()===LOOKS[k][n])),offs=STATES.filter(n=>st[n]&&st[n].on===false);
   $('lookssum').textContent=(match?'The '+match+' look':'Your own colours')+(offs.length?' \u00b7 '+offs.join(', ')+' skipped':'');}
  const sc=s.config.schedule;
  $('schedsum').textContent=[sc.enabled?'Dark '+sc.from+' to '+sc.to+(s.clock.dark?' · dark now':''):'',sc.light?'With the printer\'s light'+(s.clock.lightDark?' · dark now':''):'',s.config.music&&s.config.music.idle&&s.mode!=='music'?'Music between prints':''].filter(Boolean).join(' · ')||'Off';
  {const p=s.printer,lit=p.light;$('lightds').textContent='The bar goes dark while the printer\'s chamber light is off, and comes back when it is on. Errors still show. '+(p.type==='klipper'?'Bambu Lab printers only: a Klipper printer does not say.':lit===true?'The light is on now.':lit===false?'The light is off now.':'Bambu Lab printers only.');}
  {const p=s.printer,nm=p.model||(p.type==='klipper'?'Klipper':'Bambu Lab'),st=p.state?cap(p.state)+(p.state==='printing'&&p.percent!==undefined?' '+p.percent+'%':''):'';
   showFound(s);suCheck(s);countCheck(s);
   $('prname').textContent=p.paired?nm:'No printer paired';$('prdot').dataset.s=!p.paired?'':p.connected?'ok':'bad';
   {const h=reachHint(p);$('prhint').hidden=!h;if(h!==$('prhint').dataset.h){$('prhint').dataset.h=h;$('prhint').innerHTML=h;}}
   $('prline').textContent=!p.paired?'Pair one below and the bar follows its prints.':p.connected?'Connected at '+p.ip:'Paired with '+p.ip+', not connected'+(p.error?': '+p.error:'');
   const f=p.filament,tiles=p.paired&&p.connected?[['Printer says',st||'\u2014'],['Bed',p.bed!==undefined?Math.round(p.bed)+'\u00b0C':'\u2014'],['Filament',f?'<i style="background:'+esc(f.colour)+'"></i>'+esc(f.type||'Filament')+(f.loaded?'':', last used'):'None loaded'],['Address',esc(p.ip)]]:[];
   const html=tiles.map(t=>'<div class="pst"><span>'+t[0]+'</span><b>'+t[1]+'</b></div>').join('');if(html!==$('prstats').dataset.h){$('prstats').dataset.h=html;$('prstats').innerHTML=html;}
   $('prsum').textContent=!p.paired?'Not paired':nm+(p.connected?(st?' \u00b7 '+st.toLowerCase():'')+(p.bed!==undefined?' \u00b7 bed '+Math.round(p.bed)+'\u00b0':''):' \u00b7 not connected');}
  $('wifisum').textContent=s.nameClash?'Another bar is also at '+s.hostname+'.local':$('wifititle').textContent+(s.ap.up?' · hotspot on':'')+(s.address&&s.address.fixed?' · fixed address':'')+(s.pagePassword?' · password':'');
  if(s.address){const a=s.address,was=fixShown,key=a.fixed+'|'+(a.ip||'')+'|'+(a.trying||'');a.key=key;fixShown=a;
    /* Filled in from the bar only when what it uses changes, so typing is never written over. */
    if(!was||key!==was.key){
      $('fixon').checked=a.fixed||!!a.trying;paintFix();
      $('fixip').value=a.fixed?a.ip:a.trying||(s.wifiConnected?s.ip:'');$('fixgw').value=a.fixed?a.fixedGateway:a.gateway;$('fixmask').value=a.fixed?a.fixedMask:a.mask;$('fixdns').value=a.fixed&&a.fixedDns!==a.fixedGateway?a.fixedDns:'';}
    $('fixhint').textContent=a.trying?'Trying '+a.trying+': '+a.tryLeft+' s left for the page to open the bar there'
      :a.gaveUp?'The fixed address '+a.ip+' did not work at start-up, so the bar took '+s.ip+' from the router until it restarts. Check the router\'s range.'
      :a.result==='undone'?'Not kept: nothing opened the bar at the new address in time, so it uses the router\'s again.'
      :a.fixed?'Fixed at '+a.ip+'.':'Off, the router gives the bar its address.';}
  $('pwoff').hidden=!s.pagePassword;$('pwsave').textContent=s.pagePassword?'Change':'Save';
  $('pwhint').textContent=s.pagePassword?'On: the page and its API ask for it.':'Off, anyone on your network can open this page.';
  if(s.hostname){if(document.activeElement!==$('hostname')&&Date.now()-busy>3000)$('hostname').value=s.hostname;
    const h='http://'+s.hostname+'.local';if(Date.now()-busy>5000)$('hosthint').innerHTML='<a href="'+h+'">'+h+'</a>'+(s.hostname!==s.hostnameDefault?' · empty and Save puts back '+s.hostnameDefault:'');}
  $('fwsum').textContent=$('updtitle').textContent;
  const h=s.homeAssistant;
  paintCtrl(s);
  renderGroup(s);
  $('hatitle').textContent=!h.on?'Off':h.connected?'Connected to '+h.host:'Not connected'+(h.error?': '+h.error:'');
  $('hasub').textContent=h.on?(h.connected?'Discovery prefix '+h.prefix+' · device topics under '+h.topic+(h.manual?' · Home Assistant has the light':''):'Broker '+h.host+':'+h.port):'Turn on, give the broker address (and user and password if it has them), and the bar appears under MQTT devices.';
  $('hasum').textContent=$('hatitle').textContent;
  /* Which printer, not what it is saying: its state and any error are in the Printer section. */
  /* The tiles and the phone's Settings list say how each thing is in a word or two; the sections hold the detail. */
  {const p=s.printer||{},on=p.paired&&p.ip;$('st-pr').textContent=on?(p.model||(p.type==='klipper'?'Klipper':'Bambu Lab')):'Not paired';
   $('st-prs').textContent=!on?'Pair it to follow its prints':p.connected?'Paired and talking':'Paired, not linked';$('sl-pr').textContent=!on?'Not paired':p.connected?'Paired':'Not linked';}
  {const r=s.rssi||-200,w=!s.wifiConnected?'Not connected':r>=-60?'Strong signal':r>=-70?'Good signal':r>=-80?'Weak signal':'Poor signal';
   /* The header shows the signal, so the tile names the network. */
   $('st-wifi').textContent=s.wifiConnected?(s.wifiName||'Connected'):'Not connected';$('st-wifis').textContent=s.wifiConnected?'Connected':s.ap.up?'Hotspot on':'';$('sl-wifi').textContent=s.nameClash?'Address in use':w;if(s.nameClash)$('st-wifis').textContent='Another bar has its address';}
  {const u=s.update||{},v=String(u.latest||'').replace(/^v/,''),nv=u.phase==='available'||u.phase==='downloading';
   $('st-fw').textContent=nv?'Update ready':({current:'Up to date',checking:'Checking',downloading:'Updating',installed:'Installed',failed:'Could not check'})[u.phase]||'Not checked yet';$('st-fws').textContent=nv?'Version '+v+' is out':s.version+' \u00b7 '+(s.uptime<60?'just started':'on for '+upFor(s.uptime));$('sl-fw').textContent=s.version+(nv?', update ready':u.phase==='current'?', up to date':'');}
  {const w=!h.on?'Off':h.connected?'Connected':'Not connected';$('st-ha').textContent=w;$('sl-ha').textContent=w;$('st-has').textContent=!h.on?'Not set up':h.connected?'Shown as a light':h.error||'';}
  $('sl-sched').textContent=[sc.enabled?'Dark '+sc.from+' to '+sc.to:'',sc.light?'With the printer\'s light':'',s.config.music&&s.config.music.idle&&s.mode!=='music'?'Music between prints':''].filter(Boolean).join(' · ')||'Off';
  paintLeds(s);paintSegs(s);viewKeep(s);
  if(Date.now()-busy>3000&&document.activeElement!==$('order'))$('order').value=s.config.order||'GRB';   // a new kind of strip brings its own
  {const g=s.strip||{lit:0,own:0};$('ledsum').textContent=$('sl-led').textContent=s.board==='creator'&&s.config.stripLength===25&&!s.config.ledOverride?'Choose which K2 it fits':(s.config.order||'GRB')+(s.config.reversed?', reversed':'')+(s.board==='creator'||g.lit!==g.own?', '+g.lit+' LEDs':'')+(g.own&&s.config.segments&&s.config.segments.length>1?', '+s.config.segments.length+' segments':'');}
  if(document.body.dataset.tab==='settings'&&!document.body.classList.contains('insub'))$('pts').textContent=(s.boardName?s.boardName+' \u00b7 ':'')+'version '+s.version;
  if(Date.now()-busy>3000&&haOn!==h.on){haOn=h.on;paintHa();}
}
/* The settings that have an i, and what it says: only those whose name does not say what they do, or where the wrong choice causes trouble. By the id of the control in the row (or of the row, or of a heading). Everything else speaks for itself, or has a hint in its field. */
const INFO={sensseg:'How little sound it takes to fill the bar. Auto follows how loud the room is.',
  mcols:'Like a meter: from blue at the start of the bar, through green and yellow, to red at its end.\nA colour for each bar: every linked bar has its own.\nSlowly changing: drifts through the colours.\nYour own: a blend of two you pick.',
  mpart:'Linked bars share the sound out between them, low to high in name order. Here this one can be given a part of its own.',
  musicidle:'While the bar follows the printer, it dances to music when the printer is idle, done or switched off, and follows it again when a print starts. Errors still show.',
  tuplvl:'Each look can have a time limit, under What each state looks like. Idle and Offline then go dark, or dim to this. 0 is dark.',lighton:()=>$('lightds').textContent,
  rev:'For a bar fitted the other way round: progress fills from the other end.',glow:'So the bar never looks switched off part way through a fill or a chase.',order:'Which of red, green and blue the LEDs take first. Wrong, and every colour comes out as another.',split:'Channel 1 shows the first half and channel 2 the second. Off, both show all of it.',
  segbox:'Splits the strip into parts, each showing something of its own.\nThe whole bar: the full picture, on that part.\nThe bar, carried on: goes on from the part before, so the bar can go round a corner.\nThe state\u2019s colour: a steady light in the colour of what is showing.\nMusic: dances to the sound, whatever the rest is doing. It needs a microphone, on this bar or a linked one.\nEffects: any effect, in colours of its own.\nDark: off.',
  prsn:'How the bar knows it has the right printer, even at a new address. It fills itself in when the bar hears the printer.',prcode:'The code on the printer\u2019s screen under LAN Only or Network. It lets the bar listen to the printer. Needed only to pair; the bar keeps it.',klkey:'A password for programs. Only if your Moonraker asks for one; most do not.',
  prfollow:'If your router gives the printer a new address, the bar finds it by its serial number and moves with it. Only once the old address has stopped answering.',pauseerr:'Bambu Lab only. A pause you press yourself stays Paused.',
  mirror:'Show another linked bar\u2019s lights, LED for LED, instead of this one\u2019s own.',addbar:'The bar you add takes this bar\u2019s looks. From then on, a change on one reaches them all.',
  ctrlon:()=>$('ctrlsub').textContent,haprefix:'The topic Home Assistant looks for new devices under. Change it only if yours uses another.',
  fixon:'The bar always uses the address below: pick one your router does not give to anything else. It is tried first: if the page can\u2019t open the bar there, it goes back to the router\u2019s.',pagepw:'Your browser asks for it, with any user name. Not asked on the bar\u2019s own hotspot, so that is the way back in if you forget it. Linked bars need the same one.',
  counton:'Sends a number made up for this bar, the version, the board, the kind of printer, which features are on, why it last restarted and what crashed, if anything did. It helps find and fix crashes, and test new releases on boards and printers like yours.',
  ownstrip:'The chip the LEDs on your strip have. It is on the reel or in the shop\u2019s description. It decides the colour order, and whether there is a white channel.',ownpower:'For a controller that switches the strip\u2019s power itself: the pin its guide calls the relay. Most have none.',
  slotrow:'The bar keeps two firmwares, and runs one. Restart into the other here, or save a copy of it to this device.',factory:'Clears looks, add-ons, pairing and Wi-Fi, then starts again.'};
/* The music styles have a moving picture each under Music; in words they are for the segments, which have not. */
const MUINFO={meter:'fills with the sound, with a peak that settles back.',pulse:'the whole part flashes on each hit and fades.',wave:'each beat sends a band of light along.',centre:'grows out from the middle to both ends.',flow:'the sound runs along like a scrolling graph.',ripple:'each hit sends a ring out from the middle.',sparkle:'LEDs catch at random, more of them the louder it gets.',glow:'brightens and dims softly with the sound.'};
const FXINFO={solid:'One steady colour.',breathe:'Fades up and down, slowly.',fill:'Fills along the bar with the print\u2019s progress. For Cooling it drains as the bed cools.',marquee:'Fills with the progress, with a brighter band running through the filled part.',flash:'On and off.',chase:'A short tail of light runs along the bar, again and again.',rainbow:'Every colour at once, moving along. It does not use your colours.',
  gradient:'The first colour at one end, blending into the second at the other. It stands still.',waves:'Both colours roll along the bar in soft waves.',scroll:'A blend of both colours slides along the bar.',theatre:'Every third LED lit, stepping along, like the lights round a theatre sign.',scanner:'A bright spot sweeps from end to end and back.',meteor:'A bright head flies along the bar with a long tail behind it.',fire:'Flames that flicker up from the start of the bar. It does not use your colours.',twinkle:'LEDs light up at random and fade.',sparkle:'The first colour all along, with quick white glints.',rain:'Drops run along the bar, each with a short tail.',aurora:'Slow curtains of both colours, drifting.',
  heartbeat:'Two beats, a rest, and again.',strobe:'Short, sharp flashes.',candle:'A warm, uneven flicker.',ripple:'Rings run out from the middle.',stack:'Fills one LED after another, then empties again. It does not follow the print.',fade:'The whole bar goes slowly from one colour to the other and back.',plasma:'Both colours swirl into each other.',lava:'Slow, soft blobs of the first colour drift through the second.',juggle:'Three dots weave past one another.',bounce:'Three balls bounce off the start of the bar.',dissolve:'LEDs change to the other colour one by one, at random, and back.',fireworks:'Bursts here and there that spread a little and fade.',lightning:'A dim sky, and now and then a stretch of it lights up.',highlight:'The first colour all along; LEDs here and there rise into the second.',drip:'A drop gathers at the far end, falls and splashes.',
  christmas:'Red and green bands with white twinkles. It does not use your colours.',halloween:'Orange and purple, flickering. It does not use your colours.',newyear:'A low gold glow with bright bursts. It does not use your colours.'};
const LOOKINFO={'Second colour':'The other colour, for effects that use two. With Fill it is the part still to come, kept dim.','Show it for':'How long this state shows before the bar moves on by itself.'};
let tipBtn=null,infoN=0;
function tipShut(){if(!tipBtn)return;tipBtn.setAttribute('aria-expanded','false');tipBtn.removeAttribute('aria-describedby');tipBtn=null;$('tip').hidden=true;}
function tipOpen(b,text){tipShut();const T=$('tip');T.textContent=text;T.hidden=false;T.classList.remove('up');tipBtn=b;b.setAttribute('aria-expanded','true');b.setAttribute('aria-describedby','tip');
  const r=b.getBoundingClientRect(),w=T.offsetWidth,h=T.offsetHeight,W=document.documentElement.clientWidth,low=phone.matches?80:12,mid=r.left+r.width/2,x=Math.max(12,Math.min(W-w-12,mid-26)),up=r.bottom+10+h>innerHeight-low&&r.top-10-h>60;
  T.classList.toggle('up',up);T.style.left=x+'px';T.style.top=(up?r.top-10-h:r.bottom+8)+'px';T.style.setProperty('--at',Math.max(12,Math.min(w-24,mid-x-6))+'px');}
document.addEventListener('pointerdown',e=>{if(tipBtn&&!e.target.closest('#tip')&&!tipBtn.contains(e.target))tipShut();});
document.addEventListener('keydown',e=>{if(e.key==='Escape'&&tipBtn){const b=tipBtn;tipShut();b.focus();}});
addEventListener('scroll',tipShut,{passive:true});addEventListener('resize',tipShut);
/* The i itself, put after the words of `at`. text: the words, or what gives them when it is pressed. */
function infoAdd(at,text){const b=document.createElement('button');b.type='button';b.className='ib';b.setAttribute('aria-label','About '+at.textContent.trim().toLowerCase());b.setAttribute('aria-expanded','false');
  b.innerHTML='<svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="M12 11v5.2"/><path d="M12 7.6h.01" stroke-width="2.4"/></svg>';
  b.onclick=e=>{e.preventDefault();e.stopPropagation();if(tipBtn===b)tipShut();else tipOpen(b,typeof text==='function'?text():text);};
  if(at.id){const s=document.createElement('span');s.id=at.id;at.removeAttribute('id');s.append(...at.childNodes);at.append(s);}   // a name that changes is written over whole: the i stays out of its way
  at.append(b);
  /* A label without a "for" names, and clicks, the first button or field in it: that is now the i, so it is told which it is for. */
  const l=at.closest('label'),c=l&&!l.htmlFor&&l.querySelector('input,select,textarea');if(c){if(!c.id)c.id='lb'+(++infoN);l.htmlFor=c.id;}}
for(const id in INFO){const e=$(id),b=id==='addbar'?e:(id==='segbox'?e.querySelector('.lkhead'):e.closest('.srow2')).querySelector('b');infoAdd(b,INFO[id]);}
/* A state's own options, made afresh with its row. */
function infoLook(row,fx){for(const e of row.querySelectorAll('.fl,.cfd>b,.lrow>span')){const n=e.querySelector('.c2l')?'Second colour':e.textContent.trim();if(n==='Effect')infoAdd(e,()=>cap(fx.value==='newyear'?'New Year':fx.value)+': '+lowFirst(FXINFO[fx.value]||'an effect this page does not know yet.'));else if(LOOKINFO[n])infoAdd(e,LOOKINFO[n]);}
  const h=row.querySelector('.kinds .lkhead b');if(h)infoAdd(h,'Bambu Lab printers say what went wrong, so each kind can have its own look. One without uses the look above.\nBuild plate: spaghetti, something left on it, a bad first layer.\nFilament or AMS: ran out, tangled, or stuck.\nThe printer itself: a heater, fan or motor fault.');}
/* Simple or advanced. Simple is the essentials: it leaves out what carries "adv", a setting or a whole section. These say when one of them is shown all the same, because it is in use, is not as it comes, or needs a look. Each browser keeps its own choice, as it does the theme. */
const KEEPS={'fold-led':s=>s.board==='status'||s.board==='lux'||s.board==='creator'&&s.config.stripLength===25&&!s.config.ledOverride,'fold-ha':s=>!!s.homeAssistant.on,'fold-group':s=>!!(s.group&&s.group.members&&s.group.members.length),lightrow:s=>!!s.config.schedule.light,microw:()=>!$('mtsub').hidden,
  mspeedrow:s=>s.config.music.speed!==50,mtrow3:s=>(s.config.musicPart||'auto')!=='auto',tuprow:s=>!!s.config.schedule.timeUp,orderrow:s=>ledPlug||s.config.order!==(s.board==='rgb'?'RGB':'GRB'),ledrow:s=>ledPlug||!!s.config.ledOverride,segbox:s=>!!(s.config.segments||[]).length,
  followrow:s=>s.config.followPrinter===false,pauserow:s=>!!s.config.pauseError,doorrow:s=>!!s.config.doorEndsFinish,
  mirbox:s=>!!(s.group&&s.group.mirror),grsharebox:()=>!$('grleavebox').hidden,ctrlbox:s=>s.config.controllers===false,haprow:s=>!!s.homeAssistant.prefix&&s.homeAssistant.prefix!=='homeassistant',
  hostbox:()=>!$('clashrow').hidden,fixbox:()=>$('fixon').checked,apbox:s=>!!s.ap.always,pwbox:()=>!$('pwoff').hidden,boardbox:s=>!s.board,slotrow:s=>!!(s.otherSlot&&s.otherSlot.project&&!s.otherSlot.ours)};
const isAdv=()=>document.documentElement.dataset.view==='adv',leftOut=card=>[...card.querySelectorAll('.adv:not(.keep)')].filter(e=>!e.closest('[hidden]'));
function viewPaint(){for(const b of $('viewseg').children)b.setAttribute('aria-checked',(b.dataset.view==='adv')===isAdv());}
/* Once shown it stays until the view is changed: a row must not go away while it is being set back to what it was. */
/* A whole section takes its line in the phone's list and its tile with it. */
const keepOn=id=>{for(const e of [$(id),...document.querySelectorAll('.setlist [data-sub="'+id+'"],.stat [data-go="'+id+'"]')])e.classList.add('keep');document.querySelector('.stat').classList.toggle('three',!document.querySelector('.stat .adv.keep'));};
function viewKeep(s){for(const id in KEEPS)if(KEEPS[id](s))keepOn(id);for(const b of document.querySelectorAll('.advmore'))b.hidden=!leftOut(b.parentElement).length;}
function setView(adv){if(adv)document.documentElement.dataset.view='adv';else delete document.documentElement.dataset.view;try{if(adv)localStorage.setItem('view','adv');else localStorage.removeItem('view');}catch(e){}for(const e of document.querySelectorAll('.adv.keep'))e.classList.remove('keep');document.querySelector('.stat').classList.add('three');viewPaint();if(last)viewKeep(last);}
for(const b of $('viewseg').children)b.onclick=()=>setView(b.dataset.view==='adv');
/* At the foot of a section that has more: the way to it, without going back up. */
for(const d of document.querySelectorAll('main>details.card'))if(d.querySelector('.adv')){const b=document.createElement('button');b.type='button';b.className='advmore';b.textContent='Show advanced settings';b.hidden=true;b.onclick=()=>{const out=leftOut(d);setView(true);if(!out.length)return;out[0].scrollIntoView({behavior:'smooth',block:'center'});const c=out.flatMap(e=>e.matches('button')?[e]:[...e.querySelectorAll('input:not([type=file]),select,button:not(.ib)')]).find(e=>e.offsetParent&&!e.disabled);if(c)c.focus({preventScroll:true});};d.appendChild(b);}
viewPaint();
/* In a group of round choices the arrow keys go from one to the next, and Tab goes to the one that is chosen. */
document.addEventListener('keydown',e=>{const b=e.target.closest&&e.target.closest('[role=radiogroup] [role=radio]'),d={ArrowRight:1,ArrowLeft:-1}[e.key];if(!b||!d||e.altKey||e.ctrlKey||e.metaKey)return;e.preventDefault();const all=[...b.closest('[role=radiogroup]').querySelectorAll('[role=radio]')],n=all[(all.indexOf(b)+d+all.length)%all.length];n.focus();n.click();});
new MutationObserver(m=>{for(const x of m)x.target.tabIndex=x.target.getAttribute('aria-checked')==='true'?0:-1;}).observe(document.querySelector('main'),{subtree:true,attributes:true,attributeFilter:['aria-checked']});
for(const g of document.querySelectorAll('main [role=radiogroup]'))for(const b of g.querySelectorAll('[role=radio]'))b.tabIndex=b.getAttribute('aria-checked')==='true'||!g.querySelector('[aria-checked=true]')?0:-1;
/* Which sections are open, remembered by this browser. */
document.querySelectorAll('details.card').forEach(d=>{
  try{const was=localStorage.getItem(d.id);if(was!==null)d.open=was==='1';}catch(e){}
  d.addEventListener('toggle',()=>{try{localStorage.setItem(d.id,d.open?'1':'0');}catch(e){}});
});
/* The page theme: Auto follows the device, Light and Dark pin it for this browser only, since a phone and a desktop can want different things. */
const THEMES=['auto','light','dark'],THEME_NAMES={auto:'Auto',light:'Light',dark:'Dark'};
const THEME_ICONS={auto:'<circle cx="12" cy="12" r="8.5"/><path d="M12 3.5a8.5 8.5 0 0 1 0 17z" fill="currentColor" stroke="none"/>',
  light:'<circle cx="12" cy="12" r="4"/><path d="M12 2.5v2.5M12 19v2.5M2.5 12H5M19 12h2.5M5.3 5.3l1.8 1.8M16.9 16.9l1.8 1.8M5.3 18.7l1.8-1.8M16.9 7.1l1.8-1.8"/>',
  dark:'<path d="M20 14.5A8.5 8.5 0 1 1 9.5 4a7 7 0 0 0 10.5 10.5z"/>'};
/* The menu under the board's name: the bars this one has found on the network, to go to one. Green: found now.
   Red: not found, and not answering at its last address (switched off, or moved and not announcing). */
const BM={open:false,list:null,busy:false};
function bmDraw(){
  const P=$('barpop');if(P.hidden)return;
  const s=last||{},L=Array.isArray(BM.list)?BM.list:[];
  const me='<div class="bmrow me"><i class="bdot"></i><span class="nm"><b>'+esc(s.name||s.hostname||'This bar')+'</b><span>This bar \u00b7 '+(s.boardName?esc(s.boardName)+' \u00b7 ':'')+esc(s.ip||'')+'</span></span><button class="bmren" id="bmren" title="Rename this bar" aria-label="Rename this bar"><svg viewBox="0 0 24 24"><path d="M4.5 19.5h4l10.2-10.2a2.1 2.1 0 0 0-4-4L4.5 15.5z"/><path d="M13.5 6.5l4 4"/></svg></button></div>';
  const rows=L.map(b=>{const st=b.here?'ok':BM.busy?'wait':'bad';
    return '<div class="bmrow"><button class="bmgo" role="menuitem" data-ip="'+esc(b.ip)+'"><i class="bdot '+st+'"></i><span class="nm"><b>'+esc(b.name||b.id)+'</b><span>'+(b.here?esc(b.ip):BM.busy?'Looking\u2026':'Not found \u00b7 last at '+esc(b.ip))+'</span></span></button>'
      +(st==='bad'?'<button class="bmforget" data-id="'+esc(b.id)+'" title="Take it off this list">Forget</button>':'')+'</div>';}).join('');
  P.innerHTML=me+(rows||(BM.busy?'':'<div class="bmnone">No other bars found.</div>'))+(BM.busy?'<div class="bmfoot"><i class="spin"></i>Looking on your network\u2026</div>':'');
  P.querySelectorAll('.bmgo').forEach(b=>b.onclick=()=>{location.href='http://'+b.dataset.ip+'/';});
  const ren=$('bmren');if(ren)ren.onclick=e=>{e.stopPropagation();bmOpen(false);goTo('fold-name');setTimeout(()=>{const i=$('barname');i.focus();i.select();},phone.matches?350:500);};
  P.querySelectorAll('.bmforget').forEach(b=>b.onclick=async e=>{e.stopPropagation();const r=await post('/api/bars/known',{forget:b.dataset.id});if(r.ok)BM.list=BM.list.filter(x=>x.id!==b.dataset.id);bmDraw();});
}
async function bmLook(){
  if(BM.busy)return;BM.busy=true;bmDraw();
  for(let i=0;i<40;i++){let r=null;try{r=await fetch('/api/bars/known'+(i===0?'?again=1':'')).then(x=>x.json());}catch(e){}
    if(r&&r.known){BM.list=r.known;if(!r.scanning)break;}
    bmDraw();await new Promise(z=>setTimeout(z,700));}
  BM.busy=false;bmDraw();
}
function bmOpen(v){BM.open=v;const P=$('barpop');P.hidden=!v;$('barbtn').setAttribute('aria-expanded',v);
  if(v){P.style.left='0px';const r=P.getBoundingClientRect(),over=r.right-(document.documentElement.clientWidth-12);if(over>0)P.style.left=-Math.min(over,r.left-12)+'px';bmDraw();bmLook();}}
$('barbtn').onclick=()=>{if($('barbtn').classList.contains('can'))bmOpen(!BM.open);};
document.addEventListener('click',e=>{if(BM.open&&!$('barm').contains(e.target))bmOpen(false);});
document.addEventListener('keydown',e=>{if(e.key==='Escape'&&BM.open)bmOpen(false);});
/* Drop-downs. On a computer a list opens in the page's own style in place of the browser's, which cannot be styled. The
   <select> stays the real control: its value, its change handler and the code that fills it are as they were. Long
   lists (the time zones) get a search box. A first row that only names the control is left out of the list. On a phone the phone's own picker is kept: it is made for fingers. */
const DD={el:null,sel:null,list:[],hi:-1,q:'',ta:'',taAt:0},ddFine=matchMedia('(pointer:fine)');
const DDTICK='<svg viewBox="0 0 24 24" aria-hidden="true"><path d="m5 12.5 4.5 4.5L19 7.5"/></svg>';
function ddClose(back){if(!DD.el)return;const s=DD.sel;DD.el.remove();DD.el=null;DD.sel=null;s.removeAttribute('aria-expanded');if(back&&s.isConnected)s.focus();}
function ddPick(i){const s=DD.sel,o=DD.list[i];if(!o||o.disabled)return;ddClose(true);
  if(s.isConnected&&s.selectedIndex!==o.index){s.selectedIndex=o.index;s.dispatchEvent(new Event('input',{bubbles:true}));s.dispatchEvent(new Event('change',{bubbles:true}));}}
function ddDraw(){const q=DD.q.trim().toLowerCase(),L=DD.el.querySelector('.ddl');
  DD.list=[...DD.sel.options].filter(o=>!o.hidden&&!(o.disabled&&!o.value)&&(!q||o.text.toLowerCase().includes(q)));
  DD.hi=Math.min(DD.hi,DD.list.length-1);
  L.innerHTML=DD.list.length?DD.list.map((o,i)=>(o.parentElement.label&&(!i||DD.list[i-1].parentElement!==o.parentElement)?'<div class="ddg" role="presentation">'+esc(o.parentElement.label)+'</div>':'')+'<div class="ddo'+(i===DD.hi?' hi':'')+'" role="option" id="ddo'+i+'" data-i="'+i+'" aria-selected="'+o.selected+'"'+(o.disabled?' aria-disabled="true"':'')+'><span>'+esc(o.text)+'</span>'+(o.selected?DDTICK:'')+'</div>').join(''):'<div class="ddn">No matches</div>';}
/* Marks one row and keeps it in view inside the list, never by scrolling the page. */
function ddHi(i,centre){const L=DD.el.querySelector('.ddl');L.querySelectorAll('.hi').forEach(x=>x.classList.remove('hi'));DD.hi=i;const r=L.querySelector('[data-i="'+i+'"]');
  const f=DD.el.querySelector('input');if(f)f.setAttribute('aria-activedescendant',r?r.id:'');if(!r)return;r.classList.add('hi');
  if(centre)L.scrollTop=r.offsetTop-(L.clientHeight-r.offsetHeight)/2;else if(r.offsetTop<L.scrollTop)L.scrollTop=r.offsetTop;else if(r.offsetTop+r.offsetHeight>L.scrollTop+L.clientHeight)L.scrollTop=r.offsetTop+r.offsetHeight-L.clientHeight;}
function ddMove(step){const n=DD.list.length;if(!n)return;let i=DD.hi<0?(step>0?-1:n):DD.hi;
  for(let k=0;k<n;k++){i=Math.max(0,Math.min(n-1,i+step));if(!DD.list[i].disabled)break;if(i===0||i===n-1)break;}ddHi(i);}
/* Under the control, or above it when there is more room there; never past the window's edges. */
function ddPlace(){const P=DD.el,r=DD.sel.getBoundingClientRect(),vw=document.documentElement.clientWidth,vh=innerHeight;
  P.style.minWidth=Math.min(Math.max(r.width,200),360,vw-24)+'px';P.style.maxWidth=Math.min(Math.max(r.width,360),vw-24)+'px';
  const below=vh-r.bottom-18,above=r.top-18,down=below>=260||below>=above;P.style.maxHeight=Math.max(120,Math.min(380,down?below:above))+'px';
  P.style.left=Math.max(12,Math.min(r.left,vw-12-P.offsetWidth))+'px';P.style.top=(down?r.bottom+6:r.top-6-P.offsetHeight)+'px';}
function ddOpen(s){ddClose();DD.sel=s;DD.q='';DD.ta='';const big=s.options.length>20,P=document.createElement('div');
  P.className='dd';P.setAttribute('role','listbox');P.tabIndex=-1;if(s.getAttribute('aria-label'))P.setAttribute('aria-label',s.getAttribute('aria-label'));
  P.innerHTML=(big?'<input type="search" placeholder="Search" aria-label="Search the list" autocomplete="off" spellcheck="false">':'')+'<div class="ddl"></div>';
  document.body.appendChild(P);DD.el=P;s.setAttribute('aria-expanded','true');DD.hi=-1;ddDraw();ddPlace();ddHi(DD.list.findIndex(o=>o.selected),true);
  P.addEventListener('mousedown',e=>{if(e.target.tagName!=='INPUT')e.preventDefault();});
  P.addEventListener('click',e=>{const o=e.target.closest('.ddo');if(o)ddPick(+o.dataset.i);});
  P.addEventListener('mousemove',e=>{const o=e.target.closest('.ddo');if(o&&+o.dataset.i!==DD.hi&&o.getAttribute('aria-disabled')!=='true')ddHi(+o.dataset.i);});
  const f=P.querySelector('input');if(f){f.focus();f.addEventListener('input',()=>{DD.q=f.value;DD.hi=0;ddDraw();ddPlace();ddHi(DD.list.findIndex(o=>!o.disabled));});}}
document.addEventListener('mousedown',e=>{const s=e.target.closest?e.target.closest('select'):null;
  if(DD.el&&!DD.el.contains(e.target)){const same=s===DD.sel;ddClose();if(same){e.preventDefault();return;}}
  if(!s||e.button||!ddFine.matches||s.disabled||s.multiple||s.size>1)return;e.preventDefault();s.focus();ddOpen(s);},true);
document.addEventListener('keydown',e=>{const k=e.key;
  if(!DD.el){const s=e.target;if(s.tagName==='SELECT'&&ddFine.matches&&!s.disabled&&!s.multiple&&(k===' '||k==='F4'||(e.altKey&&(k==='ArrowDown'||k==='ArrowUp')))){e.preventDefault();ddOpen(s);}return;}
  const inField=e.target.tagName==='INPUT';
  if(k==='Escape'){e.preventDefault();e.stopPropagation();ddClose(true);}
  else if(k==='Tab'){ddClose();}
  else if(k==='ArrowDown'||k==='ArrowUp'){e.preventDefault();ddMove(k==='ArrowDown'?1:-1);}
  else if(k==='PageDown'||k==='PageUp'){e.preventDefault();ddMove(k==='PageDown'?8:-8);}
  else if((k==='Home'||k==='End')&&!inField){e.preventDefault();ddMove(k==='Home'?-1e4:1e4);}
  else if(k==='Enter'||(k===' '&&!inField)){e.preventDefault();ddPick(DD.hi);}
  else if(k.length===1&&!inField&&!e.ctrlKey&&!e.metaKey&&!e.altKey){e.preventDefault();
    /* Typing jumps to the first row that starts with what was typed, as the browser's own list does. */
    DD.ta=(Date.now()-DD.taAt<800?DD.ta:'')+k.toLowerCase();DD.taAt=Date.now();const i=DD.list.findIndex(o=>!o.disabled&&o.text.toLowerCase().startsWith(DD.ta));if(i>=0)ddHi(i,true);}},true);
addEventListener('resize',()=>ddClose());
/* Enter in a field does what its card's main button does, as in any form: Save and join for the Wi-Fi password, Pair
   for the access code, and so on. Only a button that is showing and can be pressed. */
const ENTER={wifi:['ssid','pass'],pair:['prip','prsn','prcode','klhost','klport','klkey'],hasave:['hahost','haport','hauser','hapass','haprefix'],
  hostsave:['hostname'],apsave:['apssid','appass'],graddbtn:['graddr'],boardsave:['ownleds'],sunext:['suownleds','suname','supw','suip','susn','sucode','suport','sukey']},ENTER_TO={};
for(const b in ENTER)for(const f of ENTER[b])ENTER_TO[f]=b;
document.addEventListener('keydown',e=>{if(e.key!=='Enter'||e.isComposing||e.target.tagName!=='INPUT')return;const b=ENTER_TO[e.target.id],B=b&&$(b);
  if(B&&!B.disabled&&B.offsetParent!==null){e.preventDefault();B.click();}});
document.addEventListener('scroll',e=>{if(DD.el&&!DD.el.contains(e.target))ddClose();},true);
function paintTheme(){const t=document.documentElement.dataset.theme||'auto';$('thm').innerHTML='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">'+THEME_ICONS[t]+'</svg>';$('thm').setAttribute('aria-label','Page theme: '+THEME_NAMES[t]);$('thm').title='Page theme: '+(t==='auto'?'following this device':THEME_NAMES[t].toLowerCase())+'. Click to change.';}
$('thm').onclick=()=>{const now=document.documentElement.dataset.theme||'auto',next=THEMES[(THEMES.indexOf(now)+1)%3];
  if(next==='auto')delete document.documentElement.dataset.theme;else document.documentElement.dataset.theme=next;paintInk(inkNow);
  try{if(next==='auto')localStorage.removeItem('theme');else localStorage.setItem('theme',next);}catch(e){}paintTheme();};
paintTheme();
/* Shown after the first answer, or after four seconds without one, so a bar that is slow to answer still shows its page and the "not answering" in its header. */
const shown=()=>document.body.classList.remove('wait');
tick().finally(shown); setTimeout(shown,4000);
setInterval(()=>{if(!document.hidden||Date.now()-tickAt>15000)tick();},1000);
document.addEventListener('visibilitychange',()=>{if(!document.hidden)tick();});
/* The live picture: its own small request five times a second, each LED fading to the next reading (CSS transition) so effects move smoothly instead of jumping once a second. One request at a time, so a slow bar is never queued up. */
/* On a computer the tiles open the section they name and bring it into view. On a phone each tab is a screen of its own: Looks and Add-ons are their sections, and Settings is a list that opens one section at a time, with a way back. */
const phone=matchMedia('(max-width:560px)');phone.addEventListener('change',()=>pinShow());
const TABS={looks:['Looks','One row per state. Tap one for its colours, effect and timing.','fold-looks'],addons:['Add-ons','Something else on the bar when the printer has nothing to say.','fold-addons'],settings:['Settings','']};
function showTab(t,sub){tipShut();const b=document.body;b.dataset.tab=t;b.classList.toggle('insub',!!sub);b.classList.remove('instate');for(const n in ROWS)ROWS[n].shut();$('back').textContent='Settings';
  document.querySelectorAll('.tabbar button').forEach(x=>{if(x.dataset.tab===t)x.setAttribute('aria-current','page');else x.removeAttribute('aria-current');});
  document.querySelectorAll('main>details.card').forEach(d=>d.classList.remove('shown'));
  const f=sub||(TABS[t]&&TABS[t][2]);if(f){$(f).classList.add('shown');$(f).open=true;}
  const T=TABS[t];$('pt').textContent=sub?$(sub).querySelector('h2').textContent:T?T[0]:'';$('pts').textContent=sub||!T?'':T[1];$('back').hidden=!sub;
  if(t==='settings'&&!sub&&last)$('pts').textContent=(last.boardName?last.boardName+' \u00b7 ':'')+'version '+last.version;
  window.scrollTo(0,0);pinShow();}
document.querySelectorAll('.tabbar button').forEach(b=>b.onclick=()=>showTab(b.dataset.tab));
document.querySelectorAll('[data-sub]').forEach(b=>b.onclick=()=>showTab('settings',b.dataset.sub));
/* The phone's list of Settings shows each section's own icon, taken from the section so the two never differ. */
document.querySelectorAll('.setlist [data-sub]').forEach(b=>{const ic=document.querySelector('#'+b.dataset.sub+' summary .ic');if(ic)b.prepend(ic.cloneNode(true));});
$('back').onclick=()=>showTab(document.body.classList.contains('instate')?'looks':'settings');
function goTo(g){const t=$(g);if(!t)return;if(t.classList.contains('adv'))keepOn(g);   // sent there: it is shown, whatever the view

  if(phone.matches){if(g==='now')showTab('bar');else if(g==='fold-looks')showTab('looks');else if(g==='fold-addons')showTab('addons');else showTab('settings',g);return;}
  if(t.tagName==='DETAILS')t.open=true;t.scrollIntoView({behavior:'smooth',block:'start'});}
document.querySelectorAll('[data-go]').forEach(b=>b.addEventListener('click',()=>goTo(b.dataset.go)));
/* The picture of the lights: about ten a second, each asked for once the last has come (so a slow answer never piles
   requests up on the bar), and each fade lasting as long as the gap between pictures, so the lights glide from one to
   the next instead of stepping and waiting. FD follows the gaps as they really are. */
let FD=100,frameAt=0;
async function frameTick(){
  const began=performance.now();
  if(!document.hidden&&!sending)await frameGet();
  if(frameAt){const gap=performance.now()-frameAt;FD=Math.max(80,Math.min(400,FD*0.8+gap*0.2));document.documentElement.style.setProperty('--fd',Math.round(FD)+'ms');}
  frameAt=document.hidden?0:performance.now();
  setTimeout(frameTick,Math.max(0,100-(performance.now()-began)));
}
async function frameGet(){
  /* Given up on after two seconds: a bar that restarts mid-request never answers it, and the picture would stay still until the browser gave up, which can be minutes. */
  const stop=new AbortController(),giveUp=setTimeout(()=>stop.abort(),2000);
  try{const all=await fetch('/api/frame'+(segLive()?'?segments=1':''),{signal:stop.signal}).then(r=>r.text()),hex=all.slice(0,150);if(hex.length===150){WALL(hex);if(SU.open)SUSTRIP(hex);SEGMAP(all);[...bar.children].forEach((el,i)=>{const c='#'+hex.substr(i*6,6),off=c==='#000000';el.style.backgroundColor=off?'':c;el.style.color=off?'transparent':c;PIN[i].style.backgroundColor=el.style.backgroundColor;PIN[i].style.color=el.style.color;});}}catch(e){}
  clearTimeout(giveUp);
}
frameTick();
/* The page's own colour picker, in place of the browser's, which cannot be made to look like the page. The colour fields stay
   <input type="color">: they keep the value, and get the same events as before, input while it moves and change once it is closed. */
const CP=(()=>{
  const SW=['#FF0000','#FF5A00','#FFB000','#FFE600','#7CFF6B','#00FF40','#00FFC8','#00C8FF','#3B6BFF','#8A2BFF','#FF4FD8','#FFFFFF'];
  let el=null,inp=null,start='',got='',H=0,S=1,V=1;
  const hx=(n)=>Math.round(n).toString(16).padStart(2,'0');
  const toHex=(h,s,v)=>{const f=(n)=>{const k=(n+h*6)%6;return v-v*s*Math.max(0,Math.min(k,4-k,1));};return ('#'+hx(f(5)*255)+hx(f(3)*255)+hx(f(1)*255)).toUpperCase();};
  const fromHex=(c)=>{const [r,g,b]=[1,3,5].map(i=>parseInt(c.substr(i,2),16)/255),hi=Math.max(r,g,b),d=hi-Math.min(r,g,b);
    let h=0;if(d)h=hi===r?((g-b)/d+6)%6:hi===g?(b-r)/d+2:(r-g)/d+4;return [d?h/6:H,hi?d/hi:0,hi];};
  const ok=(c)=>/^#[0-9a-fA-F]{6}$/.test(c);
  function paint(){const c=toHex(H,S,V);
    el.querySelector('.cpsv').style.background='linear-gradient(to top,#000,transparent),linear-gradient(to right,#fff,'+toHex(H,1,1)+')';
    const t=el.querySelector('.cpsv i');t.style.left=S*100+'%';t.style.top=(1-V)*100+'%';t.style.background=c;
    const u=el.querySelector('.cphue i');u.style.left=H*100+'%';u.style.background=toHex(H,1,1);
    el.querySelector('.cpnow').style.background=c;const x=el.querySelector('.cphex');if(document.activeElement!==x)x.value=c;
    el.querySelectorAll('.cpsws button').forEach(b=>b.toggleAttribute('data-on',b.dataset.c===c));}
  function set(c){if(!inp)return;got=c.toUpperCase();inp.value=c.toLowerCase();inp.dispatchEvent(new Event('input',{bubbles:true}));const f=inp.closest('.cf,.kc');const i=f&&f.querySelector('i');if(i)i.style.background=c;const h=f&&f.querySelector('.hx');if(h)h.textContent=c;}
  function drag(area,fn){area.addEventListener('pointerdown',e=>{e.preventDefault();area.setPointerCapture(e.pointerId);const go=(ev)=>{const r=area.getBoundingClientRect();fn(Math.max(0,Math.min(1,(ev.clientX-r.left)/r.width)),Math.max(0,Math.min(1,(ev.clientY-r.top)/r.height)));paint();set(toHex(H,S,V));};
    go(e);area.onpointermove=go;area.onpointerup=()=>{area.onpointermove=null;};});}
  function build(){el=document.createElement('div');el.className='cpk';el.hidden=true;el.setAttribute('role','dialog');el.setAttribute('aria-label','Choose a colour');
    el.innerHTML='<div class="cpsv"><i></i></div><div class="cphue"><i></i></div><div class="cprow"><span class="cpnow"></span><input type="text" class="cphex" maxlength="7" spellcheck="false" autocomplete="off" aria-label="Colour, as #RRGGBB">'
      +(window.EyeDropper?'<button type="button" class="cpeye" aria-label="Pick a colour from the screen" title="Pick a colour from the screen"><svg viewBox="0 0 24 24"><path d="m14 7 3 3M5 19l1-4 9-9a2.1 2.1 0 0 1 3 3l-9 9-4 1z"/></svg></button>':'')
      +'<button type="button" class="go cpdone">Done</button></div><div class="cpsws">'+SW.map(c=>'<button type="button" data-c="'+c+'" style="background:'+c+'" aria-label="'+c+'"></button>').join('')+'</div>';
    document.body.appendChild(el);
    drag(el.querySelector('.cpsv'),(x,y)=>{S=x;V=1-y;});drag(el.querySelector('.cphue'),(x)=>{H=Math.min(x,.999);});
    el.querySelector('.cphex').oninput=(e)=>{let c=e.target.value.trim();if(c[0]!=='#')c='#'+c;if(ok(c)){[H,S,V]=fromHex(c.toUpperCase());paint();set(c.toUpperCase());}};
    el.querySelector('.cpsws').onclick=(e)=>{const b=e.target.closest('button');if(!b)return;[H,S,V]=fromHex(b.dataset.c);paint();set(b.dataset.c);};
    el.querySelector('.cpdone').onclick=close;
    const eye=el.querySelector('.cpeye');if(eye)eye.onclick=async()=>{try{const r=await new EyeDropper().open();[H,S,V]=fromHex(r.sRGBHex.toUpperCase());paint();set(toHex(H,S,V));}catch(e){}};
    document.addEventListener('pointerdown',(e)=>{if(!el.hidden&&!el.contains(e.target)&&e.target!==inp)close();},true);
    document.addEventListener('keydown',(e)=>{if(!el.hidden&&e.key==='Escape'){e.preventDefault();close();}});
    window.addEventListener('resize',()=>{if(!el.hidden)place();});}
  function place(){const field=inp.closest('.cf,.kc,label')||inp,r=field.getBoundingClientRect();
    if(phone.matches){el.classList.add('sheet');el.style.left=el.style.top='';return;}
    el.classList.remove('sheet');const w=el.offsetWidth,h=el.offsetHeight;
    let x=Math.min(Math.max(12,r.left),innerWidth-w-12),y=r.bottom+8;if(y+h>innerHeight-12&&r.top-h-8>12)y=r.top-h-8;
    el.style.left=x+'px';el.style.top=Math.max(12,Math.min(y,innerHeight-h-12))+'px';}
  function open(i){if(!el)build();if(inp&&inp!==i)close();inp=i;got='';start=(i.value||'#000000').toUpperCase();[H,S,V]=fromHex(start);el.hidden=false;paint();place();}
  function close(){if(!el||el.hidden)return;el.hidden=true;const i=inp;inp=null;/* what was picked, whatever a refresh has put in the field since */if(i&&got)i.value=got.toLowerCase();if(i&&i.value.toUpperCase()!==start)i.dispatchEvent(new Event('change',{bubbles:true}));if(i)i.focus({preventScroll:true});}
  document.addEventListener('click',(e)=>{const t=e.target;if(t instanceof HTMLInputElement&&t.type==='color'){e.preventDefault();if(el&&!el.hidden&&inp===t)close();else open(t);}},true);
  return {open,close,on:()=>!!el&&!el.hidden};
})();
</script></body></html>)HTML";
