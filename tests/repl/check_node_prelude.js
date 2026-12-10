// The node prelude of the wasm CLI (src/tau_stdin_node.pre.js), run in a vm
// context against stubs of node's fs and of the Emscripten filesystem, so it
// needs node but no wasm build.
// Usage: node check_node_prelude.js <path of tau_stdin_node.pre.js>
'use strict';
const assert = require('assert');
const fs = require('fs');
const vm = require('vm');

const prelude = fs.readFileSync(process.argv[2], 'utf8');

// Runs the prelude, then its preRun functions, as Emscripten does before
// main: the CLI is started as `node tau_repl.js <args>` in `cwd` on
// `platform`, `existing` lists the host paths that exist, and `reads` what
// the successive reads of stdin give: a string of data, a count of bytes, or
// an error to throw.
function load({ args = [], cwd = '/home/u', platform = 'linux',
	existing = [], reads = [] } = {})
{
	const seen = { chdir: [], waits: 0 };
	const host_fs = {
		existsSync: (p) => existing.includes(p),
		readSync: (fd, buf, offset) => {
			const r = reads.shift();
			if (r instanceof Error) throw r;
			if (typeof r === 'string') return buf.write(r, offset);
			return r === undefined ? 0 : r;
		},
	};
	const sandbox = {
		Module: {},
		FS: {
			mkdir() {},
			mount() {},
			chdir: (p) => seen.chdir.push(p),
			lookupPath: () => ({ node: {} }),
		},
		NODEFS: {},
		Buffer, SharedArrayBuffer, Int32Array,
		Atomics: { wait: () => { ++seen.waits; return 'timed-out'; } },
		require: (name) => {
			assert.strictEqual(name, 'fs');
			return host_fs;
		},
		process: {
			versions: { node: process.versions.node },
			argv: ['node', 'tau_repl.js', ...args],
			cwd: () => cwd,
			platform,
		},
	};
	vm.runInNewContext(prelude, sandbox);
	for (const f of sandbox.Module.preRun) f();
	return { Module: sandbox.Module, argv: sandbox.process.argv, seen };
}

function error_coded(code) {
	const e = new Error(code);
	e.code = code;
	return e;
}

const checks = {
	'an absolute path that does not exist yet, an output, maps to the host':
	() => {
		const { Module } = load({ args: ['compile', 'x.tau', '-o', '/tmp/out'] });
		assert.deepStrictEqual(Module.arguments,
			['compile', 'x.tau', '-o', '/host/tmp/out']);
	},
	'an existing absolute path maps, in process.argv too': () => {
		const { Module, argv } = load({ args: ['/home/u/s.tau'],
			existing: ['/home/u/s.tau'] });
		assert.deepStrictEqual(Module.arguments, ['/host/home/u/s.tau']);
		assert.deepStrictEqual(argv.slice(2), ['/host/home/u/s.tau']);
	},
	'a relative path, a command and a path under /host stay': () => {
		const args = ['-e', 'sat x = 0', 's.tau', '/host/tmp/y'];
		assert.deepStrictEqual(load({ args }).Module.arguments, args);
	},
	'the working directory is the host one': () => {
		assert.deepStrictEqual(load({ cwd: '/home/u/p' }).seen.chdir,
			['/host/home/u/p']);
	},
	'a Windows directory and the paths on its drive take their POSIX form':
	() => {
		const { Module, seen } = load({ platform: 'win32',
			cwd: 'C:\\Users\\u\\p', args: ['C:\\Users\\u\\s.tau', '-o',
				'c:\\out\\x', 'D:\\other\\y', 'rel\\z'] });
		assert.deepStrictEqual(seen.chdir, ['/host/Users/u/p']);
		assert.deepStrictEqual(Module.arguments, ['/host/Users/u/s.tau',
			'-o', '/host/out/x', 'D:\\other\\y', 'rel\\z']);
	},
	'stdin waits while a read finds no data yet, and ends at end of input':
	() => {
		const { Module, seen } = load({ reads: [error_coded('EAGAIN'),
			error_coded('EAGAIN'), 'ab', 0] });
		assert.strictEqual(Module.stdin(), 'a'.charCodeAt(0));
		assert.strictEqual(seen.waits, 2);
		assert.strictEqual(Module.stdin(), 'b'.charCodeAt(0));
		assert.strictEqual(Module.stdin(), null);
		assert.strictEqual(Module.stdin(), null);
	},
	'stdin ends at an EOF error': () => {
		assert.strictEqual(load({ reads: [error_coded('EOF')] })
			.Module.stdin(), null);
	},
};

let failed = 0;
for (const [name, check] of Object.entries(checks)) {
	try {
		check();
		console.log(`ok: ${name}`);
	} catch (e) {
		++failed;
		console.log(`FAIL: ${name}\n  ${e.message.split('\n').join('\n  ')}`);
	}
}
process.exit(failed ? 1 : 0);
