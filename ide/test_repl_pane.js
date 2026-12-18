// test_repl_pane.js - the REPL pane's session (ide.js, replSend and
// replSession) against a fake WebSocket that answers like the tau REPL: each
// prompt, then the echo of the line it reads, then the output.
// A quit at the REPL's own prompt ends the REPL, and later commands go to a
// new session; a q at a run's prompt ends the run only, and later commands go
// to the same REPL.
//
// Run from the repository root: node ide/test_repl_pane.js
// (ide/test_repl_pane.py runs it under unittest when node is installed).
'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

let sockets = [];
class FakeWebSocket {
  constructor(url) {
    this.url = url;
    this.readyState = 0;
    this.sent = [];
    sockets.push(this);
  }
  send(d) {
    assert.strictEqual(this.readyState, 1, 'a send on a socket that is not open');
    this.sent.push(JSON.parse(d).data);
  }
  close() {
    if (this.readyState >= 2) return;
    this.readyState = 3;
    if (this.onclose) this.onclose();
  }
  // what the server does
  open() { this.readyState = 1; this.onopen(); }
  fail() { this.onerror(); this.close(); }
  message(type, data) { this.onmessage({ data: JSON.stringify({ type, data }) }); }
  banner() { this.message('output', 'Tau banner\n\ntau> '); }
  // the REPL reads cmd at its prompt, echoes it and answers
  answer(cmd, out, n) { this.message('output', `${cmd}\n${out}\n\n[ %${n} ] tau> `); }
}

const context = vm.createContext({
  WebSocket: FakeWebSocket,
  location: { protocol: 'http:', host: '127.0.0.1:8080' },
  document: { addEventListener() {}, getElementById() { return null; } },
  setTimeout, clearTimeout, console,
});
vm.runInContext(fs.readFileSync(path.join(__dirname, 'static', 'ide.js'), 'utf8'),
  context, { filename: 'ide.js' });
const IDE = vm.runInContext('IDE', context);
const sleep = (ms) => new Promise(r => setTimeout(r, ms));

let shown, status, oneShot;
IDE.appendRepl = (text, type) => shown.push([type, text]);
IDE.setStatus = (state) => status.push(state);
IDE.evalOneShot = (cmd) => oneShot.push(cmd);
const results = () => shown.filter(([t]) => t === 'result').map(([, x]) => x);

// T. at the first prompt, then a run that stops at its continue? prompt
function runAtContinue() {
  IDE.replSend('T.');
  const ws = sockets[0];
  ws.open();
  ws.banner();
  ws.answer('T.', '%1: T', 1);
  IDE.replSend('run always o1[t]:sbf = 1.');
  ws.message('output', 'run always o1[t]:sbf = 1.\n\nExecution step: 0\n'
    + 'o1[0] := 1\n\ncontinue? [Enter]/[q]: ');
}

// The messages /ws/repl sent with the tau REPL (0.8.5, 58c3d5a) for T., a
// run of always o1[t]:sbf = 1., q at its continue? prompt and history %1.,
// each command sent once the previous answer had arrived (the banner
// shortened, the timings left as they were).
const recorded = [
  "Welcome to the Tau Language Framework\n\ntau> ",
  "T.\n%1: T\n\n",
  "[ %1 ] tau> ",
  "run always o1[t]:sbf = 1.\n\nTemporal normalization of G specification reached fixpoint after 0 steps, yielding the result: \no1[t]:sbf' = 0\n\nExecution step: 0\no1[0] := 1\n",
  "\n",
  "continue? [Enter]/[q]: ",
  "q\nsetup:                                                  2.16  ms\ncalculate_fixed_points:                                    3 \u00b5s\napply_rec_relations:\nnormalize:                                               502 \u00b5s\n\teliminate_arithmetic_and_quantifiers:            176 \u00b5s\n\tnormalize_temporal_quantifiers:                  294 \u00b5s\nexpand_definitions:                                        9 \u00b5s\nnormalize:                                                38 \u00b5s\n\teliminate_arithmetic_and_quantifiers:             20 \u00b5s\n\tnormalize_temporal_quantifiers:                   14 \u00b5s\nexpand_definitions:                                        1 \u00b5s\ntransform_to_execution:                                  953 \u00b5s\n\talways_continuation:                               0  ms\n\t\teliminate_arithmetic_and_quantifiers:    396 \u00b5s\n\t\tterm_boole_normal_form:                    0  ms\n\t\teliminate_arithmetic_and_quantifiers:     17 \u00b5s\n\t\tterm_boole_normal_form:                   54 \u00b5s\n\t\teliminate_arithmetic_and_quantifiers:     44 \u00b5s\n\t\tterm_boole_normal_form:                    0  ms\n\t\teliminate_arithmetic_and_quantifiers:     14 \u00b5s\n\t\tterm_boole_normal_form:                   46 \u00b5s\nrun:                                                    2.27  ms\n\n[ %1 ] tau> ",
  "history %1.\n%1/%: T\n\n",
  "[ %1 ] tau> "
];

const tests = {
  async 'the recorded REPL: q at continue? keeps the history'() {
    const ws = () => sockets[sockets.length - 1];
    const feed = (i) => ws().message('output', recorded[i]);
    IDE.replSend('T.');
    ws().open();
    feed(0);
    [1, 2].forEach(feed);
    IDE.replSend('run always o1[t]:sbf = 1.');
    [3, 4, 5].forEach(feed);
    IDE.replSend('q');
    IDE.replSend('history %1.');
    feed(6);
    [7, 8].forEach(feed);
    assert.strictEqual(sockets.length, 1, 'history went to a new session');
    assert.deepStrictEqual(sockets[0].sent,
      ['T.', 'run always o1[t]:sbf = 1.', 'q', 'history %1.']);
    assert.ok(results().includes('%1/%: T'), results().join(' | '));
  },

  async 'a command right after quit goes to a new session once the REPL exits'() {
    IDE.replSend('T.');
    sockets[0].open();
    sockets[0].banner();
    sockets[0].answer('T.', '%1: T', 1);
    IDE.replSend('quit.');
    IDE.replSend('F.');
    // F. waits: it must not reach the REPL that is about to exit
    assert.deepStrictEqual(sockets[0].sent, ['T.', 'quit.']);
    assert.strictEqual(sockets.length, 1);
    sockets[0].message('output', 'quit.\nQuit.\n\n');
    status = [];
    sockets[0].message('exit', '');
    assert.strictEqual(sockets[0].readyState, 3);
    assert.strictEqual(sockets.length, 2, 'F. did not open a new session');
    // the old REPL's exit leaves the newer command's status alone
    assert.deepStrictEqual(status, []);
    sockets[1].open();
    assert.deepStrictEqual(sockets[1].sent, ['F.']);
    sockets[1].banner();
    sockets[1].answer('F.', '%1: F', 1);
    assert.deepStrictEqual(results(), ['%1: T', 'Quit.', '%1: F']);
    assert.strictEqual(status[status.length - 1], 'ready');
  },

  async 'q at a run prompt ends the run, and the REPL keeps its history'() {
    runAtContinue();
    IDE.replSend('q');
    IDE.replSend('history %1.');
    assert.deepStrictEqual(sockets[0].sent,
      ['T.', 'run always o1[t]:sbf = 1.', 'q']);
    // the run's prompt reads q and echoes it: the REPL lives on
    sockets[0].message('output', 'q\nsetup: 2 ms\n\n[ %1 ] tau> ');
    assert.strictEqual(sockets.length, 1, 'history went to a new session');
    assert.deepStrictEqual(sockets[0].sent,
      ['T.', 'run always o1[t]:sbf = 1.', 'q', 'history %1.']);
  },

  async 'q at a run prompt that was shown before its echo arrived'() {
    runAtContinue();
    await sleep(250);  // the pane shows the waiting prompt on its own
    IDE.replSend('q');
    IDE.replSend('history %1.');
    sockets[0].message('output', 'q\nsetup: 2 ms\n\n[ %1 ] tau> ');
    assert.strictEqual(sockets.length, 1);
    assert.deepStrictEqual(sockets[0].sent.slice(-2), ['q', 'history %1.']);
  },

  async 'quit at the REPL prompt after a run'() {
    runAtContinue();
    IDE.replSend('');
    sockets[0].message('output', '\nsetup: 2 ms\n\n[ %1 ] tau> ');
    IDE.replSend('quit');
    IDE.replSend('F.');
    sockets[0].message('output', 'quit\nQuit.\n');
    sockets[0].message('exit', '');
    assert.strictEqual(sockets.length, 2);
    sockets[1].open();
    assert.deepStrictEqual(sockets[1].sent, ['F.']);
  },

  async 'without an echo, a REPL waiting at its prompt keeps the held commands'() {
    runAtContinue();
    IDE.replSend('q');
    IDE.replSend('history %1.');
    sockets[0].message('output', '\nsetup: 2 ms\n\n[ %1 ] tau> ');
    assert.strictEqual(sockets[0].sent[sockets[0].sent.length - 1], 'q');
    await sleep(1100);
    assert.strictEqual(sockets.length, 1);
    assert.deepStrictEqual(sockets[0].sent.slice(-2), ['q', 'history %1.']);
  },

  async 'output of a command sent before quit is still shown'() {
    IDE.replSend('T.');
    sockets[0].open();
    IDE.replSend('quit.');
    sockets[0].banner();
    sockets[0].answer('T.', '%1: T', 1);
    sockets[0].message('output', 'quit.\nQuit.\n');
    sockets[0].message('exit', '');
    assert.deepStrictEqual(results(), ['%1: T', 'Quit.']);
    assert.deepStrictEqual(shown[shown.length - 1][0], 'info');
  },

  async 'a command after the REPL exits goes to a new session'() {
    IDE.replSend('T.');
    sockets[0].open();
    sockets[0].message('exit', '');
    IDE.replSend('F.');
    assert.strictEqual(sockets.length, 2);
    sockets[1].open();
    assert.deepStrictEqual(sockets[0].sent, ['T.']);
    assert.deepStrictEqual(sockets[1].sent, ['F.']);
  },

  async 'quit before the socket opens still reaches its own REPL'() {
    IDE.replSend('T.');
    IDE.replSend('quit.');
    IDE.replSend('F.');
    assert.strictEqual(sockets.length, 1);
    sockets[0].open();
    assert.deepStrictEqual(sockets[0].sent, ['T.', 'quit.']);
    sockets[0].banner();
    sockets[0].answer('T.', '%1: T', 1);
    sockets[0].message('output', 'quit.\nQuit.\n');
    sockets[0].message('exit', '');
    assert.strictEqual(sockets.length, 2);
    sockets[1].open();
    assert.deepStrictEqual(sockets[1].sent, ['F.']);
  },

  async 'with no socket, the commands but quit run one-shot'() {
    IDE.replSend('T.');
    IDE.replSend('q');
    IDE.replSend('F.');
    sockets[0].fail();
    assert.deepStrictEqual(oneShot, ['T.', 'F.']);
    IDE.replSend('G.');
    assert.strictEqual(sockets.length, 2);
  },

  // Through the Enter handler (replEnter): a reply to a run's prompt is
  // sent as typed, a line at the REPL's prompt is a command.
  async 'Enter with nothing typed at continue? continues the run'() {
    runAtContinue();
    IDE.replEnter('');
    assert.deepStrictEqual(sockets[0].sent, ['T.', 'run always o1[t]:sbf = 1.', '']);
  },

  async 'a value typed at a stream prompt is sent without a period'() {
    IDE.replSend('T.');
    const ws = sockets[0];
    ws.open();
    ws.banner();
    ws.answer('T.', '%1: T', 1);
    IDE.replSend('run always o2[t]:bv[8] = i1[t]:bv[8].');
    ws.message('output', 'run always o2[t]:bv[8] = i1[t]:bv[8].\n\n'
      + 'Execution step: 0\ni1[0] : bv[8] := ');
    IDE.replEnter('5');
    assert.deepStrictEqual(ws.sent.slice(-1), ['5']);
  },

  async 'q typed as the value of two qlt inputs is sent, and nothing is held'() {
    IDE.replSend('T.');
    const ws = sockets[0];
    ws.open();
    ws.banner();
    ws.answer('T.', '%1: T', 1);
    IDE.replSend('run always o1[t]:qlt = i1[t]:qlt && o2[t]:qlt = i2[t]:qlt.');
    ws.message('output', 'run always o1[t]:qlt = i1[t]:qlt && o2[t]:qlt = i2[t]:qlt.\n\n'
      + 'Execution step: 0\ni1[0] : qlt := ');
    IDE.replEnter('q');
    // the echo of the first value and the second prompt in one chunk
    ws.message('output', 'q\ni2[0] : qlt := ');
    IDE.replEnter('q');
    ws.message('output', 'q\no1[0] := q\no2[0] := q\n\n[ %1 ] tau> ');
    IDE.replEnter('F');
    assert.deepStrictEqual(ws.sent.slice(-3), ['q', 'q', 'F.']);
    assert.strictEqual(sockets.length, 1);
  },

  async 'a line at the REPL prompt is a command, and an empty one is not sent'() {
    IDE.replSend('T.');
    const ws = sockets[0];
    ws.open();
    ws.banner();
    ws.answer('T.', '%1: T', 1);
    IDE.replEnter('');
    IDE.replEnter('F');
    assert.deepStrictEqual(ws.sent, ['T.', 'F.']);
  },

  async 'one session keeps every command until it ends'() {
    IDE.replSend('T.');
    sockets[0].open();
    sockets[0].banner();
    sockets[0].answer('T.', '%1: T', 1);
    IDE.replSend('F.');
    IDE.replSend('quit');
    assert.strictEqual(sockets.length, 1);
    assert.deepStrictEqual(sockets[0].sent, ['T.', 'F.', 'quit']);
  },
};

(async () => {
  let failed = 0;
  for (const [name, test] of Object.entries(tests)) {
    sockets = []; shown = []; status = []; oneShot = [];
    IDE.repl.session = null;
    try {
      await test();
      console.log(`ok - ${name}`);
    } catch (e) {
      failed++;
      console.log(`not ok - ${name}\n  ${e.message.split('\n').join('\n  ')}`);
    }
  }
  process.exit(failed ? 1 : 0);
})();
