'use strict';
/* 치이카와치 설정 페이지. 프레임워크 없이 REST API(/api/...)만 쓴다. */

const $ = (sel, root = document) => root.querySelector(sel);
const $$ = (sel, root = document) => Array.from(root.querySelectorAll(sel));
const DAY_NAMES = ['월', '화', '수', '목', '금', '토', '일'];

let alarms = [];
let sounds = { songs: [], clipsets: {} };
let settings = null;
let editing = null;   // 편집 중인 알람 id(새 알람이면 0)
let toastTimer = 0;

/* ===== 공통 ===== */

function toast(msg, isError = false) {
  const t = $('#toast');
  t.textContent = msg;
  t.classList.toggle('error', isError);
  t.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { t.hidden = true; }, isError ? 4000 : 2000);
}

async function api(method, path, body) {
  const opt = { method, headers: {} };
  if (body !== undefined) {
    opt.headers['Content-Type'] = 'application/json';
    opt.body = JSON.stringify(body);
  }
  const res = await fetch(path, opt);
  const text = await res.text();
  const data = text ? JSON.parse(text) : null;
  if (!res.ok) {
    throw new Error((data && data.error) || `HTTP ${res.status}`);
  }
  return data;
}

function twelve(h, m) {
  const pm = h >= 12;
  const h12 = h % 12 === 0 ? 12 : h % 12;
  return { text: `${h12}:${String(m).padStart(2, '0')}`, ampm: pm ? 'PM' : 'AM' };
}

function daysText(mask) {
  if (mask === 0) return '한 번만';
  if (mask === 127) return '매일';
  if (mask === 31) return '평일';
  if (mask === 96) return '주말';
  return DAY_NAMES.filter((_, i) => mask & (1 << i)).join(' ');
}

/* ===== 탭 ===== */

$$('.tabs button').forEach((b) => b.addEventListener('click', () => {
  $$('.tabs button').forEach((x) => x.classList.toggle('active', x === b));
  $$('.tab').forEach((t) => t.classList.toggle('active', t.id === `tab-${b.dataset.tab}`));
  if (b.dataset.tab === 'sounds') loadSounds();
  if (b.dataset.tab === 'status') loadStatus();
  if (b.dataset.tab === 'settings') fillSettingsForm();
}));

/* ===== 알람 ===== */

function renderAlarms() {
  const list = $('#alarm-list');
  list.innerHTML = '';
  const sorted = [...alarms].sort((a, b) => a.hour * 60 + a.minute - (b.hour * 60 + b.minute));
  sorted.forEach((a) => {
    const t = twelve(a.hour, a.minute);
    const li = document.createElement('li');
    li.className = a.enabled ? '' : 'off';
    li.innerHTML = `
      <div class="alarm-main">
        <div class="alarm-time">${t.text}<small>${t.ampm}</small></div>
        <div class="alarm-sub"></div>
      </div>
      <input type="checkbox" class="switch" aria-label="켜기/끄기">`;
    const sub = [daysText(a.days_mask ?? a.days), a.pre_minutes ? `미리 ${a.pre_minutes}분` : '', a.label]
      .filter(Boolean).join(' · ');
    $('.alarm-sub', li).textContent = sub;
    const sw = $('.switch', li);
    sw.checked = a.enabled;
    sw.addEventListener('change', () => saveAlarm({ ...a, enabled: sw.checked }, a.id));
    $('.alarm-main', li).addEventListener('click', () => openEditor(a));
    list.appendChild(li);
  });
  $('#alarm-empty').hidden = alarms.length > 0;
}

async function loadAlarms() {
  try {
    alarms = (await api('GET', '/api/alarms')).alarms;
    renderAlarms();
  } catch (e) {
    toast(`알람을 불러오지 못했어요: ${e.message}`, true);
  }
}

async function saveAlarm(a, id) {
  const body = {
    id: id || 0, enabled: a.enabled, hour: a.hour, minute: a.minute, days: a.days,
    pre_minutes: a.pre_minutes, pre_volume: a.pre_volume, main_volume: a.main_volume,
    label: a.label || '',
  };
  try {
    if (id) await api('PUT', `/api/alarms/${id}`, body);
    else await api('POST', '/api/alarms', body);
    await loadAlarms();
    return true;
  } catch (e) {
    toast(e.message, true);
    await loadAlarms();
    return false;
  }
}

/* 요일을 고르면 그 요일마다, 하나도 안 고르면 한 번만 울린다 */
function updateDaysHint() {
  const mask = getDays();
  $('#days-hint').textContent = mask === 0 ? '· 요일을 고르지 않으면 한 번만' : `· ${daysText(mask)} 반복`;
  $$('.days button').forEach((b) => b.setAttribute('aria-pressed', String(b.classList.contains('on'))));
}

function setDays(mask) {
  $$('.days button').forEach((b) => b.classList.toggle('on', (mask & (1 << Number(b.dataset.bit))) !== 0));
  updateDaysHint();
}

function getDays() {
  return $$('.days button').reduce((m, b) => (b.classList.contains('on') ? m | (1 << Number(b.dataset.bit)) : m), 0);
}

$$('.days button').forEach((b) => b.addEventListener('click', () => { b.classList.toggle('on'); updateDaysHint(); }));

/* ===== 아래에서 올라오는 시트 ===== */

/* 내려가는 애니메이션이 끝난 뒤 닫는다 */
function closeSheet(dlg) {
  if (!dlg.open || dlg.classList.contains('closing')) return;
  const reduce = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  const reset = () => { dlg.style.transform = ''; dlg.style.transition = ''; };
  if (reduce) { reset(); dlg.close(); return; }
  if (dlg.style.transform) {
    /* 끌어 내리던 중이면 그 자리에서 이어서 내려간다 */
    dlg.style.transition = 'transform .2s ease-in';
    dlg.style.transform = 'translateY(100%)';
    dlg.addEventListener('transitionend', () => { dlg.close(); reset(); }, { once: true });
    return;
  }
  dlg.classList.add('closing');
  dlg.addEventListener('animationend', () => { dlg.classList.remove('closing'); dlg.close(); }, { once: true });
}

$$('dialog.sheet').forEach((dlg) => {
  /* 시트 바깥(어두운 배경)을 누르면 닫기 */
  dlg.addEventListener('click', (e) => {
    if (e.target !== dlg) return;
    const r = dlg.getBoundingClientRect();
    if (e.clientY < r.top || e.clientY > r.bottom || e.clientX < r.left || e.clientX > r.right) closeSheet(dlg);
  });
  /* Esc도 같은 애니메이션으로 */
  dlg.addEventListener('cancel', (e) => { e.preventDefault(); closeSheet(dlg); });
  /* 손잡이·제목 줄을 아래로 끌면 따라 내려가고, 충분히 끌면 닫기 */
  const head = $('.sheet-head', dlg);
  let startY = null;
  head.addEventListener('pointerdown', (e) => {
    startY = e.clientY;
    head.setPointerCapture(e.pointerId);
    dlg.style.transition = 'none';
  });
  head.addEventListener('pointermove', (e) => {
    if (startY === null) return;
    dlg.style.transform = `translateY(${Math.max(0, e.clientY - startY)}px)`;
  });
  const end = (e) => {
    if (startY === null) return;
    const dy = e.clientY - startY;
    startY = null;
    dlg.style.transition = 'transform .2s ease-out';
    if (dy > 90) closeSheet(dlg);
    else dlg.style.transform = '';
  };
  head.addEventListener('pointerup', end);
  head.addEventListener('pointercancel', end);
});

/* ===== 시각 돌림 선택기(시 · 분 · AM/PM) ===== */

const WHEEL_ITEM = 40;   /* 한 칸 높이(px). CSS .wheel-col div와 같아야 한다 */
const WHEEL_PAD = 2;     /* 가운데 칸 위아래로 보이는 칸 수 */

/*
 * 세로로 돌리는 한 줄. loop이면 목록을 여러 번 이어 붙여 끝없이 도는 것처럼 보이게 하고,
 * 멈출 때마다 가운데 묶음으로 조용히 되돌린다.
 */
function makeWheelCol(el, labels, loop, onChange) {
  const len = labels.length;
  const copies = loop ? 9 : 1;
  const mid = Math.floor(copies / 2) * len;
  const pad = `<div class="wheel-pad" style="height:${WHEEL_PAD * WHEEL_ITEM}px"></div>`;
  el.innerHTML = pad + Array.from({ length: len * copies }, (_, i) => `<div>${labels[i % len]}</div>`).join('') + pad;
  const items = $$(':scope > div:not(.wheel-pad)', el);
  let last = -1;
  let settleTimer = 0;

  const index = () => Math.round(el.scrollTop / WHEEL_ITEM);
  const mark = () => {
    const i = Math.min(items.length - 1, Math.max(0, index()));
    if (i === last) return;
    if (last >= 0 && items[last]) items[last].classList.remove('on');
    items[i].classList.add('on');
    last = i;
    if (onChange) onChange(i % len);
  };
  const recenter = () => {
    if (!loop) return;
    const i = index();
    const want = mid + (((i % len) + len) % len);
    if (i !== want) { el.scrollTop = want * WHEEL_ITEM; mark(); }
  };

  el.addEventListener('scroll', () => {
    mark();
    clearTimeout(settleTimer);
    settleTimer = setTimeout(recenter, 150);
  }, { passive: true });
  items.forEach((it, i) => it.addEventListener('click', () => el.scrollTo({ top: i * WHEEL_ITEM, behavior: 'smooth' })));
  el.addEventListener('keydown', (e) => {
    if (e.key !== 'ArrowUp' && e.key !== 'ArrowDown') return;
    e.preventDefault();
    el.scrollTo({ top: (index() + (e.key === 'ArrowDown' ? 1 : -1)) * WHEEL_ITEM, behavior: 'smooth' });
  });

  return {
    get: () => ((index() % len) + len) % len,
    set: (v) => { el.scrollTop = (mid + v) * WHEEL_ITEM; last = -1; mark(); },
  };
}

/* 시·분·AM/PM 세 줄 다이얼. onChange({h, m})는 손으로 돌렸을 때만 부른다(set 중에는 부르지 않음) */
function makeTimeWheel(w, onChange) {
  let setting = false;
  let api = null;
  const changed = () => { if (!setting && api && onChange) onChange(api.get()); };
  const hours = makeWheelCol($('[data-col=h]', w), Array.from({ length: 12 }, (_, i) => String(i + 1)), true, changed);
  const mins = makeWheelCol($('[data-col=m]', w), Array.from({ length: 60 }, (_, i) => String(i).padStart(2, '0')), true, changed);
  const ap = makeWheelCol($('[data-col=ap]', w), ['AM', 'PM'], false, changed);
  api = {
    /* 24시간제 → 1~12시, 분, AM/PM */
    set(h, m) {
      setting = true;
      hours.set(((h % 12) || 12) - 1);
      mins.set(m);
      ap.set(h >= 12 ? 1 : 0);
      setting = false;
    },
    get() {
      const h12 = hours.get() + 1;
      return { h: (h12 % 12) + (ap.get() === 1 ? 12 : 0), m: mins.get() };
    },
  };
  return api;
}

const timeWheel = makeTimeWheel($('#time-wheel'));

/* ===== 누르면 아래로 펼쳐지는 다이얼 줄(왼쪽 이름표, 오른쪽 값), 다시 누르면 접힘 =====
 * toggle 바로 다음 형제가 접히는 칸(.collapse)이고 그 안에 .wheel-col이 있다.
 * values: 고를 수 있는 값들, fmt: 오른쪽에 보일 글, onChange(value): 값이 바뀔 때
 */
const openDials = new Set();   /* 펼쳐진 다이얼의 접기 함수. 한 번에 하나만 펼친다 */

function makeDialRow(toggle, values, fmt, onChange) {
  const box = toggle.nextElementSibling;
  let index = 0;
  const show = (i) => {
    index = i;
    $('.grow-value', toggle).textContent = fmt(values[i]);
    onChange(values[i]);
  };
  const wheel = makeWheelCol($('.wheel-col', box), values.map(String), false, show);
  const setOpen = (open) => {
    if (open) openDials.forEach((closeOther) => closeOther());   /* 다른 다이얼은 접는다 */
    box.classList.toggle('open', open);
    toggle.setAttribute('aria-expanded', String(open));
    if (open) {
      wheel.set(index);   /* 숨겨져 있던 동안 못 잡은 스크롤 위치를 다시 잡는다 */
      openDials.add(close);
    } else {
      openDials.delete(close);
    }
  };
  function close() { setOpen(false); }
  toggle.addEventListener('click', () => setOpen(!box.classList.contains('open')));
  const nearest = (v) => values.reduce((best, x, k) => (Math.abs(x - v) < Math.abs(values[best] - v) ? k : best), 0);
  return {
    /* 값을 넣고 접어 둔다 */
    reset(v) { const k = nearest(Number(v)); setOpen(false); wheel.set(k); show(k); },
  };
}

const range = (from, to, step = 1) => Array.from({ length: Math.round((to - from) / step) + 1 }, (_, k) => from + k * step);

const preMinutes = makeDialRow($('#pre-toggle'), range(0, 60), (v) => (v === 0 ? '없음' : `${v}분 전`),
  (v) => { $('#alarm-form').pre_minutes.value = v; });

/* ===== 볼륨: 두꺼운 막대. 누르거나 끌면 5 단위로 움직이고, 값은 막대 안에 숫자로 보인다 =====
 * 멀리 누르면 한 번에 건너뛰지 않고 5씩 빠르게 따라가며(드드드득), 한 칸마다 숫자가 톡 튀고 막대가 살짝 떨린다.
 */
const VOL_STEP = 5;
const VOL_TICK_MS = 22;   /* 한 칸 따라가는 간격 */

function makeVolume(el) {
  const input = el.closest('form')[el.dataset.for];
  const min = Number(el.dataset.min || 0);   /* 밝기는 5부터(꺼지지 않게) */
  const snap = (v) => Math.min(100, Math.max(min, Math.round(v / VOL_STEP) * VOL_STEP));
  let shown = 0;     /* 지금 보이는 값 */
  let target = 0;    /* 따라갈 값 */
  let timer = 0;

  const draw = (val) => {
    shown = val;
    input.value = val;
    el.style.setProperty('--v', `${val}%`);
    $$('.vol-text', el).forEach((t) => { t.textContent = String(val); });
    el.setAttribute('aria-valuenow', String(val));
  };
  const tick = () => {
    el.classList.remove('tick');
    void el.offsetWidth;            /* 애니메이션을 처음부터 다시 */
    el.classList.add('tick');
    if (navigator.vibrate) navigator.vibrate(4);   /* 지원하는 폰만(아이폰 사파리는 무시) */
  };
  const step = () => {
    if (shown === target) { timer = 0; return; }
    draw(shown + (target > shown ? VOL_STEP : -VOL_STEP));
    tick();
    timer = setTimeout(step, VOL_TICK_MS);
  };
  const go = (v) => {
    target = snap(v);
    if (!timer) step();
  };
  const fromPointer = (e) => {
    const r = el.getBoundingClientRect();
    go(((e.clientX - r.left) / r.width) * 100);
  };
  let dragging = false;
  el.addEventListener('pointerdown', (e) => { dragging = true; el.setPointerCapture(e.pointerId); fromPointer(e); });
  el.addEventListener('pointermove', (e) => { if (dragging) fromPointer(e); });
  el.addEventListener('pointerup', () => { dragging = false; });
  el.addEventListener('pointercancel', () => { dragging = false; });
  el.addEventListener('animationend', () => el.classList.remove('tick'));
  el.addEventListener('keydown', (e) => {
    const d = { ArrowRight: VOL_STEP, ArrowUp: VOL_STEP, ArrowLeft: -VOL_STEP, ArrowDown: -VOL_STEP }[e.key];
    if (d !== undefined) { e.preventDefault(); go(target + d); }
    if (e.key === 'Home') { e.preventDefault(); go(0); }
    if (e.key === 'End') { e.preventDefault(); go(100); }
  });
  return {
    /* 편집 시트를 열 때: 애니메이션 없이 바로 */
    set(v) { clearTimeout(timer); timer = 0; target = snap(v); draw(target); },
  };
}

const volumes = Object.fromEntries($$('#alarm-form .vol').map((el) => [el.dataset.for, makeVolume(el)]));
const brightness = Object.fromEntries($$('#settings-form .vol').map((el) => [el.dataset.for, makeVolume(el)]));

async function openEditor(a) {
  const f = $('#alarm-form');
  const vol = 70;   /* 새 알람 볼륨은 70으로 고정(설정에서 바꾸지 않는다) */
  const cur = a || { enabled: true, hour: 7, minute: 0, days: 31, pre_minutes: 5, pre_volume: vol, main_volume: vol, label: '' };
  editing = a ? a.id : 0;
  $('#editor-title').textContent = a ? '알람 수정' : '새 알람';
  setDays(cur.days);
  f.label.value = cur.label;
  volumes.pre_volume.set(cur.pre_volume);     /* 5 단위로 맞춘다 */
  volumes.main_volume.set(cur.main_volume);
  $('#delete-alarm').hidden = !a;
  $('#editor').showModal();
  /* 보이는 상태에서만 스크롤 위치를 잡을 수 있다 */
  timeWheel.set(cur.hour, cur.minute);
  preMinutes.reset(cur.pre_minutes);
}

$('#add-alarm').addEventListener('click', () => {
  if (alarms.length >= 32) { toast('알람은 32개까지예요', true); return; }
  openEditor(null);
});
$('#cancel-alarm').addEventListener('click', () => closeSheet($('#editor')));

$('#alarm-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const f = ev.target;
  const { h, m } = timeWheel.get();
  const pre = Number(f.pre_minutes.value);
  if (!(pre >= 0 && pre <= 60)) { toast('미리 알림은 0~60분이에요', true); return; }
  const ok = await saveAlarm({
    enabled: editing ? alarms.find((x) => x.id === editing).enabled : true,
    hour: h, minute: m, days: getDays(), pre_minutes: pre,
    pre_volume: Number(f.pre_volume.value), main_volume: Number(f.main_volume.value),
    label: f.label.value.trim(),
  }, editing);
  if (ok) closeSheet($('#editor'));
});

$('#delete-alarm').addEventListener('click', async () => {
  if (!editing || !confirm('이 알람을 지울까요?')) return;
  try {
    await api('DELETE', `/api/alarms/${editing}`);
    closeSheet($('#editor'));
    await loadAlarms();
  } catch (e) { toast(e.message, true); }
});

/* ===== 소리 ===== */

async function loadSounds(quiet = false) {
  try {
    sounds = await api('GET', '/api/sounds');
  } catch (e) {
    sounds = { songs: [], clipsets: {} };
    if (!quiet) toast(`SD카드: ${e.message}`, true);
  }
  renderSounds();
}

/* 테마(클립 세트) 폴더 안 파일 나누기: ① 01_…, ② 02_…, 노래 song_… */
function splitSet(files) {
  return {
    c1: files.find((n) => n.startsWith('01_')) || '',
    c2: files.find((n) => n.startsWith('02_')) || '',
    song: files.find((n) => n.startsWith('song_')) || '',
    clips: files.filter((n) => !n.startsWith('song_')).length,
  };
}

/* 폰에서 들어 보기: 한 번에 하나만 재생한다 */
const player = new Audio();
let playingBtn = null;
function stopPlaying() {
  player.pause();
  if (playingBtn) { playingBtn.classList.remove('playing'); playingBtn.setAttribute('aria-label', playingBtn.dataset.label); }
  playingBtn = null;
}
player.addEventListener('ended', stopPlaying);
player.addEventListener('error', () => { if (playingBtn) toast('소리를 불러오지 못했어요', true); stopPlaying(); });
function togglePlay(btn, url) {
  if (playingBtn === btn) { stopPlaying(); return; }
  stopPlaying();
  player.src = url;
  player.play().catch(() => {});
  playingBtn = btn;
  btn.classList.add('playing');
  btn.setAttribute('aria-label', '멈추기');
}

const openSets = new Set();   /* 펼쳐 둔 세트(목록을 다시 그려도 유지) */

function renderSounds() {
  stopPlaying();
  updateUploadButton();
  const box = $('#clipsets');
  box.innerHTML = '';
  if (!Object.keys(sounds.clipsets).length) {
    box.innerHTML = '<p class="empty">클립 세트가 없어요. 미리 알림은 비프음으로 울려요.</p>';
  } else if (settings && !(settings.clipset in sounds.clipsets)) {
    box.appendChild(Object.assign(document.createElement('p'), {
      className: 'hint warn-text',
      textContent: `이 시계의 세트 "${settings.clipset}" 폴더가 SD카드에 없어요. 미리 알림과 알람은 비프음으로 울려요.`,
    }));
  }
  Object.entries(sounds.clipsets).forEach(([set, files]) => {
    const parts = splitSet(files);
    const inUse = settings && settings.clipset === set;
    const div = document.createElement('div');
    div.className = 'clipset';
    div.classList.toggle('in-use', inUse);
    div.classList.toggle('open', openSets.has(set));
    div.innerHTML = `
      <div class="clipset-head" role="button" tabindex="0" aria-expanded="false">
        <div class="clipset-name"><h3></h3><span class="clipset-count"></span></div>
        <div class="clipset-actions"></div>
      </div>
      <div class="collapse"><div class="collapse-inner"><ul class="clipset-files"></ul></div></div>`;
    $('h3', div).textContent = set;
    $('.clipset-count', div).textContent = `클립 ${parts.clips}개${parts.song ? ' · 노래' : ''}`;
    const actions = $('.clipset-actions', div);
    if (inUse) {
      actions.appendChild(Object.assign(document.createElement('span'), { className: 'badge', textContent: '이 시계' }));
    } else {
      const use = Object.assign(document.createElement('button'), { type: 'button', className: 'btn small', textContent: '이 시계에 쓰기' });
      use.addEventListener('click', (e) => { e.stopPropagation(); useClipset(set); });
      actions.appendChild(use);
    }
    const del = Object.assign(document.createElement('button'), { type: 'button', className: 'btn small danger', textContent: '삭제' });
    del.addEventListener('click', (e) => { e.stopPropagation(); deleteClipset(set, inUse); });
    actions.appendChild(del);

    /* 펼치면 ①·②·노래를 각각 들어 본다 */
    const ul = $('.clipset-files', div);
    [['①', '1초마다 첫 번째', parts.c1], ['②', '1초마다 두 번째', parts.c2], ['♪', '알람 노래', parts.song]].forEach(([no, what, file]) => {
      const li = document.createElement('li');
      /* 파일 이름은 보이지 않는다. 빠진 칸만 "없음" */
      li.innerHTML = '<span class="slot-no"></span><b class="file-what"></b>';
      $('.slot-no', li).textContent = no;
      $('.file-what', li).textContent = what;
      if (!file) li.appendChild(Object.assign(document.createElement('span'), { className: 'file-missing', textContent: '없음' }));
      if (file) {
        const play = Object.assign(document.createElement('button'), { type: 'button', className: 'play' });
        play.dataset.label = `${what} 들어 보기`;
        play.setAttribute('aria-label', play.dataset.label);
        play.addEventListener('click', () => togglePlay(play, `/api/clipsets/${encodeURIComponent(set)}/${encodeURIComponent(file)}`));
        li.appendChild(play);
      }
      ul.appendChild(li);
    });
    const head = $('.clipset-head', div);
    const toggle = () => {
      const open = !div.classList.contains('open');
      div.classList.toggle('open', open);
      head.setAttribute('aria-expanded', String(open));
      if (open) openSets.add(set); else { openSets.delete(set); stopPlaying(); }
    };
    head.setAttribute('aria-expanded', String(openSets.has(set)));
    head.addEventListener('click', toggle);
    head.addEventListener('keydown', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); toggle(); } });
    box.appendChild(div);
  });
}

async function deleteClipset(set, inUse) {
  const warn = inUse ? '\n이 시계가 쓰는 세트라서, 지우면 미리 알림은 비프음으로 울려요.' : '';
  if (!confirm(`"${set}" 세트를 지울까요?${warn}`)) return;
  try {
    await api('DELETE', `/api/clipsets/${encodeURIComponent(set)}`);
    await loadSounds();
  } catch (e) { toast(e.message, true); }
}

/* 파일 하나를 올린다. label은 진행 막대 옆에 보일 글("2/3 노래") */
function upload(file, name, set, label) {
  return new Promise((resolve, reject) => {
    const q = `name=${encodeURIComponent(name)}${set ? `&set=${encodeURIComponent(set)}` : ''}`;
    const xhr = new XMLHttpRequest();
    const bar = $('#progress');
    $('span', bar).textContent = label;
    $('div', bar).style.width = '0';
    xhr.upload.onprogress = (e) => { if (e.lengthComputable) $('div', bar).style.width = `${(e.loaded / e.total) * 100}%`; };
    xhr.onload = () => {
      if (xhr.status >= 200 && xhr.status < 300) {
        /* 서버가 정리한 실제 파일 이름 */
        let saved = name;
        try { saved = JSON.parse(xhr.responseText).name || name; } catch (_) { /* 본문 없음 */ }
        resolve(saved);
      } else {
        let msg = `HTTP ${xhr.status}`;
        try { msg = JSON.parse(xhr.responseText).error || msg; } catch (_) { /* 본문이 JSON이 아님 */ }
        reject(new Error(msg));
      }
    };
    xhr.onerror = () => reject(new Error('연결이 끊겼어요'));
    xhr.open('POST', `/api/sounds?${q}`);
    xhr.setRequestHeader('Content-Type', 'application/octet-stream');
    xhr.send(file);
  });
}

/* ===== 소리 올리기(클립 ①②, 노래 세 칸을 한 번에) ===== */

const MAX_UPLOAD = 20 * 1024 * 1024;
const slotFiles = { 1: null, 2: null, song: null };
let uploading = false;
const SLOT_HINT = {};
const fmtSize = (b) => (b >= 1048576 ? `${(b / 1048576).toFixed(1)}MB` : `${Math.max(1, Math.round(b / 1024))}KB`);

/* 클립은 1초에서 잘리므로 길이를 미리 알려 준다. 읽지 못하면 null */
function audioSeconds(file) {
  return new Promise((resolve) => {
    const url = URL.createObjectURL(file);
    const a = new Audio();
    const done = (v) => { URL.revokeObjectURL(url); resolve(v); };
    a.preload = 'metadata';
    a.onloadedmetadata = () => done(Number.isFinite(a.duration) ? a.duration : null);
    a.onerror = () => done(null);
    setTimeout(() => done(null), 3000);
    a.src = url;
  });
}

function updateUploadButton() {
  const form = $('#upload-form');
  const all = Object.values(slotFiles).every(Boolean);   /* 클립 ①·②와 노래, 세 칸 모두 있어야 올린다 */
  const dup = form.set.value.trim() in sounds.clipsets;  /* 같은 이름 세트는 올릴 수 없다(지우고 다시) */
  $('#set-dup').hidden = !dup;
  form.set.classList.toggle('invalid', dup);
  $('button[type=submit]', form).disabled = uploading || !all || dup;
  form.set.required = true;
}

async function setSlot(el, file) {
  const key = el.dataset.slot;
  /* 칸 높이가 변하지 않도록 파일 정보는 둘째 줄 한 줄에만 쓴다(넘치면 말줄임) */
  const info = $('.slot-file', el);
  if (!(key in SLOT_HINT)) SLOT_HINT[key] = info.textContent;
  slotFiles[key] = file;
  el.classList.toggle('filled', Boolean(file));
  el.classList.remove('warn');
  /* 비어 있으면 "고르기", 고른 뒤에는 "삭제"(지우고 다시 고른다) */
  const btn = $('label.btn', el);
  btn.firstChild.textContent = file ? '삭제' : '고르기';
  btn.classList.toggle('danger', Boolean(file));
  updateUploadButton();
  if (!file) {
    info.textContent = SLOT_HINT[key];
    return;
  }
  /* 파일 이름은 보이지 않고 길이·크기만 */
  info.textContent = fmtSize(file.size);
  const sec = await audioSeconds(file);
  if (slotFiles[key] !== file || sec === null) return;   /* 그사이 바뀌었거나 길이를 못 읽음 */
  const len = sec >= 60 ? `${Math.floor(sec / 60)}분 ${String(Math.round(sec % 60)).padStart(2, '0')}초` : `${sec.toFixed(sec < 10 ? 2 : 0)}초`;
  info.textContent = `${len} · ${fmtSize(file.size)}`;
  if (key !== 'song' && sec > 1) { el.classList.add('warn'); info.textContent = `1초 넘음 · ${sec.toFixed(1)}초`; }
}

$('#upload-form').set.addEventListener('input', updateUploadButton);

$$('#upload-form .slot').forEach((el) => {
  const input = $('input[type=file]', el);
  input.addEventListener('change', () => {
    const file = input.files[0];
    input.value = '';
    if (!file) return;
    if (!/\.mp3$/i.test(file.name)) { toast('MP3 파일만 올릴 수 있어요', true); return; }
    if (file.size > MAX_UPLOAD) { toast(`${file.name}: 20MB보다 커요`, true); return; }
    setSlot(el, file);
  });
  /* 고른 상태에서는 파일 창을 열지 않고 칸을 비운다 */
  $('label.btn', el).addEventListener('click', (e) => {
    if (slotFiles[el.dataset.slot]) { e.preventDefault(); setSlot(el, null); }
  });
});

/* 세트 폴더 안 이름: ① 01_, ② 02_ (시계는 이름 순서대로 튼다), 노래 song_ */
const PREFIX = { 1: '01_', 2: '02_', song: 'song_' };

$('#upload-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const form = ev.target;
  const set = form.set.value.trim();
  if (!Object.values(slotFiles).every(Boolean)) return;
  if (!/^[a-z0-9_-]{1,31}$/.test(set)) {
    toast('세트 이름은 영문 소문자·숫자·-·_ 로 써 주세요', true);
    form.set.focus();
    return;
  }
  if (set in sounds.clipsets) { updateUploadButton(); return; }

  const jobs = [['1', '클립 ①'], ['2', '클립 ②'], ['song', '노래']].map(([key, what]) => (
    { key, what, file: slotFiles[key], name: PREFIX[key] + slotFiles[key].name }));

  uploading = true;
  updateUploadButton();
  $('#progress').hidden = false;
  let done = 0;
  try {
    for (const j of jobs) {
      await upload(j.file, j.name, set, `${done + 1}/${jobs.length} ${j.what}`);
      setSlot($(`#upload-form .slot[data-slot="${j.key}"]`), null);
      done++;
    }
  } catch (e) {
    toast(`${done}/${jobs.length}개 올린 뒤 멈췄어요: ${e.message}`, true);
  } finally {
    uploading = false;
    updateUploadButton();
    $('#progress').hidden = true;
    await loadSounds(true);
  }
});

/* ===== 설정 ===== */

const minToTime = (m) => `${String(Math.floor(m / 60)).padStart(2, '0')}:${String(m % 60).padStart(2, '0')}`;
const timeToMin = (t) => { const [h, m] = t.split(':').map(Number); return h * 60 + m; };

/*
 * 글자의 보이는 획을 버튼 위아래 가운데에 놓는다(글꼴 상자 기준이면 소문자만 있는 글은 위가 넓어 보인다).
 * 기준은 "획 맨 위 ~ 기준선"이다. g·p·y처럼 기준선 아래로 내려가는 꼬리는 빼야 글이 위로 떠 보이지 않는다.
 */
function centerInk(el) {
  const ink = $('.ink', el);
  if (!ink || el.hidden) return;
  ink.style.transform = '';
  const cs = getComputedStyle(ink);
  const ctx = document.createElement('canvas').getContext('2d');
  ctx.font = `${cs.fontWeight} ${cs.fontSize} ${cs.fontFamily}`;
  const m = ctx.measureText(ink.textContent);
  const probe = Object.assign(document.createElement('span'), { style: 'display:inline-block;width:0;height:0' });
  ink.appendChild(probe);
  const baseline = probe.getBoundingClientRect().bottom;
  probe.remove();
  const r = el.getBoundingClientRect();
  const top = baseline - m.actualBoundingBoxAscent - r.top;
  const bottom = r.bottom - baseline;
  const shift = Math.round(((top - bottom) / 2) * 2) / 2;   /* 0.5px 단위 */
  if (shift) ink.style.transform = `translateY(${-shift}px)`;
}

/*
 * 글자만 보이는 선택: 지금 값만 보이고, 누르면 둥근 상자가 아래로 늘어나며 다른 값이 나온다.
 * el 안의 button[data-value]가 선택지다. 고르면 onPick(value)
 */
function makePick(el, onPick) {
  const items = $$('button', el);
  items.forEach((b) => b.setAttribute('role', 'option'));
  el.setAttribute('role', 'listbox');
  el.setAttribute('aria-labelledby', el.dataset.label);
  const close = () => { el.classList.remove('open'); };
  items.forEach((b) => b.addEventListener('click', (e) => {
    e.stopPropagation();
    if (!el.classList.contains('open')) {   /* 닫혀 있으면 지금 값을 눌러 연다 */
      $$('.pick.open').forEach((p) => p.classList.remove('open'));
      el.classList.add('open');
      return;
    }
    close();
    onPick(b.dataset.value);
  }));
  document.addEventListener('click', close);
  el.addEventListener('keydown', (e) => { if (e.key === 'Escape') close(); });
  return {
    set(v) {
      items.forEach((b) => {
        const on = b.dataset.value === v;
        b.classList.toggle('on', on);
        b.setAttribute('aria-selected', String(on));
      });
    },
  };
}

/* 색 테마(우사기·모몽가). 클립 세트와 관계없이 설정 탭에서 고르고, 이 폰(브라우저)에만 기억한다 */
const THEMES = ['usagi', 'momonga'];
function applyTheme(theme) {
  const root = document.documentElement;
  const t = THEMES.includes(theme) ? theme : 'usagi';
  if (t === 'usagi') delete root.dataset.theme;   /* 우사기가 기본 색 */
  else root.dataset.theme = t;
  try { if (t === 'usagi') localStorage.removeItem('theme'); else localStorage.setItem('theme', t); } catch (_) { /* 저장소 없음 */ }
  themePick.set(t);
  updateBarColor();
}

/* 아이폰 주소창 색을 지금 바탕색에 맞춘다 */
function updateBarColor() {
  const meta = document.querySelector('meta[name=theme-color]');
  if (meta) meta.content = getComputedStyle(document.documentElement).getPropertyValue('--bg').trim();
}

/* 화면: 자동(폰 설정을 따름)·밝게·어둡게. 시계에 저장하지 않고 이 폰(브라우저)에만 기억한다 */
function applyMode(mode) {
  const root = document.documentElement;
  if (mode === 'light' || mode === 'dark') root.dataset.mode = mode;
  else delete root.dataset.mode;
  try { if (root.dataset.mode) localStorage.setItem('mode', mode); else localStorage.removeItem('mode'); } catch (_) { /* 저장소 없음 */ }
  modePick.set(root.dataset.mode || 'auto');
  updateBarColor();
}

const themePick = makePick($('#theme-pick'), applyTheme);
const modePick = makePick($('#mode-pick'), applyMode);
applyTheme(document.documentElement.dataset.theme || 'usagi');
applyMode(document.documentElement.dataset.mode || 'auto');
window.matchMedia('(prefers-color-scheme: dark)').addEventListener('change', updateBarColor);

function renderNick() {
  const b = $('#nick');
  b.hidden = !settings;
  if (!settings) return;
  b.innerHTML = '<span class="ink"></span>';
  $('.ink', b).textContent = settings.clipset;
  centerInk(b);
}

if (document.fonts) document.fonts.ready.then(() => centerInk($('#nick')));

$('#nick').addEventListener('click', () => $('.tabs button[data-tab=sounds]').click());

async function useClipset(set) {
  try {
    settings = await api('PUT', '/api/settings', { clipset: set });
    renderNick();
    renderSounds();
  } catch (e) { toast(e.message, true); }
}

/* 설정 탭의 다이얼 줄 */
const settingDials = (() => {
  const f = $('#settings-form');
  const dial = (name, values, unit) => makeDialRow($(`[data-dial=${name}]`, f), values, (v) => `${v}${unit}`,
    (v) => { f[name].value = v; });
  return {
    snooze_min: dial('snooze_min', range(1, 30), '분'),
    long_press_s: dial('long_press_s', range(1, 5, 0.5), '초'),
    auto_stop_min: dial('auto_stop_min', range(1, 60), '분'),
  };
})();

/* 야간: 한 줄에 "시작 ~ 끝". 한쪽을 누르면 아래 다이얼이 그쪽 시각을 고치고, 다른 쪽을 누르면 그쪽으로 바뀐다.
 * 같은 쪽을 다시 누르면 접힌다. 다른 다이얼과 함께 펼쳐지지 않는다 */
const night = (() => {
  const f = $('#settings-form');
  const box = $('#night-box');
  const btns = { start: $('.night-btn[data-end=start]', f), end: $('.night-btn[data-end=end]', f) };
  const input = { start: f.night_start, end: f.night_end };
  let active = null;
  const label = (hhmm) => {
    const [hh, mm] = hhmm.split(':').map(Number);
    return `${hh < 12 ? '오전' : '오후'} ${(hh % 12) || 12}:${String(mm).padStart(2, '0')}`;
  };
  const show = () => { Object.keys(btns).forEach((k) => { btns[k].textContent = label(input[k].value || '00:00'); }); };
  const wheel = makeTimeWheel($('#night-wheel'), ({ h, m }) => {
    if (!active) return;
    input[active].value = minToTime(h * 60 + m);
    show();
  });
  const close = () => { setActive(null); };
  function setActive(which) {
    if (which) openDials.forEach((closeOther) => { if (closeOther !== close) closeOther(); });
    active = which;
    box.classList.toggle('open', Boolean(which));
    Object.keys(btns).forEach((k) => {
      btns[k].classList.toggle('active', k === which);
      btns[k].setAttribute('aria-expanded', String(k === which));
    });
    if (which) {
      const [hh, mm] = input[which].value.split(':').map(Number);
      wheel.set(hh, mm);
      openDials.add(close);
    } else {
      openDials.delete(close);
    }
  }
  Object.keys(btns).forEach((k) => btns[k].addEventListener('click', () => setActive(active === k ? null : k)));
  return {
    reset(startMin, endMin) { input.start.value = minToTime(startMin); input.end.value = minToTime(endMin); close(); show(); },
  };
})();

/* 설정 값을 화면 칸에 넣는다(설정 탭이 보일 때 다시 불러 다이얼 위치를 맞춘다) */
function fillSettingsForm() {
  if (!settings) return;
  const f = $('#settings-form');
  settingDials.snooze_min.reset(settings.snooze_min);
  settingDials.long_press_s.reset(settings.long_press_ms / 1000);
  settingDials.auto_stop_min.reset(settings.auto_stop_min);
  brightness.day_brightness.set(settings.day_brightness);
  brightness.night_brightness.set(settings.night_brightness);
  night.reset(settings.night_start_min, settings.night_end_min);
  f.device_name.value = settings.device_name;
  f.airplay.checked = settings.airplay !== false;
}

async function loadSettings() {
  try {
    settings = await api('GET', '/api/settings');
    fillSettingsForm();
    renderNick();
  } catch (e) {
    toast(`설정을 불러오지 못했어요: ${e.message}`, true);
  }
}

$('#settings-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const f = ev.target;
  const body = {
    snooze_min: Number(f.snooze_min.value),
    long_press_ms: Math.round(Number(f.long_press_s.value) * 1000),
    auto_stop_min: Number(f.auto_stop_min.value),
    day_brightness: Number(f.day_brightness.value),
    night_brightness: Number(f.night_brightness.value),
    night_start_min: timeToMin(f.night_start.value),
    night_end_min: timeToMin(f.night_end.value),
    device_name: f.device_name.value.trim(),
    airplay: f.airplay.checked,
  };
  try {
    const before = settings && settings.device_name;
    settings = await api('PUT', '/api/settings', body);
    /* 저장 성공 알림은 띄우지 않는다. 주소가 바뀌면 다시 접속해야 하므로 그것만 알린다 */
    if (before && before !== settings.device_name) toast(`새 주소: ${settings.device_name}.local`);
  } catch (e) {
    toast(e.message, true);
    loadSettings();
  }
});

$('#sync-time').addEventListener('click', async () => {
  try {
    await api('POST', '/api/time', { utc: Math.floor(Date.now() / 1000) });
    await loadStatus();   /* 바뀐 시계 시각을 바로 보여 준다 */
  } catch (e) { toast(e.message, true); }
});

$('#wifi-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const f = ev.target;
  try {
    await api('POST', '/api/wifi', { ssid: f.ssid.value, pass: f.pass.value });
    f.pass.value = '';
    toast('시계가 새 Wi-Fi로 옮겨 가요. 이 페이지 연결이 끊길 수 있어요');
  } catch (e) { toast(e.message, true); }
});

/* ===== 상태 ===== */

async function loadStatus() {
  try {
    const s = await api('GET', '/api/status');
    const fmt = (sec) => (sec ? new Date(sec * 1000).toLocaleString('ko-KR') : '없음');
    const rows = [
      ['시계 시각', s.time_known ? new Date((s.now_local - 9 * 3600) * 1000).toLocaleString('ko-KR') : '모름'],
      ['마지막 시간 동기화', fmt(s.last_sync_utc)],
      ['Wi-Fi', s.wifi_connected ? `연결됨 (${s.wifi_rssi} dBm)` : s.wifi_mode],
      ['IP', s.ip || '-'],
      ['SD카드', s.sd_ok ? `${(s.sd_free / 1073741824).toFixed(1)} / ${(s.sd_total / 1073741824).toFixed(1)} GB 남음` : '없음'],
      ['펌웨어', s.fw_version],
    ];
    const dl = $('#status');
    dl.innerHTML = '';
    rows.forEach(([k, v]) => {
      dl.appendChild(Object.assign(document.createElement('dt'), { textContent: k }));
      dl.appendChild(Object.assign(document.createElement('dd'), { textContent: v }));
    });
  } catch (e) { toast(e.message, true); }
}

$('#fw-file').addEventListener('change', async (ev) => {
  const file = ev.target.files[0];
  ev.target.value = '';
  if (!file || !confirm(`${file.name}(${(file.size / 1048576).toFixed(1)}MB)로 업데이트할까요?`)) return;
  try {
    const res = await fetch('/api/ota', { method: 'POST', body: file, headers: { 'Content-Type': 'application/octet-stream' } });
    const data = await res.json();
    if (!res.ok) throw new Error(data.error);
    toast('시계가 다시 켜져요');
  } catch (e) { toast(e.message, true); }
});

loadSettings().then(loadAlarms);
