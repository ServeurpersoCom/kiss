import type { Stats } from './types.js';
import { PART_SEPARATOR, SECOND_MS, capital } from './config.js';

// what a turn does now, as the system spends it: preparing a round, its model
// and its tools, connecting, waiting, generating, retrying, streaming its
// thinking, its text or a call, running a tool, or streaming the summary its
// history compacts into
export type Phase =
	| 'preparing'
	| 'connecting'
	| 'waiting'
	| 'generating'
	| 'retrying'
	| 'thinking'
	| 'writing'
	| 'calling'
	| 'running'
	| 'compacting';

// the clock of one turn as the server that runs it tells it, its moments in
// milliseconds of performance.now(); the time the user takes on a question is
// out of it, so it measures the system alone
export interface Pulse {
	// the round streamed now, from 1
	round: number;
	phase: Phase;
	// the endpoint waited for, or the tool called or run
	name: string;
	// while the endpoint is asked again: the status it answered, the attempt
	// made and how many it takes
	status: number;
	attempt: number;
	attempts: number;
	// when the phase began
	since: number;
	// the first chunk of the round and the last of the turn, NaN before them
	first: number;
	last: number;
	// the tokens of the round, one per chunk until the endpoint counts them,
	// NaN while the endpoint streams chunks that are no tokens and counts them
	// itself once the round ends
	tokens: number;
}

export function pulse(now: number): Pulse {
	return {
		round: 1,
		phase: 'preparing',
		name: '',
		status: 0,
		attempt: 0,
		attempts: 0,
		since: now,
		first: NaN,
		last: NaN,
		tokens: 0
	};
}

const number = (n: number): string => Math.round(n).toLocaleString('en-US');
const ms = (n: number): string => `${number(n)} ms`;
const tokens = (n: number): string => `${number(n)} ${n === 1 ? 'token' : 'tokens'}`;
const rate = (n: number, time: number): string => `${((n * SECOND_MS) / time).toFixed(1)} t/s`;

// what each phase reads as, before the name it holds
const PHASES: Record<Phase, string> = {
	preparing: 'preparing',
	connecting: 'connecting to',
	waiting: 'waiting for',
	generating: 'generating',
	retrying: 'retrying',
	thinking: 'thinking',
	writing: 'writing',
	calling: 'calling',
	running: 'running',
	compacting: 'compacting'
};

// what the line of a turn says once the stream that tells it is cut
const LOST = 'Connection lost';

// the line of a turn at a moment, what keeps its stream from coming in place of
// a clock nothing sets any more; else each of its parts capital: its round from the
// second on, the phase and its clock, and while it streams its tokens and their
// rate, from its second token, between its first chunk and its last, when its
// chunks are tokens
export function line(p: Pulse, now: number, problem = ''): string {
	if (problem) return [LOST, problem].join(PART_SEPARATOR);
	const parts = p.round > 1 ? [`round ${p.round}`] : [];
	parts.push(p.name ? `${PHASES[p.phase]} ${p.name}` : p.phase);
	if (p.phase === 'retrying') parts.push(`error ${p.status}`, `attempt ${p.attempt}/${p.attempts}`);
	parts.push(ms(now - p.since));
	const streams = p.phase === 'thinking' || p.phase === 'writing' || p.phase === 'compacting';
	if (streams && !Number.isNaN(p.tokens)) {
		parts.push(tokens(p.tokens));
		if (p.tokens > 1) parts.push(rate(p.tokens - 1, p.last - p.first));
	}
	return parts.map(capital).join(PART_SEPARATOR);
}

// what a turn spent, as it reads under its answer
export function summary(s: Stats): string {
	const parts = [tokens(s.tokens)];
	if (s.generation > 0) parts.push(rate(s.tokens, s.generation));
	parts.push(ms(s.system));
	return parts.join(PART_SEPARATOR);
}
