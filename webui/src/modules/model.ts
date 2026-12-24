import type { Module } from '../engine/engine.js';
import { scan } from '../lib/servers.js';
import { host } from '../lib/shared.js';

export default {
	name: 'model',
	// the model a turn would talk to is served
	async check() {
		await scan(true);
		return host.warns() || null;
	}
} satisfies Module;
