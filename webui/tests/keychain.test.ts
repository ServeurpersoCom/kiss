import { describe, expect, it } from 'vitest';

describe('the keychain', () => {
	it('leaves the value of a key to the engine that holds it and to the commands that write a file of it', () => {
		const files = import.meta.glob<string>('../src/**/*.{ts,svelte}', {
			query: '?raw',
			import: 'default',
			eager: true
		});
		const readers = Object.keys(files).filter((f) => /\.reveal\(/.test(files[f]));
		expect(readers.filter((f) => !/\/(engine|commands)\//.test(f))).toEqual([]);
	});
});
