import type { Module } from '../engine/engine.js';
import { display } from '../rendering/display.svelte.js';
import { served } from '../lib/servers.js';

// every setting of a tool, the tool named as the item: one of KiSS by its
// name, one of an MCP server by the server and its name, exa/search, whatever
// name the model sees it by
export default {
	name: 'tools',
	keys: {
		// the argument a call of the tool shows folded, over the one display
		// preview-argument names for every tool
		'preview-argument': {
			kind: 'string',
			help: 'the argument displayed when a call of this tool is folded',
			takes: 'argument',
			item: 'tool',
			named: true
		}
	},
	// the argument a call shows folded, by the item of its tool
	apply(config) {
		display.preview = Object.fromEntries(
			config
				.names('tools')
				.map((tool) => [tool, String(config.get('tools preview-argument', tool) ?? '')])
				.filter(([, argument]) => argument)
		);
	},
	// the tools of the MCP servers, each by its item, as the core names them
	async sources(ctx, server) {
		const mcp = await served(ctx.running, server, true, ctx.signal);
		return mcp.map((s) => ({
			group: s.group ?? '',
			names: s.items ?? [],
			...(s.error ? { error: s.error } : {})
		}));
	}
} satisfies Module;
