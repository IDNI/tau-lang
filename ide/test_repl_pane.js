// test_repl_pane.js - the REPL pane's session (ide.js, replSend and
// replSession) against a fake WebSocket: a command after `quit`, or after
// the REPL exits, goes to a new session and never to the REPL that exits.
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
  answer(cmd, out) { this.message('output', `tau> ${cmd}\n${out}\ntau> `); }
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

let shown, status, oneShot;
IDE.appendRepl = (text, type) => shown.push([type, text]);
IDE.setStatus = (state) => status.push(state);
IDE.evalOneShot = (cmd) => oneShot.push(cmd);
const results = () => shown.filter(([t]) => t === 'result').map(([, x]) => x);

const tests = {
  'a command right after quit goes to a new session'() {
    IDE.replSend('T.');
    sockets[0].open();
    sockets[0].message('output', 'Tau banner\ntau> ');
    sockets[0].answer('T.', '%1: T');
    IDE.replSend('quit.');
    IDE.replSend('F.');
    assert.deepStrictEqual(sockets[0].sent, ['T.', 'quit.']);
    assert.strictEqual(sockets.length, 2, 'F. did not open a new session');
    sockets[1].open();
    assert.deepStrictEqual(sockets[1].sent, ['F.']);
    // the old REPL exits while F. runs: the status stays busy
    status = [];
    sockets[0].message('exit', '');
    assert.strictEqual(sockets[0].readyState, 3);
    assert.deepStrictEqual(status, []);
    sockets[1].message('output', 'Tau banner\ntau> ');
    sockets[1].answer('F.', '%1: F');
    assert.deepStrictEqual(results(), ['%1: T', '%1: F']);
    assert.strictEqual(status[status.length - 1], 'ready');
  },

  'output of a command sent before quit is still shown'() {
    IDE.replSend('T.');
    sockets[0].open();
    IDE.replSend('quit.');
    sockets[0].message('output', 'Tau banner\ntau> ');
    sockets[0].answer('T.', '%1: T');
    sockets[0].message('exit', '');
    assert.deepStrictEqual(results(), ['%1: T']);
    assert.deepStrictEqual(shown[shown.length - 1][0], 'info');
  },

  'a command after the REPL exits goes to a new session'() {
    IDE.replSend('T.');
    sockets[0].open();
    sockets[0].message('exit', '');
    IDE.replSend('F.');
    assert.strictEqual(sockets.length, 2);
    sockets[1].open();
    assert.deepStrictEqual(sockets[0].sent, ['T.']);
    assert.deepStrictEqual(sockets[1].sent, ['F.']);
  },

  'quit before the socket opens still reaches its own REPL'() {
    IDE.replSend('T.');
    IDE.replSend('quit.');
    IDE.replSend('F.');
    assert.strictEqual(sockets.length, 2);
    sockets[1].open();
    sockets[0].open();
    assert.deepStrictEqual(sockets[0].sent, ['T.', 'quit.']);
    assert.deepStrictEqual(sockets[1].sent, ['F.']);
  },

  'with no socket, the commands but quit run one-shot'() {
    IDE.replSend('T.');
    IDE.replSend('q');
    sockets[0].fail();
    assert.deepStrictEqual(oneShot, ['T.']);
    IDE.replSend('F.');
    assert.strictEqual(sockets.length, 2);
  },

  'one session keeps every command until it ends'() {
    IDE.replSend('T.');
    sockets[0].open();
    sockets[0].answer('T.', '%1: T');
    IDE.replSend('F.');
    IDE.replSend('quit');
    assert.strictEqual(sockets.length, 1);
    assert.deepStrictEqual(sockets[0].sent, ['T.', 'F.', 'quit']);
  },
};

let failed = 0;
for (const [name, test] of Object.entries(tests)) {
  sockets = []; shown = []; status = []; oneShot = [];
  IDE.repl.session = null;
  try {
    test();
    console.log(`ok - ${name}`);
  } catch (e) {
    failed++;
    console.log(`not ok - ${name}\n  ${e.message.split('\n').join('\n  ')}`);
  }
}
process.exit(failed ? 1 : 0);
