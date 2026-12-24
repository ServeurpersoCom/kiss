import type { Module } from '../engine/engine.js';
import { offered, routed, served } from '../lib/servers.js';
import { display } from '../rendering/display.svelte.js';
import { follow } from '../lib/sync.js';

export default {
	name: 'mcp',
	keys: {
		// the KiSS server of another item whose route of the same name this one
		// goes through, reached at proxy/<name> beside its url, with its key and
		// headers, the url and key of this one waiting until it goes direct
		proxy: {
			kind: 'string',
			help: 'reach this MCP server through a KiSS server, where it is set in proxies under the same name',
			takes: 'mcp name of that server',
			named: true,
			guard: true,
			of: 'mcp'
		}
	},
	verify(config, _before, source) {
		return routed('mcp', config, source);
	},
	// every server is asked its tools as soon as the configuration names it, so
	// the first round that needs them finds them listed, the thread reading the
	// item of each tool by the name it was called by; the page follows its
	// backend wherever it goes
	apply(config) {
		void served(config).then(
			() => (display.items = offered(config).items),
			(e: Error) => console.error(e.message)
		);
		follow();
	},
	// every server answers with its tools, each under a name the model takes
	async check(config) {
		const failed = (await served(config)).filter((s) => s.error);
		const problems = [
			...failed.map((s) => `mcp ${s.server}: ${s.error}`),
			...offered(config).problems
		];
		return problems.length ? problems.join(', ') : null;
	}
} satisfies Module;
