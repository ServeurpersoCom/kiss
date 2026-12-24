import type { Command } from '../engine/engine.js';
import { NEWLINE, SYSTEM } from '../lib/config.js';
import { comment } from '../engine/text.js';
import { host } from '../lib/shared.js';

// the system, then the page, then every KiSS server the page reached, each
// with the line it gave of itself, as a router lists its components
export default {
	path: ['show', 'version'],
	roles: ['user', 'llm'],
	help: 'show the version of the page and of its KiSS servers',
	more: 'A server is listed once the page reached it, which refresh does.',
	run(ctx) {
		const { says } = host.served(ctx.running.asked);
		return [SYSTEM, `page ${__KISS_VERSION__}`, ...says].map(comment).join(NEWLINE);
	}
} satisfies Command;
