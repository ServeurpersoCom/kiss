import { describe, expect, it } from 'vitest';
import { line, pulse, summary, type Pulse } from '../src/lib/pulse.js';

// the clock of a turn as its server tells it
const told = (parts: Partial<Pulse>): Pulse => ({ ...pulse(0), ...parts });

describe('the line of a turn', () => {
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
