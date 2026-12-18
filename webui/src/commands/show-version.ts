import type { Command } from '../engine/engine.js';
import { NEWLINE, SYSTEM } from '../lib/config.js';
import { comment } from '../engine/text.js';
import { served } from '../lib/mcp.js';

// the system, then the page, then every KiSS server the page reaches, each
// with the line it gives of itself, as a router lists its components
export default {
	path: ['show', 'version'],
	roles: ['user', 'llm'],
	async run(ctx) {
		const reached = await ctx.outside('servers', () => served(ctx.running, new Map()));
		const servers = reached.flatMap((s) => (s.system ? [s.system] : []));
		return [SYSTEM, `page ${__KISS_VERSION__}`, ...servers].map(comment).join(NEWLINE);
	}
} satisfies Command;
