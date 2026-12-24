import type { Module } from '../engine/engine.js';
import { failing, refresh, routed } from '../lib/servers.js';

export default {
	name: 'endpoints',
	keys: {
		// the KiSS server, an item of mcp, whose route of the same name this one
		// goes through, reached at proxy/<name> beside its MCP, with its key and
		// headers, the url and key of this one waiting until it goes direct
		proxy: {
			kind: 'string',
			help: 'reach this endpoint through a KiSS server, where it is set in proxies under the same name',
			takes: 'mcp name of that server',
			named: true,
			guard: true,
			of: 'mcp'
		}
	},
	verify(config, _before, source) {
		return routed('endpoints', config, source);
	},
	// an endpoint is asked its models as soon as the configuration names it
	apply() {
		refresh().catch((e: Error) => console.error(e.message));
	},
	// every endpoint lists its models
	async check() {
		return (await failing('models')).join(', ') || null;
	}
} satisfies Module;
