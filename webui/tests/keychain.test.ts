import { describe, expect, it } from 'vitest';
import { engine, type Given } from '../src/lib/shared.js';

const nothing: Given = { kept: {} };

// the keychain of the core, which the page seals with what it answers a
// server
describe('the keychain', () => {
	it('seals only values still in the running configuration', () => {
		engine.boot('', '', 'test', nothing);
		const run = (line: string) => expect(engine.attempt(line, 'admin', nothing).ok).toBe(true);
		const text = 'llama.cpp sk-new-0004';
		run('set mcp url a http://a/mcp\nset mcp key a llama.cpp');
		expect(engine.seal(text)).toBe('<removed> sk-new-0004');
		run('set mcp key a sk-new-0004');
		expect(engine.seal(text)).toBe('llama.cpp <removed>');
		run('no mcp key a');
		expect(engine.seal(text)).toBe(text);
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

	it('takes a secret that holds another whole', () => {
		engine.boot('', '', 'test', nothing);
		engine.attempt(
			'set mcp url a http://a/mcp\nset mcp url b http://b/mcp\nset mcp key a sk-1\nset mcp key b sk-1-long',
			'admin',
			nothing
		);
		expect(engine.seal('a sk-1-long b sk-1')).toBe('a <removed> b <removed>');
	});
});
