/// <reference types="vitest/config" />
import { defineConfig } from 'vite';
import { svelte } from '@sveltejs/vite-plugin-svelte';
import { viteSingleFile } from 'vite-plugin-singlefile';
import { execSync } from 'child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'fs';
import { gzipSync } from 'zlib';
import { resolve } from 'path';
import type { Plugin as CssPlugin } from 'postcss';
import { LIB_LAYER, PAGE_LAYER, scope } from './src/lib/config.ts';

// git version baked at build time
function gitVersion(): string {
	try {
		const hash = execSync('git rev-parse --short HEAD', { cwd: import.meta.dirname })
			.toString()
			.trim();
		const date = execSync('git show -s --format=%cs HEAD', { cwd: import.meta.dirname })
			.toString()
			.trim();
		return `${hash} (${date})`;
	} catch {
		return 'unknown';
	}
}

// deterministic gzip of the inlined index.html into ../tools/public/index.html.gz,
// which the server embeds: the .gz is committed so the server builds without
// npm, and its timestamp and OS bytes are zeroed for a reproducible output
function kissGzip() {
	return {
		name: 'kiss:gzip',
		apply: 'build' as const,
		closeBundle() {
			const html = readFileSync(resolve(import.meta.dirname, 'dist', 'index.html'));
			const compressed = gzipSync(html, { level: 9 });
			compressed[4] = 0; // mtime
			compressed[5] = 0;
			compressed[6] = 0;
			compressed[7] = 0;
			compressed[9] = 0; // OS
			const publicDir = resolve(import.meta.dirname, '..', 'tools', 'public');
			mkdirSync(publicDir, { recursive: true });
			writeFileSync(resolve(publicDir, 'index.html.gz'), compressed);
			console.log(
				`  index.html: ${html.length} bytes -> index.html.gz: ${compressed.length} bytes`
			);
		}
	};
}

// KaTeX lists each font as woff2, woff and ttf; every browser KiSS runs on reads
// woff2, so only those get inlined into the page
function katexWoff2Only() {
	return {
		name: 'kiss:katex-woff2',
		enforce: 'pre' as const,
		transform(code: string, id: string) {
			if (!id.includes('katex') || !id.endsWith('.css')) return null;
			return code.replace(/,\s*url\([^)]*\.(woff|ttf)\) format\("(woff|truetype)"\)/g, '');
		}
	};
}

// every style sits in a cascade layer by where it comes from: the libraries
// of node_modules in lib, the page itself in page over them; style sheets,
// outside any layer, win over both whatever the specificity of their selectors
const layers: CssPlugin = {
	postcssPlugin: 'kiss-layers',
	Once(root, { AtRule }) {
		const name = root.source?.input.file?.includes('/node_modules/') ? LIB_LAYER : PAGE_LAYER;
		root.append(new AtRule({ name: 'layer', params: name }).append(root.nodes));
		root.prepend(new AtRule({ name: 'layer', params: `${LIB_LAYER}, ${PAGE_LAYER}` }));
	}
};

export default defineConfig({
	plugins: [
		// the page holds its Svelte options here, in no file of its own
		svelte({ configFile: false, compilerOptions: { cssHash: scope } }),
		viteSingleFile(),
		katexWoff2Only(),
		kissGzip()
	],

	css: {
		postcss: { plugins: [layers] }
	},

	define: {
		__KISS_VERSION__: JSON.stringify(gitVersion())
	},

	// the C++ shared with the server, which the page imports inlined
	assetsInclude: ['**/*.wasm'],

	build: {
		assetsInlineLimit: Infinity,
		cssCodeSplit: false
	},

	// the laws of the engine and the agent, in a browser like page
	test: {
		environment: 'happy-dom',
		// a time zone ahead of UTC, so a law tells local time from UTC
		env: { TZ: 'Europe/Paris' },
		include: ['tests/*.test.ts'],
		// a law that holds tells one line: what it writes to the console is
		// told only when it breaks, as the laws of the server tell their log
		silent: 'passed-only',
		setupFiles: ['tests/setup.ts'],
		// the variables of the page, which the style module reads as its keys
		css: { include: [/variables\.css/] }
	}
});
