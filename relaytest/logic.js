// 계전기 시험소: 보호계전기(27·59·81O·81U) 모델과 시험 판정 (화면과 분리, node --test로 검사)
// 연료전지 발전소 인버터 보호 정정표(KESCO 요구값과 설정값)를 바탕으로 한 연습용 시뮬레이터예요.
// 실제 시험은 해당 설비의 시험 절차서와 기준을 따라야 해요.

export const NOMINAL_V = 190;     // PT 2차 정격(선간) 190V
export const NOMINAL_F = 60;

// ---------- 정정표 ----------
// 도면의 정정표: KESCO 요구(level, time)와 제조사 설정값(set: level, time)
export const SETTINGS = [
  { id: '59-1', fn: '59', name: '과전압 1단(OVR)', unit: '%', dir: 'over', kesco: { level: 110, time: 1 }, set: { level: 110, time: 1 } },
  { id: '59-2', fn: '59', name: '과전압 2단(OVR)', unit: '%', dir: 'over', kesco: { level: 120, time: 0.16 }, set: { level: 120, time: 0.09 } },
  { id: '27-1', fn: '27', name: '저전압 1단(UVR)', unit: '%', dir: 'under', kesco: { level: 88, time: 2 }, set: { level: 88, time: 1.9 } },
  { id: '27-2', fn: '27', name: '저전압 2단(UVR)', unit: '%', dir: 'under', kesco: { level: 50, time: 0.16 }, set: { level: 50, time: 0.09 } },
  { id: '81O', fn: '81O', name: '과주파수(OFR)', unit: 'Hz', dir: 'over', kesco: { level: 60.5, time: 0.16 }, set: { level: 60.5, time: 0.08 } },
  { id: '81U-1', fn: '81U', name: '저주파수(UFR)', unit: 'Hz', dir: 'under', kesco: { level: 57.0, time: 0.16 }, set: { level: 57.0, time: 0.005 } },
  { id: '81U-2', fn: '81U', name: '저주파수 장시간(LUFR)', unit: 'Hz', dir: 'under', kesco: { level: 59.0, time: 300 }, set: { level: 59.3, time: 300 } },
];
export const setting = (id) => SETTINGS.find((s) => s.id === id);
export const isVolt = (s) => s.unit === '%';

// 허용 오차: 동작치 전압 ±1%p(정격 기준), 주파수 ±0.02Hz / 동작시간 ±5% 또는 ±20ms 중 큰 쪽
export const levelTol = (s) => (isVolt(s) ? 1 : 0.02);
export const timeTol = (t) => Math.max(0.02, t * 0.05);
export const INTRINSIC = 0.015;   // 계전기 고유 동작 지연(접점까지)
export const FREQ_BLOCK = 20;     // 주파수 요소 저전압 블록(%)

// ---------- 시험 대상 계전기 ----------
// actual: 실제로 들어 있는 정정(결함이 있으면 정정표와 다르다)
// fault: { kind: 'setting'|'ptRatio'|'tripCircuit', id?, field?, value?, ratio? }
export function makeRelay(mission, rnd = Math.random) {
  const actual = {};
  for (const s of SETTINGS) actual[s.id] = { level: s.set.level, time: s.set.time, err: (rnd() - 0.5) * 0.4 * (isVolt(s) ? 0.5 : 0.02), terr: (rnd() - 0.5) * 0.008 };
  const f = mission.fault;
  if (f && f.kind === 'setting') actual[f.id][f.field] = f.value;
  return { actual, ptGain: f && f.kind === 'ptRatio' ? f.ratio : 1, tripOk: !(f && f.kind === 'tripCircuit'), state: Object.fromEntries(SETTINGS.map((s) => [s.id, { acc: 0, picked: false }])), tripped: null, cbClosed: true, pickedLed: false };
}
// 계전기가 보는 값(PT 비 정정이 틀리면 전압을 잘못 읽는다)
export const seenPercent = (relay, vSec) => (vSec / NOMINAL_V) * 100 * relay.ptGain;
// LCD에 표시되는 1차 전압(정격 primary)
export const lcdPrimary = (relay, vSec, primaryNominal) => (vSec / NOMINAL_V) * primaryNominal * relay.ptGain;

function condition(s, a, vPct, f, picked) {
  const lvl = a.level + a.err, hyst = isVolt(s) ? 2 : 0.05;   // 복귀 히스테리시스
  const x = isVolt(s) ? vPct : f;
  if (s.dir === 'over') return picked ? x > lvl - hyst : x >= lvl;
  return picked ? x < lvl + hyst : x <= lvl;
}
// dt초 진행. 반환: 새 이벤트들 [{ type: 'pickup'|'dropout'|'trip', id, ... }]
export function stepRelay(relay, vSec, f, dt) {
  const ev = [], vPct = seenPercent(relay, vSec);
  let anyPicked = false;
  for (const s of SETTINGS) {
    // 주파수 요소는 전압이 너무 낮으면(20% 미만) 막는다(저전압 블록)
    const a = relay.actual[s.id], st = relay.state[s.id], on = (isVolt(s) || vPct >= FREQ_BLOCK) && condition(s, a, vPct, f, st.picked);
    if (on && !st.picked) { st.picked = true; st.acc = 0; ev.push({ type: 'pickup', id: s.id, v: vPct, f }); }
    if (!on && st.picked) { st.picked = false; st.acc = 0; ev.push({ type: 'dropout', id: s.id }); }
    if (st.picked) {
      anyPicked = true; st.acc += dt;
      if (!relay.tripped && st.acc >= a.time + a.terr + INTRINSIC) {
        relay.tripped = { id: s.id, at: st.acc };
        if (relay.tripOk) relay.cbClosed = false;
        ev.push({ type: 'trip', id: s.id, time: st.acc });
      }
    }
  }
  relay.pickedLed = anyPicked;
  return ev;
}
export function resetRelay(relay) { relay.tripped = null; relay.cbClosed = true; relay.pickedLed = false; for (const k in relay.state) relay.state[k] = { acc: 0, picked: false }; }

// ---------- 판정 ----------
// 측정값이 정정값 허용오차 안이고, KESCO 요구(레벨 같고 시간 이내)를 만족하면 합격
export function judgeLevel(s, measured) {
  if (measured == null) return null;
  const okSet = Math.abs(measured - s.set.level) <= levelTol(s);
  const okKesco = s.dir === 'over' ? measured <= s.kesco.level + levelTol(s) : measured >= s.kesco.level - levelTol(s);
  return { okSet, okKesco, pass: okSet && okKesco };
}
export function judgeTime(s, measured) {
  if (measured == null) return null;
  const okSet = Math.abs(measured - s.set.time - INTRINSIC) <= timeTol(s.set.time);
  const okKesco = measured <= s.kesco.time + timeTol(s.kesco.time);
  return { okSet, okKesco, pass: okSet && okKesco };
}
// 동작시간 시험에 알맞은 고장값: 이 단계는 넘고 다른 단계(더 빠른 단)는 넘지 않는 값
export function goodFaultValue(s) {
  const same = SETTINGS.filter((o) => o.fn === s.fn && o.id !== s.id);
  const step = isVolt(s) ? 5 : 0.3;
  let v = s.dir === 'over' ? s.set.level + step : s.set.level - step;
  for (const o of same) {
    if (s.dir === 'over' && o.set.level > s.set.level && v >= o.set.level) v = (s.set.level + o.set.level) / 2;
    if (s.dir === 'under' && o.set.level < s.set.level && v <= o.set.level) v = (s.set.level + o.set.level) / 2;
  }
  return Math.round(v * 100) / 100;
}

// ---------- 미션 ----------
// rows: 시험 항목 [{ id, kind: 'level'|'time'|'cb'|'lcd' }]
export const MISSIONS = [
  { id: 1, title: '첫 출근: 59 1단 동작치', unit: 'LV-101 인버터 보호', primary: 480, rows: [{ id: '59-1', kind: 'level' }], guide: true, brief: '과전압 1단(110%)이 맞게 동작하는지 전압을 천천히 올려 동작치를 재요.' },
  { id: 2, title: '59 동작시간', unit: 'LV-101 인버터 보호', primary: 480, rows: [{ id: '59-1', kind: 'time' }, { id: '59-2', kind: 'level' }, { id: '59-2', kind: 'time' }], guide: true, brief: '정격에서 고장값으로 한 번에 올려(STEP) 트립까지 걸린 시간을 재요. 1단 시간을 잴 땐 2단이 먼저 동작하지 않게 고장값을 골라야 해요.' },
  { id: 3, title: '27 저전압', unit: 'LV-101 인버터 보호', primary: 480, rows: [{ id: '27-1', kind: 'level' }, { id: '27-1', kind: 'time' }, { id: '27-2', kind: 'level' }, { id: '27-2', kind: 'time' }], brief: '이번엔 전압을 내려요. 27은 정정값 "이하"에서 동작해요.' },
  { id: 4, title: '주파수 81O · 81U', unit: 'LV-101 인버터 보호', primary: 480, rows: [{ id: '81O', kind: 'level' }, { id: '81O', kind: 'time' }, { id: '81U-1', kind: 'level' }, { id: '81U-1', kind: 'time' }], brief: '전압은 정격에 두고 주파수를 바꿔요.' },
  { id: 5, title: '장시간 저주파수(LUFR)', unit: 'LV-101 인버터 보호', primary: 480, rows: [{ id: '81U-2', kind: 'level' }, { id: '81U-2', kind: 'time' }], brief: '59.3Hz에서 300초. 시간 배속(⏩)을 쓰세요. KESCO 요구 레벨(59.0Hz)과 설정값(59.3Hz)이 다른 점도 판정해 봐요.' },
  { id: 6, title: '종합 시험 + 차단기 트립', unit: 'LV-101 인버터 보호', primary: 480, rows: [{ kind: 'lcd' }, { id: '59-2', kind: 'time' }, { id: '27-2', kind: 'time' }, { id: '81U-1', kind: 'time' }, { kind: 'cb' }], brief: '정격 인가 때 LCD 전압이 맞는지, 트립하면 차단기가 실제로 열리는지도 확인해요.' },
  { id: 7, title: '수상한 계전기 ①', unit: 'LV-101 인버터 보호', primary: 480, fault: { kind: 'setting', id: '27-2', field: 'time', value: 0.5 }, rows: [{ id: '27-1', kind: 'time' }, { id: '27-2', kind: 'level' }, { id: '27-2', kind: 'time' }, { kind: 'cb' }], brief: '누군가 설정을 건드렸다는 제보가 있어요. 정정표와 다른 곳을 찾으세요.' },
  { id: 8, title: '수상한 계전기 ②', unit: 'HV-101 수전 계전기', primary: 22900, fault: { kind: 'ptRatio', ratio: 190 / 110 }, rows: [{ kind: 'lcd' }, { id: '59-1', kind: 'level' }, { id: '27-1', kind: 'level' }], brief: '22.9kV 쪽 계전기예요(PT 22.9kV/190V). 정격을 넣었는데 LCD 값이 이상하다면?' },
  { id: 9, title: '수상한 계전기 ③', unit: 'LV-101 인버터 보호', primary: 480, fault: { kind: 'tripCircuit' }, rows: [{ id: '59-2', kind: 'time' }, { id: '81O', kind: 'time' }, { kind: 'cb' }], brief: '계전기는 동작하는데 현장에서 차단기가 안 떨어졌다는 기록이 있어요.' },
  { id: 10, title: '수상한 계전기 ④', unit: 'LV-101 인버터 보호', primary: 480, fault: { kind: 'setting', id: '81U-1', field: 'level', value: 56.5 }, rows: [{ id: '81O', kind: 'level' }, { id: '81U-1', kind: 'level' }, { id: '81U-1', kind: 'time' }, { id: '59-1', kind: 'level' }], brief: '이번엔 어디일까요? 하나도 빠짐없이 확인하세요.' },
];
export const mission = (id) => MISSIONS.find((m) => m.id === id);
export const rowKey = (r) => `${r.kind}:${r.id || ''}`;

// LCD: 정격 인가 때 표시값이 1차 정격과 ±1% 안이면 합격
export const judgeLcd = (m, shown) => (shown == null ? null : { pass: Math.abs(shown / m.primary - 1) <= 0.01 });
export const judgeCb = (opened) => (opened == null ? null : { pass: opened });

// 정답(진짜 합격/불합격)과 플레이어 판정 비교 → 점수
export function grade(m, sheet) {
  let correct = 0, measured = 0;
  const detail = m.rows.map((r) => {
    const rec = sheet[rowKey(r)] || {};
    let truth = null;
    if (r.kind === 'level') truth = judgeLevel(setting(r.id), rec.value);
    else if (r.kind === 'time') truth = judgeTime(setting(r.id), rec.value);
    else if (r.kind === 'lcd') truth = judgeLcd(m, rec.value);
    else truth = judgeCb(rec.value);
    if (truth) measured++;
    const ok = !!truth && rec.verdict != null && rec.verdict === truth.pass;
    if (ok) correct++;
    return { row: r, rec, truth, ok };
  });
  const allPass = detail.every((d) => d.truth && d.truth.pass);
  const score = Math.round((correct / m.rows.length) * 100);
  const stars = score === 100 ? 3 : score >= 70 ? 2 : score > 0 ? 1 : 0;
  return { detail, correct, measured, score, stars, allPass };
}

// ---------- 안전 절차 ----------
export const SAFETY = [
  { id: 'plan', text: '정정표·시험 절차서 확인' },
  { id: 'cb', text: '차단기 상태 확인(시험 중 트립돼도 되는지 협의)' },
  { id: 'tt', text: 'PT 2차 시험단자 개방(활선 PT와 분리)' },
  { id: 'wire', text: '시험기 결선(전압 3상 → 계전기, 트립 접점 → 타이머)' },
  { id: 'restore', text: '시험 후 결선 해체·시험단자 원상 복구' },
];
export const safetyOk = (order) => order.length === SAFETY.length && order.every((id, i) => id === SAFETY[i].id);

// ---------- 계전기 도감(도면 RELAY TABLE) ----------
export const DEX = [
  { no: '27', name: '저전압 계전기', desc: '전압이 정정값 이하로 떨어지면 동작. 계통 정전·사고 때 인버터를 분리해 단독운전을 막아요.' },
  { no: '59', name: '과전압 계전기', desc: '전압이 정정값 이상이면 동작. 계통 전압 상승 때 설비를 보호해요.' },
  { no: '81O', name: '과주파수 계전기', desc: '주파수가 정정값 이상이면 동작.' },
  { no: '81U', name: '저주파수 계전기', desc: '주파수가 정정값 이하면 동작. 짧은 시간 단(57Hz)과 긴 시간 단(59Hz대, 300초)이 있어요.' },
  { no: '50', name: '순시 과전류', desc: '큰 고장 전류에 시간 지연 없이 동작.' },
  { no: '51', name: '반한시 과전류', desc: '과전류가 클수록 빨리 동작(반한시 특성).' },
  { no: '51N/51G', name: '지락 과전류', desc: '중성선·접지 전류로 지락 고장을 검출.' },
  { no: '67N', name: '방향 지락 과전류', desc: '지락 전류의 방향까지 보고 동작.' },
  { no: '60FL', name: 'PT 퓨즈 단선 검출', desc: 'PT 퓨즈가 끊겨 전압이 잘못 들어오면 27이 오동작하지 않게 막아요.' },
  { no: '86', name: '록아웃 계전기', desc: '트립 후 잠가 두어 수동 복귀 전까지 재투입을 막아요.' },
  { no: '78V/LOM', name: '단독운전 방지', desc: '계통이 끊겼는데 발전기가 혼자 돌아가는 것(단독운전)을 검출.' },
];

// ---------- 저장 ----------
export const SAVE_KEY = 'relaytest.save';
export const defaultSave = () => ({ stars: {}, safetyDone: false, sound: true });
export const unlocked = (s, id) => id === 1 || (s.stars[id - 1] || 0) > 0;
export function loadSave(storage) { try { const d = JSON.parse(storage.getItem(SAVE_KEY)); if (d) return { ...defaultSave(), ...d, stars: { ...(d.stars || {}) } }; } catch { /* 새로 */ } return defaultSave(); }
export function storeSave(storage, s) { try { storage.setItem(SAVE_KEY, JSON.stringify(s)); } catch { /* 저장 불가 */ } }
