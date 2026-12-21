<script lang="ts">
	import type { Attachment } from 'svelte/attachments';
	import type { Verdict } from '../../engine/engine.js';
	import { always, answers } from '../../engine/engine.js';
	import { app, askOf, choose, deliver } from '../../lib/state.svelte.js';
	import { KEY_ENTER, NEWLINE } from '../../lib/config.js';

	const LABELS: Record<Verdict, string> = { once: 'Once', always: 'Always', refuse: 'Refuse' };
	const KIB = 1024;

	// the size of a file as it reads, in kilobytes or megabytes
	function size(text: string): string {
		const kib = new Blob([text]).size / KIB;
		return kib < KIB ? `${kib.toFixed(1)} KB` : `${(kib / KIB).toFixed(1)} MB`;
	}

	// the picker opens on the click itself; a picker closed on nothing keeps the
	// question, which Cancel answers
	function open(settle: (text: string | null) => void) {
		void choose().then((text) => text !== null && settle(text));
	}

	// the question of the open conversation, the first it asks
	const shown = $derived(askOf(app.current?.id));

	let value = $state('');
	// each question starts with an empty field, whatever settled the one before
	$effect.pre(() => {
		void shown?.id;
		value = '';
	});

	// the first way to answer takes the keyboard as the question shows
	const focused: Attachment<HTMLElement> = (node) => node.focus();

	// a secret given by OK or Enter once typed, none by Cancel
	function give(typed: string | null) {
		if (shown?.kind !== 'secret' || typed === '') return;
		shown.settle(typed);
	}

	function onkeydown(e: KeyboardEvent) {
		if (e.key === KEY_ENTER) give(value);
	}
</script>

<!-- the first question of the open conversation, each one drawn anew -->
{#each shown ? [shown] : [] as ask (ask.id)}
	<div class="ask">
		{#if ask.kind === 'grant'}
			{@const grants = always(ask.request)}
			{#if ask.request.kind === 'call'}
				<div class="head">Allow this call of {ask.request.tool}?</div>
				<pre>{ask.request.args}</pre>
			{:else}
				<div class="head">Allow this change?</div>
				<pre>{ask.request.lines.join(NEWLINE)}</pre>
			{/if}
			<div class="answers">
				{#each answers(ask.request) as verdict, i (verdict)}
					<button {@attach i === 0 && focused} onclick={() => ask.settle(verdict)}>
						{LABELS[verdict]}
					</button>
				{/each}
			</div>
			<!-- what the one answer that lasts does, told under the answers -->
			{#if grants}
				<div class="note">{LABELS.always} {grants}.</div>
			{/if}
		{:else if ask.kind === 'offer'}
			<div class="head">Save {ask.name}, {size(ask.text)}?</div>
			<div class="answers">
				<button {@attach focused} onclick={() => (deliver(ask.name, ask.text), ask.settle(true))}>
					Save
				</button>
				<button onclick={() => ask.settle(false)}>Cancel</button>
			</div>
		{:else if ask.kind === 'pick'}
			<div class="head">Import a file?</div>
			<div class="answers">
				<button {@attach focused} onclick={() => open(ask.settle)}>Choose file</button>
				<button onclick={() => ask.settle(null)}>Cancel</button>
			</div>
		{:else if ask.kind === 'confirm'}
			<!-- a question, then the lines of what it asks, as the grant shows them -->
			{@const [head, ...lines] = ask.question.split(NEWLINE)}
			<div class="head">{head}</div>
			{#if lines.length}
				<pre>{lines.join(NEWLINE)}</pre>
			{/if}
			<div class="answers">
				<button {@attach focused} onclick={() => ask.settle(true)}>OK</button>
				<button onclick={() => ask.settle(false)}>Cancel</button>
			</div>
		{:else}
			<div class="head">Value of {ask.key}</div>
			<!-- why it is asked and where it goes, a line each -->
			{#each ask.note ? ask.note.split(NEWLINE) : [] as line (line)}
				<div class="note">{line}</div>
			{/each}
			<input
				{@attach focused}
				bind:value
				{onkeydown}
				type="password"
				autocomplete="off"
				spellcheck="false"
			/>
			<div class="answers">
				<button onclick={() => give(value)} disabled={!value}>OK</button>
				<button onclick={() => give(null)}>Cancel</button>
			</div>
		{/if}
	</div>
{/each}

<style>
	/* a question to the user, marked by the accent */
	.ask {
		display: flex;
		flex-direction: column;
		gap: 0.4rem;
		padding: 0.4rem 0 0.4rem 0.9rem;
		border-left: 2px solid var(--accent);
		font-size: var(--text-secondary);
	}
	.head {
		color: var(--accent-text);
	}
	.note {
		color: var(--fg-dim);
	}
	/* the lines of a change or the arguments of a call, as the machine wrote
	   them, in monospace so a - and a + line up */
	pre {
		margin: 0;
		white-space: pre-wrap;
		overflow-wrap: anywhere;
		font: inherit;
		font-family: var(--mono);
	}
	.answers {
		display: flex;
		flex-wrap: wrap;
		gap: 0.35rem;
	}
	button,
	input {
		font: inherit;
		color: var(--fg);
		background: var(--surface);
		border: 1px solid var(--line);
		outline: none;
	}
	button {
		padding: 0.25rem 0.7rem;
		border-radius: 999px;
		cursor: pointer;
	}
	input {
		padding: 0.35rem 0.6rem;
		border-radius: calc(var(--radius) * 0.6);
	}
	button:hover,
	button:focus-visible,
	input:focus {
		border-color: var(--accent);
	}
</style>
