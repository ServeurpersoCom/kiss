import type { Command } from '../engine/engine.js';
import { SLASH } from '../lib/config.js';
import { BACKEND, attach } from '../lib/sync.js';

// the page attaches to the KiSS server mcp backend names, on a line of its
// own as the mode of the page changes at once, outside any batch
export default {
	path: ['attach'],
	roles: ['user'],
	help: 'show the conversations of the KiSS server',
	more: `That server is the one mcp url ${BACKEND} names. It keeps them, and answers even with
the page closed.`,
	example: `set mcp url ${BACKEND} http://127.0.0.1:8089/mcp\nattach`,
	alone: true,
	run(ctx) {
		if (!ctx.running.get('mcp url', BACKEND))
			throw new Error(`no KiSS server to attach to -> ${SLASH}set mcp url ${BACKEND} <url>`);
		attach(true, ctx.conversation?.id);
		return '';
	}
} satisfies Command;
