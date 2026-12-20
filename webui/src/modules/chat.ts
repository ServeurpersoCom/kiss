import type { Module } from '../engine/engine.js';
import { chat } from '../lib/servers.js';

export default {
	name: 'chat',
	// the model a turn would talk to is served
	check: chat
} satisfies Module;
