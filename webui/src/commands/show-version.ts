import type { Command } from '../engine/engine.js';
import { NEWLINE, SYSTEM } from '../lib/config.js';
import { comment } from '../engine/text.js';
import { served } from '../lib/servers.js';

// the system, then the page, then every KiSS server the page reaches, each
// with the line it gives of itself, as a router lists its components
export default {
	path: ['show', 'version'],
	roles: ['user', 'llm'],
	help: 'the version of the page and of its KiSS servers',
	more: 'A line each. A server that does not answer is left out.',
	async run(ctx) {
		const reached = await served(ctx.running, ctx.signal);
		const servers = reached.flatMap((s) =>
			s.says?.title === SYSTEM && s.says.description ? [s.says.description] : []
		);
		return [SYSTEM, `page ${__KISS_VERSION__}`, ...servers].map(comment).join(NEWLINE);
	}
} satisfies Command;
