import test from 'node:test';
import assert from 'node:assert/strict';
import { createClipboardHarness, createFakeClock, deferred } from './clipboard-harness.mjs';
import { createInputHarness } from './input-harness.mjs';

const settle = () => new Promise((resolve) => setImmediate(resolve));

function connectInput(h) {
  const viewer = createInputHarness({ onBeforePaste: h.transfer.syncClipboardBeforePaste });
  // The input harness installs a new document; keep the transfer UI reachable.
  for (const [id, el] of h.els) viewer.elements.set(id, el);
  return viewer;
}

const ok = { ok: true, status: 200, text: async () => '{}' };

test('stalled clipboard POST releases queued input without sending a late paste or repeat', async (t) => {
  const clock = createFakeClock();
  t.after(clock.restore);
  const h = createClipboardHarness();
  const { input, sent, dispatchKey } = connectInput(h);
  h.setLocalText('local');
  const gate = deferred();
  h.setFetchHandler(() => gate.promise);
  dispatchKey('keydown', { code: 'ControlLeft', ctrlKey: true });
  dispatchKey('keydown', { code: 'KeyV', ctrlKey: true });
  dispatchKey('keydown', { code: 'KeyV', ctrlKey: true, repeat: true });
  dispatchKey('keyup', { code: 'KeyV', ctrlKey: true });
  dispatchKey('keyup', { code: 'ControlLeft' });
  input.keyTap('KeyA');
  await clock.advance(100);
  await settle();
  assert.equal(h.fetchCalls.length, 1);
  assert.deepEqual(sent.map((e) => e.code), ['ControlLeft']);
  await clock.advance(5000);
  await settle();
  assert.deepEqual(sent.map((e) => [e.code, e.action]), [
    ['ControlLeft', 'down'], ['ControlLeft', 'up'], ['KeyA', 'down'], ['KeyA', 'up'],
  ]);
  assert.equal(h.fetchCalls[0].signal.aborted, true);
  h.setFetchHandler(async () => ok);
  input.keyCombo('ControlLeft', 'KeyV');
  await settle();
  assert.equal(h.fetchCalls.length, 2);
  gate.resolve(ok);
  await settle();
  assert.deepEqual(sent.slice(4).map((e) => e.code), ['ControlLeft', 'KeyV', 'KeyV', 'ControlLeft']);
});

test('a delayed clipboard read cannot post after releaseAll or timeout', async (t) => {
  const clock = createFakeClock();
  t.after(clock.restore);
  for (const release of [true, false]) {
    const gate = deferred();
    const h = createClipboardHarness({ clipboard: { readText: () => gate.promise } });
    const { input, sent } = connectInput(h);
    input.keyCombo('MetaLeft', 'KeyV');
    await settle();
    if (release) input.releaseAll();
    input.keyTap('KeyB');
    await clock.advance(5000);
    await settle();
    gate.resolve('late');
    await settle();
    assert.equal(h.fetchCalls.length, 0);
    assert.deepEqual(sent.map((e) => e.code), ['KeyB', 'KeyB']);
  }
});

test('a stalled paste upload aborts the batch without committing a partial clipboard', async (t) => {
  const clock = createFakeClock();
  t.after(clock.restore);
  const h = createClipboardHarness();
  let aborted = false;
  let lateLoad;
  h.setXhrHandler((record, complete, xhr) => {
    lateLoad = complete;
    const abort = xhr.abort.bind(xhr);
    xhr.abort = () => { aborted = true; abort(); };
  });
  const files = ['a', 'b'].map((name) => new File(['data'], name));
  const result = h.transfer.syncClipboardBeforePaste({ kind: 'files', files });
  await settle();
  assert.equal(h.xhrCalls.length, 1);
  await clock.advance(5000);
  assert.equal(aborted, false);
  await clock.advance(25000);
  assert.equal(aborted, true);
  assert.equal(await result, false);
  lateLoad();
  await settle();
  assert.equal(h.xhrCalls.length, 1);
  assert.equal(h.fetchCalls.length, 0);
});

test('session reset cancels a paste and allows identical text to sync to the next host', async (t) => {
  const clock = createFakeClock();
  t.after(clock.restore);
  const h = createClipboardHarness();
  h.setLocalText('same');
  assert.equal(await h.transfer.syncClipboardBeforePaste(), true);
  const gate = deferred();
  h.setFetchHandler(() => gate.promise);
  h.setLocalText('pending');
  const pending = h.transfer.syncClipboardBeforePaste();
  await settle();
  h.transfer.resetSession();
  assert.equal(h.fetchCalls[1].signal?.aborted, true);
  h.setSession({ id: 'B' });
  h.setLocalText('same');
  h.setFetchHandler(async () => ok);
  assert.equal(await pending, false);
  assert.equal(await h.transfer.syncClipboardBeforePaste(), true);
  assert.equal(h.fetchCalls.length, 3);
  gate.resolve(ok);
});

test('file clipboard commit shares the batch deadline and a cancelled commit can be retried', async (t) => {
  const clock = createFakeClock();
  t.after(clock.restore);
  const h = createClipboardHarness();
  const gate = deferred();
  h.setFetchHandler(() => gate.promise);
  const payload = { kind: 'files', files: [new File(['data'], 'data.txt')] };
  const pending = h.transfer.syncClipboardBeforePaste(payload);
  await settle();
  assert.equal(h.fetchCalls[0].body.files.length, 1);
  await clock.advance(30000);
  assert.equal(h.fetchCalls[0].signal?.aborted, true);
  assert.equal(await pending, false);
  h.setFetchHandler(async () => ok);
  assert.equal(await h.transfer.syncClipboardBeforePaste(payload), true);
  assert.equal(h.fetchCalls.length, 2);
  gate.resolve(ok);
});
