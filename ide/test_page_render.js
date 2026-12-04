// test_page_render.js - ide.js on a fake page: markdown, of the help pages or
// of a model's answer, carries no element or attribute that runs script or
// loads a resource, a click runs only the actions the page's controls name,
// and the help search reads every entry of the help list.
//
// Run from the repository root: node ide/test_page_render.js
// (ide/test_page_render.py runs it under unittest when node is installed).
'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const listeners = {};
// what document.querySelectorAll answers, by selector
const queried = {};
const context = vm.createContext({
  URL, console,
  document: {
    addEventListener(type, handler) { listeners[type] = handler; },
    getElementById() { return { addEventListener() {} }; },
    querySelectorAll(selector) { return queried[selector] || []; },
  },
});
const source = (file) => fs.readFileSync(path.join(__dirname, 'static', file), 'utf8');
vm.runInContext(source('vendor/marked/marked.umd.js'), context, { filename: 'marked.umd.js' });
vm.runInContext(source('ide.js'), context, { filename: 'ide.js' });
const IDE = vm.runInContext('IDE', context);
const IDE_ACTIONS = vm.runInContext('IDE_ACTIONS', context);

// The elements and attributes marked writes for markdown, with no raw HTML.
const TAGS = new Set(['p', 'a', 'code', 'pre', 'em', 'strong', 'del', 'br',
  'hr', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'ul', 'ol', 'li', 'blockquote',
  'table', 'thead', 'tbody', 'tr', 'th', 'td']);
const ATTRIBUTES = new Set(['href', 'title', 'target', 'rel', 'class',
  'align', 'start']);

// Every element of @p html is one of TAGS with ATTRIBUTES only, and every
// link opens an http, https or mailto address in a new tab.
function assertInert(html, md) {
  for (const [, name, attrs] of html.matchAll(/<\/?([a-zA-Z][\w-]*)([^>]*)>/g)) {
    assert.ok(TAGS.has(name.toLowerCase()), `<${name}> from ${JSON.stringify(md)}: ${html}`);
    for (const [, attr, value] of attrs.matchAll(/([^\s=]+)(?:="([^"]*)")?/g)) {
      assert.ok(ATTRIBUTES.has(attr.toLowerCase()),
        `${attr} on <${name}> from ${JSON.stringify(md)}: ${html}`);
      if (attr === 'href') assert.match(value, /^(https?|mailto):/, html);
    }
  }
}

const tests = {
  'HTML written in markdown shows as text'() {
    for (const md of [
      '<img src=x onerror="alert(1)">',
      'text <img src=x onerror=alert(1)> more',
      '<script>alert(1)</script>',
      '<details open ontoggle=alert(1)>x</details>',
      '<a href="https://example.org" onclick="alert(1)">x</a>',
      '<svg onload=alert(1)>',
      '<iframe src="https://example.org"></iframe>',
      '<b>bold</b>',
    ]) {
      const html = IDE.renderMarkdown(md);
      assertInert(html, md);
      assert.ok(html.includes('&lt;'), html);
    }
  },

  'a link to another scheme is its text alone'() {
    for (const md of [
      '[x](javascript:alert(1))',
      '[x](JaVaScRiPt:alert(1))',
      '[x](data:text/html,alert)',
      '<javascript:alert(1)>',
      '[x](relative/path)',
    ]) {
      const html = IDE.renderMarkdown(md);
      assertInert(html, md);
      assert.ok(!html.includes('<a'), html);
    }
  },

  'a link opens its address in a new tab'() {
    const html = IDE.renderMarkdown('[ok](https://example.org/a?b=1&c=2 "t\\"x")');
    assertInert(html, 'link');
    assert.ok(html.includes('<a href="https://example.org/a?b=1&amp;c=2"'
      + ' title="t&quot;x" target="_blank" rel="noopener noreferrer">ok</a>'), html);
  },

  'an image is a link, never loaded'() {
    const html = IDE.renderMarkdown('![a "b"](https://example.org/p.png?q=secret)');
    assertInert(html, 'image');
    assert.ok(!html.includes('<img'), html);
    assert.ok(html.includes('>a &quot;b&quot;</a>'), html);
  },

  'markdown still renders'() {
    const md = '## Title\n\n| a | b |\n|---|---|\n| `x < y` | **b** |\n\n'
      + '```tau\nsat x = 0.\n```\n\n- one\n- [two](mailto:a@example.org)';
    const html = IDE.renderMarkdown(md);
    assertInert(html, md);
    for (const part of ['<h2>Title</h2>', '<table>', '<code>x &lt; y</code>',
      '<strong>b</strong>', '<pre><code class="language-tau">sat x = 0.',
      '<li>one</li>', '<a href="mailto:a@example.org"']) {
      assert.ok(html.includes(part), `${part} not in ${html}`);
    }
  },

  'escHtml escapes text for an element or a quoted attribute'() {
    const esc = vm.runInContext('escHtml', context);
    assert.strictEqual(esc(`<a href="x" title='y'>&</a>`),
      '&lt;a href=&quot;x&quot; title=&#39;y&#39;&gt;&amp;&lt;/a&gt;');
    assert.strictEqual(esc(undefined), '');
  },

  'every control names an action ide.js runs'() {
    const named = new Set();
    for (const file of ['index.html', 'ide.js']) {
      for (const m of source(file).matchAll(/data-action="(\w+)"|dataset\.action = '(\w+)'/g))
        named.add(m[1] || m[2]);
    }
    assert.ok(named.size >= 20, [...named].join(' '));
    for (const name of named) assert.ok(IDE_ACTIONS.has(name), `${name} is not in IDE_ACTIONS`);
    for (const name of IDE_ACTIONS) assert.strictEqual(typeof IDE[name], 'function', name);
    assert.ok(!/\son[a-z]+\s*=\s*["']/.test(source('index.html')), 'an inline handler');
  },

  'a click runs the innermost control, with its argument'() {
    IDE.initActions();
    const calls = [];
    const real = { closeTab: IDE.closeTab, switchTab: IDE.switchTab, toggleSection: IDE.toggleSection };
    IDE.closeTab = (a) => calls.push(['closeTab', a]);
    IDE.switchTab = (a) => calls.push(['switchTab', a]);
    IDE.toggleSection = (a) => calls.push(['toggleSection', a]);
    try {
      const control = (dataset) => ({ dataset });
      const click = (el) => listeners.click({ target: { closest: () => el } });
      click(control({ action: 'closeTab', arg: 'untitled' }));
      const header = control({ action: 'toggleSection' });
      click(header);
      click(control({ action: 'loadHelp' }));
      click(null);
      assert.deepStrictEqual(calls, [['closeTab', 'untitled'], ['toggleSection', header]]);
    } finally {
      Object.assign(IDE, real);
    }
  },
};

tests['the help search reads every entry, the grammar reference by its title'] = () => {
  const entry = (topic, title) => ({ dataset: { topic }, textContent: title, style: {} });
  const items = [entry('commands', 'REPL Commands'), entry('types', 'Type System'),
    entry('grammar-ref', 'Grammar Reference')];
  queried['.help-toc-item'] = items;
  IDE.helpData = { topics: {
    commands: { title: 'REPL Commands', content: '| `subst phi [a / b].` |' },
    types: { title: 'Type System', content: '`sbf`, `qlt`' },
  } };
  const shown = () => items.filter((i) => i.style.display === '').map((i) => i.dataset.topic);
  IDE.searchHelp('subst');
  assert.deepStrictEqual(shown(), ['commands']);
  IDE.searchHelp('GRAMMAR');
  assert.deepStrictEqual(shown(), ['grammar-ref']);
  IDE.searchHelp('');
  assert.deepStrictEqual(shown(), ['commands', 'types', 'grammar-ref']);
};

(async () => {
  let failed = 0;
  for (const [name, test] of Object.entries(tests)) {
    try {
      await test();
      console.log(`ok   ${name}`);
    } catch (e) {
      failed++;
      console.log(`FAIL ${name}\n${e.stack}`);
    }
  }
  process.exit(failed ? 1 : 0);
})();
