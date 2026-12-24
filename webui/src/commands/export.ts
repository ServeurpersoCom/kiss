import type { Command, Context } from '../engine/engine.js';
import type { Named } from '../lib/shared.js';
import {
	CONFIG_EXTENSION,
	CONVERSATION,
	CONVERSATIONS,
	FILE_EXTENSION,
	NEWLINE,
	fileName,
	localTime,
	shown
} from '../lib/config.js';
import { beyond, comment, hint } from '../engine/text.js';
import { engine } from '../lib/shared.js';

// what export names: the conversation the batch was sent in, or a word, a
// prefix being enough: every conversation, a configuration, or a conversation
// by its id
type Plan = string | null;

// a file offered: its name, its text, and what the output tells of it
interface File {
	name: string;
	text: string;
	told: string;
}

// a configuration with its secrets as it runs, client.conf included, as import
// reads it and a site serves it
function configFile(ctx: Context, config: string, minute: string): File {
	const lines = ctx.written(config);
	const name = fileName(`${config} ${minute}`, CONFIG_EXTENSION);
	return { name, text: lines.join(NEWLINE) + NEWLINE, told: `exported ${config} to ${name}` };
}

// the conversations, named after the minute, or one, named after its title
function packed(ctx: Context, plan: Plan, minute: string): File {
	const all = ctx.conversations?.list() ?? [];
	let list: Named[] = all;
	if (plan !== CONVERSATIONS) {
		const named = all.find((c) => c.id === (plan ?? ctx.conversation?.id));
		if (!named) throw new Error('no conversation here');
		list = [named];
	}
	if (!list.length) throw new Error('no conversation yet');
	const title =
		plan === CONVERSATIONS
			? `${CONVERSATIONS} ${minute}`
			: `${CONVERSATION} ${list[0].title || shown(list[0].id)}`;
	const name = fileName(title, FILE_EXTENSION);
	const n = list.length;
	const told = `exported ${n} ${n === 1 ? 'conversation' : 'conversations'} to ${name}`;
	return { name, text: ctx.conversations!.pack(list.map((c) => c.id)), told };
}

export default {
	path: ['export'],
	roles: ['user', 'llm'],
	usage: '[<id> | conversations | <config>]',
	help: 'save conversations or settings to a file on the computer of the user',
	more: 'Alone, it saves this conversation. import loads the file back.\nA file of settings contains the keys, readable by anyone who has it.',
	example:
		'! this conversation\nexport\n! all the conversations\nexport conversations\n! the settings\nexport running-config',
	alone: true,
	parse(args) {
		if (args.length > 1) throw beyond(['export', args[0]], args.slice(1));
		return args.length ? args[0] : null;
	},
	// a file offered to the user, its content going to their disk alone, named
	// after what it holds: a configuration with its secrets, the running-config,
	// the startup-config or a save, then the minute, the conversations then the
	// minute, one conversation then its title; nothing changes
	async run(ctx, word) {
		if (!ctx.offer) throw new Error('nobody is here to save the file');
		const minute = localTime(Date.now());
		const ids = ctx.conversations?.list().map((c) => c.id) ?? [];
		const names = [CONVERSATIONS, ...ctx.configs(), ...ids];
		const plan = word === null ? null : engine.choose(word, names, 'configuration or conversation');
		const file =
			plan !== null && ctx.configs().includes(plan)
				? configFile(ctx, plan, minute)
				: packed(ctx, plan, minute);
		const saved = await ctx.offer(file.name, file.text);
		ctx.signal?.throwIfAborted();
		if (!saved) throw new Error('the user saved no file');
		return comment(file.told);
	},
	complete(ctx) {
		return [CONVERSATIONS, ...ctx.configs(), hint('id')];
	}
} satisfies Command<Plan>;
