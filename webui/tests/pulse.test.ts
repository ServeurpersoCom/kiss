import { describe, expect, it } from 'vitest';
import { line, pulse, summary, type Pulse } from '../src/lib/pulse.js';

// the clock of a turn as its server tells it
const told = (parts: Partial<Pulse>): Pulse => ({ ...pulse(0), ...parts });

describe('the line of a turn', () => {
	it('times the connection, the wait for the model and the start of generation separately', () => {
		expect(line(pulse(0), 3)).toBe('Preparing - 3 ms');
		const listing = told({ name: 'mcp sandbox', since: 3 });
		expect(line(listing, 815)).toBe('Preparing mcp sandbox - 812 ms');
		const connecting = told({ phase: 'connecting', name: 'forge', since: 3 });
		expect(line(connecting, 10)).toBe('Connecting to forge - 7 ms');
		const waiting = told({ phase: 'waiting', name: 'forge', since: 10 });
		expect(line(waiting, 852)).toBe('Waiting for forge - 842 ms');
		const generating = told({ phase: 'generating', since: 852 });
		expect(line(generating, 890)).toBe('Generating - 38 ms');
	});

	it('streams its tokens, their rate from the second one, between first and last chunk', () => {
		const one = told({ phase: 'thinking', since: 100, first: 100, last: 100, tokens: 1 });
		expect(line(one, 100)).toBe('Thinking - 0 ms - 1 token');
		const three = told({ phase: 'writing', since: 140, first: 100, last: 140, tokens: 3 });
		expect(line(three, 1340)).toBe('Writing - 1,200 ms - 3 tokens - 50.0 t/s');
		expect(line(told({ phase: 'writing', since: 10 }), 60)).toBe('Writing - 50 ms - 0 tokens');
		// an endpoint whose chunks are no tokens counts them once the round ends
		const coarse = told({ phase: 'writing', since: 10, first: 10, last: 40, tokens: NaN });
		expect(line(coarse, 60)).toBe('Writing - 50 ms');
	});

	it('names the call written and the tool run, and the round from the second on', () => {
		const calling = told({ phase: 'calling', name: 'config', since: 5 });
		expect(line(calling, 317)).toBe('Calling config - 312 ms');
		const running = told({ round: 2, phase: 'running', name: 'config', since: 400 });
		expect(line(running, 447)).toBe('Round 2 - Running config - 47 ms');
	});

	it('asks the endpoint again, its clock running since it first failed', () => {
		const again = {
			phase: 'retrying' as const,
			name: 'hf',
			status: 429,
			attempt: 2,
			attempts: 1800
		};
		expect(line(told({ ...again, since: 200 }), 3400)).toBe(
			'Retrying hf - Error 429 - Attempt 2/1800 - 3,200 ms'
		);
	});

	it('tells what keeps its stream from coming, no clock running meanwhile', () => {
		const writing = told({ phase: 'writing', since: 10, first: 10, last: 40, tokens: 3 });
		const lost = 'Connection lost - http://kiss/mcp does not answer';
		expect(line(writing, 60, 'http://kiss/mcp does not answer')).toBe(lost);
		expect(line(writing, 60, '')).toBe('Writing - 50 ms - 3 tokens - 66.7 t/s');
	});
});

describe('what a turn spent', () => {
	it('reads with its rate when it generated', () => {
		const s = { tokens: 1204, generation: 23470, system: 23512 };
		expect(summary(s)).toBe('1,204 tokens - 51.3 t/s - 23,512 ms');
		expect(summary({ tokens: 1, generation: 0, system: 95 })).toBe('1 token - 95 ms');
	});
});
