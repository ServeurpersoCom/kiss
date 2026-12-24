import type { Module } from '../engine/engine.js';
import { MINUTE_MS } from '../lib/config.js';
import { refresh } from '../lib/servers.js';

let timer: ReturnType<typeof setInterval> | undefined;

export default {
	name: 'refresh-retry',
	// the servers that failed are asked again at this pace, none with 0
	apply(config) {
		clearInterval(timer);
		const minutes = Number(config.get('refresh-retry'));
		if (minutes)
			timer = setInterval(
				() => refresh(true).catch((e: Error) => console.error(e.message)),
				minutes * MINUTE_MS
			);
	}
} satisfies Module;
