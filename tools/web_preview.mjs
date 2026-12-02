#!/usr/bin/env node
/*
 * 시계 없이 PC 브라우저에서 web/ 설정 페이지를 보는 미리보기 서버.
 * 정적 파일은 web/에서 주고, /api/...는 메모리 안의 가짜 데이터로 시계 펌웨어와 같은 모양으로 답한다.
 * 올린 파일은 메모리에만 둔다(들어 보기용). 서버를 끄면 처음 상태로 돌아간다.
 * 처음 상태의 usagi 세트는 저장소 assets/sd/clips/usagi의 실제 음원이다.
 * 사용: node tools/web_preview.mjs [포트, 기본 8080]
 */
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { extname, join, normalize } from 'node:path';
import { fileURLToPath } from 'node:url';

const WEB = fileURLToPath(new URL('../web/', import.meta.url));
const ASSETS = fileURLToPath(new URL('../assets/', import.meta.url));
const PORT = Number(process.argv[2] || process.env.PORT || 8080);
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8',
  '.svg': 'image/svg+xml', '.webmanifest': 'application/manifest+json', '.mp3': 'audio/mpeg' };

let nextId = 3;
const alarms = [
  { id: 1, enabled: true, hour: 7, minute: 0, days: 31, pre_minutes: 5, pre_volume: 60, main_volume: 70, label: '출근' },
  { id: 2, enabled: false, hour: 9, minute: 30, days: 96, pre_minutes: 0, pre_volume: 60, main_volume: 60, label: '늦잠' },
];
let settings = { airplay: true, snooze_min: 5, long_press_ms: 2000, auto_stop_min: 15, default_volume: 70, day_brightness: 80,
  night_brightness: 15, night_start_min: 23 * 60, night_end_min: 7 * 60, device_name: 'chiikawatch-1a2b',
  clipset: 'usagi' };
const songs = new Map();   /* /sd/sounds 예비 노래(지금 웹에서는 안 씀) */
/* 세트 이름 → (파일 이름 → 내용). 내용이 null이면 assets/sd/clips/<세트>/<파일>에서 읽는다 */
const clipsets = new Map([['usagi', new Map([['01_u.mp3', null], ['02_na.mp3', null], ['song_usagi_jingle.mp3', null]])]]);

/* 펌웨어 web_sanitize_upload_name과 같은 규칙(간단히): 금지 문자 → '_', 앞뒤 공백·점 제거, .mp3 붙이기 */
function sanitize(raw) {
  let s = raw.replace(/[\\/:*?"<>|\x00-\x1f]/g, '_').trim();
  let base = s.replace(/\.mp3$/i, '').replace(/^[\s.]+|[\s.]+$/g, '');
  if (!base) return null;
  const ext = /\.mp3$/i.test(s) ? s.slice(-4) : '.mp3';
  while (Buffer.byteLength(base + ext) > 63) base = base.slice(0, -1);
  return base + ext;
}

const send = (res, status, body) => {
  res.writeHead(status, { 'Content-Type': 'application/json' });
  res.end(body === undefined ? '' : JSON.stringify(body));
};
const err = (res, status, msg) => send(res, status, { error: msg });
const readBody = (req) => new Promise((resolve) => {
  const parts = [];
  req.on('data', (c) => parts.push(c));
  req.on('end', () => resolve(Buffer.concat(parts)));
});
const SET_RE = /^[a-z0-9_-]{1,31}$/;

async function api(req, res, url) {
  const p = url.pathname;
  const m = req.method;
  const json = async () => { try { return JSON.parse((await readBody(req)).toString() || '{}'); } catch { return null; } };

  if (p === '/api/alarms' && m === 'GET') return send(res, 200, { alarms });
  if (p === '/api/alarms' && m === 'POST') {
    const a = await json();
    if (!a) return err(res, 400, 'bad json');
    const n = { ...a, id: nextId++ };
    alarms.push(n);
    return send(res, 201, n);
  }
  const am = p.match(/^\/api\/alarms\/(\d+)$/);
  if (am) {
    const i = alarms.findIndex((a) => a.id === Number(am[1]));
    if (i < 0) return err(res, 404, 'no such alarm');
    if (m === 'PUT') { const a = await json(); alarms[i] = { ...a, id: alarms[i].id }; return send(res, 200, alarms[i]); }
    if (m === 'DELETE') { alarms.splice(i, 1); return send(res, 204); }
  }
  if (p === '/api/settings' && m === 'GET') return send(res, 200, settings);
  if (p === '/api/settings' && m === 'PUT') {
    const b = await json();
    if (!b) return err(res, 400, 'invalid json');
    if ('clipset' in b && !SET_RE.test(b.clipset)) return err(res, 400, "clipset must be a-z, 0-9, '-', '_' (1-31)");
    settings = { ...settings, ...b };
    return send(res, 200, settings);
  }
  if (p === '/api/time' || p === '/api/wifi') { await readBody(req); return send(res, 204); }
  if (p === '/api/status') {
    return send(res, 200, { time_known: true, now_local: Math.floor(Date.now() / 1000) + 9 * 3600,
      last_sync_utc: Math.floor(Date.now() / 1000) - 3600, wifi_mode: 'sta', wifi_connected: true, wifi_rssi: -52,
      ip: '192.168.0.42', sd_ok: true, sd_total: 8 * 2 ** 30, sd_free: 7.6 * 2 ** 30, fw_version: 'preview', session_active: false });
  }
  if (p === '/api/ota') { await readBody(req); return err(res, 400, '미리보기 서버에서는 업데이트할 수 없어요'); }

  if (p === '/api/sounds' && m === 'GET') {
    return send(res, 200, {
      songs: [...songs].sort().map(([name, size]) => ({ name, size })),
      clipsets: Object.fromEntries([...clipsets].sort().map(([k, v]) => [k, [...v.keys()].sort()])),
    });
  }
  if (p === '/api/sounds' && m === 'POST') {
    const body = await readBody(req);
    const name = sanitize(url.searchParams.get('name') || '');
    const set = url.searchParams.get('set');
    if (!body.length || body.length > 20 * 1024 * 1024) return err(res, 413, 'file must be 1 byte - 20 MB');
    if (!name) return err(res, 400, 'bad file name');
    if (set !== null && !SET_RE.test(set)) return err(res, 400, 'bad clip set name');
    await new Promise((r) => setTimeout(r, 400));   /* 진행 막대가 보이도록 */
    if (set === null) songs.set(name, body.length);
    else {
      const files = clipsets.get(set) || new Map();
      files.set(name, body);
      clipsets.set(set, files);
    }
    return send(res, 201, { name });
  }
  const fm = p.match(/^\/api\/clipsets\/([^/]+)\/(.+)$/);
  if (fm && m === 'GET') {
    const files = clipsets.get(decodeURIComponent(fm[1]));
    const name = decodeURIComponent(fm[2]);
    if (!files || !files.has(name)) return err(res, 404, 'no such file');
    let data = files.get(name);
    if (data === null) data = await readFile(join(ASSETS, 'sd', 'clips', decodeURIComponent(fm[1]), name));
    res.writeHead(200, { 'Content-Type': 'audio/mpeg', 'Cache-Control': 'no-store' });
    return res.end(data);
  }
  const cm = p.match(/^\/api\/clipsets\/(.+)$/);
  if (cm && m === 'DELETE') {
    const set = decodeURIComponent(cm[1]);
    if (!SET_RE.test(set)) return err(res, 400, 'bad clip set name');
    if (!clipsets.delete(set)) return err(res, 404, 'no such clip set');
    return send(res, 204);
  }
  const sm = p.match(/^\/api\/sounds\/(.+?)(\/preview)?$/);
  if (sm) {
    const name = decodeURIComponent(sm[1]);
    if (sm[2] && m === 'POST') return send(res, 202);
    if (m === 'DELETE') {
      const set = url.searchParams.get('set');
      if (set === null) { if (!songs.delete(name)) return err(res, 404, 'no such file'); }
      else {
        const files = clipsets.get(set);
        if (!files || !files.delete(name)) return err(res, 404, 'no such file');
        if (!files.size) clipsets.delete(set);
      }
      return send(res, 204);
    }
  }
  return err(res, 404, 'not found');
}

createServer(async (req, res) => {
  const url = new URL(req.url, 'http://localhost');
  if (url.pathname.startsWith('/api/')) return api(req, res, url);
  /* /__assets/...는 저장소 assets/의 음원(브라우저 자동 시험용) */
  const isAsset = url.pathname.startsWith('/__assets/');
  const root = isAsset ? ASSETS : WEB;
  const path = isAsset ? url.pathname.slice('/__assets/'.length) : url.pathname.slice(1);
  const rel = normalize(path === '' ? 'index.html' : decodeURIComponent(path));
  if (rel.startsWith('..')) return err(res, 400, 'bad path');
  try {
    const data = await readFile(join(root, rel));
    res.writeHead(200, { 'Content-Type': TYPES[extname(rel)] || 'application/octet-stream', 'Cache-Control': 'no-store' });
    res.end(data);
  } catch {
    err(res, 404, 'not found');
  }
}).listen(PORT, () => console.log(`미리보기: http://localhost:${PORT}`));
