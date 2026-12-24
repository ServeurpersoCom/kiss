import { beforeEach, describe, expect, it, vi } from 'vitest';

// what the page adds to the help of the core, the variables of its style aside,
// whose defaults show style tells
const ADDED = [
	'attach',
	'detach',
	'export',
	'import',
	'show css',
	'show version',
	'display',
	'style | exclude <(color|length|font)>',
	'endpoints proxy',
	'mcp proxy',
	'tools preview-argument'
];

beforeEach(() => localStorage.clear());

describe('the help of the page', () => {
	it('gives examples that set what they say, and writes docs/CLI-PAGE.md', async () => {
		vi.resetModules();
		const fs = await vi.importActual<{ writeFileSync(path: string, text: string): void }>('fs');
		const host = await import('../src/engine/host.js');
		host.defaults('');
		host.start();
		let page =
			'<!-- written by the build from help, never by hand -->\n\n# The CLI of the page\n\n' +
			'What the page adds to [CLI.md](CLI.md), `help <word>` for each.\n';
		const lines: string[] = [];
		for (const word of ADDED) {
			const told = (await host.run(`help ${word}`, 'user')).text;
			page += `\n## ${word.split(' |')[0]}\n\n\`\`\`\n${told}\n\`\`\`\n`;
			const example = told.split('Example:\n')[1] ?? '';
			lines.push(...example.split('\n').filter((line) => line.startsWith('set ')));
		}
		expect(lines.length).toBeGreaterThan(3);
		for (const line of lines) expect((await host.run(line, 'user')).ok, line).toBe(true);
		fs.writeFileSync('../docs/CLI-PAGE.md', page);
	});
});
