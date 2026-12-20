import type { Module } from '../engine/engine.js';
import { models, routed } from '../lib/servers.js';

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
		const failed = (await models(config)).filter((e) => e.error);
		return failed.length
			? failed.map((e) => `endpoints ${e.endpoint}: ${e.error}`).join(', ')
			: null;
	}
} satisfies Module;
