import { afterEach, describe, expect, it } from 'vitest';
import { hold, secrets } from '../src/engine/keychain.js';
import { sealText } from '../src/engine/seal.js';

// a text sealed with every secret the keychain knows, as the page seals what
// it answers a server
const seal = (text: string): string => sealText(text, secrets());

afterEach(() => hold(() => []));

describe('the keychain', () => {
	it('keeps a secret it has known, a key replaced since included', () => {
		hold(() => ['sk-old-0003']);
		seal('');
		hold(() => ['sk-new-0004']);
		expect(seal('sk-old-0003 sk-new-0004')).toBe('<removed> <removed>');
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
		hold(() => ['sk-1', 'sk-1-long']);
		expect(seal('a sk-1-long b sk-1')).toBe('a <removed> b <removed>');
	});
});
