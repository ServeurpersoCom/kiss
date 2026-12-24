import type { Command } from '../engine/engine.js';
import { SLASH } from '../lib/config.js';
import { BACKEND, attach } from '../lib/sync.js';

// the page attaches to the KiSS server mcp backend names, on a line of its
// own as the mode of the page changes at once, outside any batch
export default {
	path: ['attach'],
	roles: ['user'],
	help: 'switch to the conversations kept on the KiSS server',
	more: `The server keeps them and goes on answering when the page is closed. It is the one set with set mcp url ${BACKEND}.`,
	example: `set mcp url ${BACKEND} http://127.0.0.1:8089/mcp\nattach`,
	alone: true,
	run(ctx) {
		if (!ctx.running.get('mcp url', BACKEND))
			throw new Error(`no KiSS server to attach to -> ${SLASH}set mcp url ${BACKEND} <url>`);
		attach(true, ctx.conversation?.id);
		return '';
	}
} satisfies Command;
