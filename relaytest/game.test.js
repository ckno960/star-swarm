import test from 'node:test';
import assert from 'node:assert/strict';
import * as L from './logic.js';

const exact = () => 0.5;   // 오차 없는 계전기
const relayFor = (id) => L.makeRelay(L.mission(id), exact);
// 일정한 값을 넣고 트립까지 시간 재기
function timeTo(relay, vSec, f, max = 400, dt = 0.001) {
  for (let t = 0; t < max; t += dt) { const ev = L.stepRelay(relay, vSec, f, dt); if (ev.some((e) => e.type === 'trip')) return t + dt; }
  return null;
}
// 천천히 올리거나 내려 동작치 찾기
function rampTo(relay, start, step, kind, f0 = 60) {
  let v = start, f = f0;
  for (let i = 0; i < 20000; i++) {
    const ev = L.stepRelay(relay, kind === 'v' ? v : L.NOMINAL_V, kind === 'v' ? 60 : f, 0.01);
    const pk = ev.find((e) => e.type === 'pickup');
    if (pk) return kind === 'v' ? (v / L.NOMINAL_V) * 100 : f;
    if (kind === 'v') v += step; else f += step;
  }
  return null;
}

test('the drawing settings meet KESCO requirements', () => {
  for (const s of L.SETTINGS) {
    assert.ok(s.set.time <= s.kesco.time, s.id);
    assert.equal(L.judgeTime(s, s.set.time + L.INTRINSIC).pass, s.id === '81U-2' ? true : true);
  }
  // LUFR: 설정 59.3Hz는 KESCO 59.0Hz보다 빨리(높은 주파수에서) 동작 → 더 엄격, 합격
  assert.equal(L.judgeLevel(L.setting('81U-2'), 59.3).pass, true);
});

test('pickup tests: 59 at 110%, 27 at 88%, 81O at 60.5Hz, 81U at 57Hz', () => {
  assert.ok(Math.abs(rampTo(relayFor(1), 190, 0.02, 'v') - 110) < 0.1);
  assert.ok(Math.abs(rampTo(relayFor(1), 190, -0.02, 'v') - 88) < 0.1);
  assert.ok(Math.abs(rampTo(relayFor(1), 0, 0.001, 'f', 60) - 60.5) < 0.01);
  const r = relayFor(1);
  // 81U: 59.3(LUFR)이 먼저 픽업되므로 57Hz 단은 따로 확인
  let f = 60, got = null;
  for (let i = 0; i < 4000 && !got; i++) { const ev = L.stepRelay(r, 190, f, 0.01); const e = ev.find((x) => x.type === 'pickup' && x.id === '81U-1'); if (e) got = f; f -= 0.001; }
  assert.ok(Math.abs(got - 57) < 0.01);
});

test('time tests: definite time plus contact delay, faster stage wins when overshooting', () => {
  const s1 = L.setting('59-1');
  const v1 = (L.goodFaultValue(s1) / 100) * L.NOMINAL_V;
  assert.equal(L.goodFaultValue(s1), 115);
  const t1 = timeTo(relayFor(1), v1, 60);
  assert.ok(Math.abs(t1 - 1.015) < 0.01, `${t1}`);
  assert.equal(L.judgeTime(s1, t1).pass, true);
  const r = relayFor(1), t2 = timeTo(r, 1.25 * 190, 60);
  assert.equal(r.tripped.id, '59-2'); assert.ok(t2 < 0.12);
  assert.equal(L.goodFaultValue(L.setting('27-1')), 83);
  assert.equal(L.goodFaultValue(L.setting('27-2')), 45);
  assert.equal(L.goodFaultValue(L.setting('81U-2')), 59);
  const lu = relayFor(5), tl = timeTo(lu, 190, 59.0, 400, 0.01);
  assert.ok(Math.abs(tl - 300) < 0.1);
});

test('dropout: relay resets below pickup with hysteresis, no trip on a short excursion', () => {
  const r = relayFor(1);
  for (let i = 0; i < 50; i++) L.stepRelay(r, 1.15 * 190, 60, 0.01);   // 0.5초
  assert.equal(r.state['59-1'].picked, true);
  const ev = L.stepRelay(r, 1.0 * 190, 60, 0.01);
  assert.ok(ev.some((e) => e.type === 'dropout'));
  assert.equal(r.tripped, null);
});

test('judging: tolerance on setting, KESCO limit, LCD and breaker', () => {
  const s = L.setting('27-2');
  assert.equal(L.judgeTime(s, 0.105).pass, true);
  const slow = L.judgeTime(s, 0.515);
  assert.equal(slow.pass, false); assert.equal(slow.okKesco, false);
  assert.equal(L.judgeLevel(L.setting('59-1'), 110.6).pass, true);
  assert.equal(L.judgeLevel(L.setting('59-1'), 112).pass, false);
  assert.equal(L.judgeLcd(L.mission(6), 480).pass, true);
  assert.equal(L.judgeLcd(L.mission(8), 22900 * 190 / 110).pass, false);
  assert.equal(L.judgeCb(false).pass, false);
});

test('faults: wrong time, wrong PT ratio, open trip circuit, wrong 81U level', () => {
  const m7 = relayFor(7), t = timeTo(m7, 0.45 * 190, 60);
  assert.ok(Math.abs(t - 0.515) < 0.01); assert.equal(L.judgeTime(L.setting('27-2'), t).pass, false);
  const m8 = relayFor(8);
  assert.ok(L.lcdPrimary(m8, 190, 22900) > 39000);
  assert.ok(rampTo(m8, 100, 0.02, 'v') < 70, 'PT ratio wrong: trips far too early');
  const m9 = relayFor(9); timeTo(m9, 1.25 * 190, 60);
  assert.ok(m9.tripped); assert.equal(m9.cbClosed, true);
  const m10 = relayFor(10); let f = 58, got = null;
  for (let i = 0; i < 4000 && !got; i++) { const e = L.stepRelay(m10, 190, f, 0.01).find((x) => x.type === 'pickup' && x.id === '81U-1'); if (e) got = f; f -= 0.001; }
  assert.ok(Math.abs(got - 56.5) < 0.01); assert.equal(L.judgeLevel(L.setting('81U-1'), got).pass, false);
});

test('frequency elements are blocked at very low voltage', () => {
  const r = relayFor(1);
  for (let i = 0; i < 100; i++) L.stepRelay(r, 0.1 * 190, 50, 0.01);
  assert.ok(r.tripped && r.tripped.id.startsWith('27'), 'only undervoltage trips');
});

test('grading, safety order and unlocking', () => {
  const m = L.mission(7);
  const sheet = { 'time:27-1': { value: 1.915, verdict: true }, 'level:27-2': { value: 50.1, verdict: true }, 'time:27-2': { value: 0.515, verdict: false }, 'cb:': { value: true, verdict: true } };
  const g = L.grade(m, sheet);
  assert.equal(g.score, 100); assert.equal(g.stars, 3); assert.equal(g.allPass, false);
  sheet['time:27-2'].verdict = true;
  assert.equal(L.grade(m, sheet).stars, 2);
  assert.equal(L.safetyOk(L.SAFETY.map((x) => x.id)), true);
  assert.equal(L.safetyOk(['tt', 'plan', 'cb', 'wire', 'restore']), false);
  const sv = L.defaultSave(); assert.equal(L.unlocked(sv, 2), false); sv.stars[1] = 1; assert.equal(L.unlocked(sv, 2), true);
});
