import type { Command } from '../engine/engine.js';
import { attach } from '../lib/sync.js';

// the page detaches from its KiSS server, on a line of its own as the mode
// of the page changes at once, outside any batch
export default {
	path: ['detach'],
	roles: ['user'],
	help: 'switch back to the conversations kept in this browser',
	more: 'The server and the browser each keep their own conversations: nothing is copied or deleted.',
	alone: true,
	run() {
		attach(false);
		return '';
	}
} satisfies Command;
