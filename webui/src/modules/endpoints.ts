import type { Module } from '../engine/engine.js';
import { endpoints, listModels } from '../lib/api.js';
import { routed } from '../lib/mcp.js';

export default {
	name: 'endpoints',
	keys: {
		// the KiSS server, an item of mcp, whose route of the same name this one
		// goes through, reached at proxy/<name> beside its MCP, with its key and
		// headers, the url and key of this one waiting until it goes direct
		proxy: { kind: 'string', named: true, guard: true, of: 'mcp' }
	},
	verify(config, before, source) {
		return routed('endpoints', config, before, source);
	},
	// every endpoint lists its models
	async check(config) {
		const failures = await Promise.all(
			endpoints(config).map((e) =>
				listModels(e).then(
					() => null,
					(err: Error) => `endpoints ${e.name}: ${err.message}`
				)
			)
		);
		const failed = failures.filter((f) => f !== null);
		return failed.length ? failed.join(', ') : null;
	}
} satisfies Module;
