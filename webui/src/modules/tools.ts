import type { Module } from '../engine/engine.js';
import { NAME, TOOL_SEPARATOR } from '../lib/config.js';
import { display } from '../rendering/display.svelte.js';
import { served } from '../lib/servers.js';
import { host } from '../lib/shared.js';

// every setting of a tool, the tool named as the item: one of KiSS by its
// name, one of an MCP server by the server and its name, exa/search, whatever
// name the model sees it by
export default {
	name: 'tools',
	keys: {
		// the argument a call of the tool shows folded, over the one display
		// preview-argument names for every tool
		'preview-argument': { kind: 'string', named: true }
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
	// the tools of KiSS, then those of every MCP server, each by its item
	async items(ctx) {
		const mcp = await served(ctx.running, ctx.signal);
		return [
			{ group: NAME, names: host.served(ctx.running.asked).own },
			...mcp.map((s) => ({
				group: `mcp ${s.server}`,
				names: (s.tools ?? []).map((name) => s.server + TOOL_SEPARATOR + name),
				...(s.error ? { error: s.error } : {})
			}))
		];
	}
} satisfies Module;
