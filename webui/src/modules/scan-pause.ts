import type { Module } from '../engine/engine.js';
import { SECOND_MS } from '../lib/config.js';
import { scan } from '../lib/servers.js';

let timer: ReturnType<typeof setInterval> | undefined;

export default {
	name: 'scan-pause',
	// the servers that failed are asked again at this pace, none with 0
	apply(config) {
		clearInterval(timer);
		const seconds = Number(config.get('scan-pause'));
		if (seconds)
			timer = setInterval(
				() => scan(true).catch((e: Error) => console.error(e.message)),
				seconds * SECOND_MS
			);
	}
} satisfies Module;
