import { describe, expect, it } from 'vitest';
import { engine, type Given } from '../src/lib/shared.js';

const nothing: Given = { kept: {} };

// the keychain of the core, which the page seals with what it answers a
// server
describe('the keychain', () => {
	it('keeps a secret it has known, a key replaced since included', () => {
		engine.boot('', '', 'test', nothing);
		engine.attempt('set mcp url a http://a/mcp\nset mcp key a sk-old-0003', 'admin', nothing);
		engine.seal('');
		engine.attempt('set mcp key a sk-new-0004', 'admin', nothing);
		expect(engine.seal('sk-old-0003 sk-new-0004')).toBe('<removed> <removed>');
	});

	it('leaves the value of a key to the engine that holds it and to the commands that write a file of it', () => {
		const files = import.meta.glob<string>('../src/**/*.{ts,svelte}', {
			query: '?raw',
			import: 'default',
			eager: true
		});
		const readers = Object.keys(files).filter((f) => /\.reveal\(/.test(files[f]));
		expect(readers.filter((f) => !/\/(engine|commands)\//.test(f))).toEqual([]);
	});

	it('takes a secret that holds another whole, one the user typed for a server as one of a key', () => {
		engine.learn('sk-1');
		engine.learn('sk-1-long');
		expect(engine.seal('a sk-1-long b sk-1')).toBe('a <removed> b <removed>');
	});
});
