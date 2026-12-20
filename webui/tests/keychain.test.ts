import { afterEach, describe, expect, it } from 'vitest';
import type { ConfigReader } from '../src/engine/engine.js';
import { credential, hold, learn, placement, secrets } from '../src/engine/keychain.js';
import { sealText } from '../src/engine/seal.js';

// a text sealed with every secret the keychain knows, as the page seals what
// it answers a server
const seal = (text: string): string => sealText(text, secrets());

// a configuration that holds one key, sk-1, for item a of endpoints
const config = {
	reveal: (key: string, name?: string) =>
		key === 'endpoints key' && name === 'a' ? 'sk-1' : undefined
} as ConfigReader;

afterEach(() => hold(() => []));

describe('the keychain', () => {
	it('places a key as Header or Header: Scheme, none without a key', () => {
		expect(credential(config, 'Authorization: Bearer', 'endpoints', 'a')).toEqual({
			Authorization: 'Bearer sk-1'
		});
		expect(credential(config, 'api-key', 'endpoints', 'a')).toEqual({ 'api-key': 'sk-1' });
		expect(credential(config, 'x-api-key', 'endpoints', 'b')).toEqual({});
		expect(placement('a/b')).toBeNull();
		expect(placement('Authorization: two words')).toBeNull();
	});

	it('keeps a secret it has known, a key replaced since included', () => {
		hold(() => ['sk-old-0003']);
		seal('');
		hold(() => ['sk-new-0004']);
		expect(seal('sk-old-0003 sk-new-0004')).toBe('<removed> <removed>');
	});

	it('is the one reader of a key beside the engine that holds it', () => {
		const files = import.meta.glob<string>('../src/**/*.{ts,svelte}', {
			query: '?raw',
			import: 'default',
			eager: true
		});
		const readers = Object.keys(files).filter((f) => /\.reveal\(/.test(files[f]));
		expect(readers.filter((f) => !/\/(engine|commands)\//.test(f))).toEqual([]);
		expect(readers).toContain('../src/engine/keychain.ts');
	});

	it('takes a secret that holds another whole', () => {
		hold(() => ['sk-1', 'sk-1-long']);
		expect(seal('a sk-1-long b sk-1')).toBe('a <removed> b <removed>');
	});
});
