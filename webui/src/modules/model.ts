import type { Module } from '../engine/engine.js';
import { refresh } from '../lib/servers.js';
import { host } from '../lib/shared.js';

export default {
	name: 'model',
	// the model a turn would talk to is served
	async check() {
		await refresh(true);
		return host.warns() || null;
	}
} satisfies Module;
