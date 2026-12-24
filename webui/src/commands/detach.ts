import type { Command } from '../engine/engine.js';
import { attach } from '../lib/sync.js';

// the page detaches from its KiSS server, on a line of its own as the mode
// of the page changes at once, outside any batch
export default {
	path: ['detach'],
	roles: ['user'],
	help: 'leave the KiSS server for the conversations of this browser',
	more: 'Each keeps its own: none is copied nor deleted.',
	alone: true,
	run() {
		attach(false);
		return '';
	}
} satisfies Command;
