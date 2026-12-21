<script lang="ts">
	import { NAME, SLASH, UNWRITTEN } from '../../lib/config.js';
	import Message from './Message.svelte';
	import Ask from './Ask.svelte';
	import { app } from '../../lib/state.svelte.js';
	import { forks, path } from '../../lib/conversation.js';
	import type { Entry } from '../../lib/types.js';

	// distance from the bottom under which the thread follows new content, and
	// stays at the bottom when its box shrinks, under the hints of the CLI
	const FOLLOW_PX = 48;

	let box: HTMLElement;
	let content: HTMLElement;
	let follow = true;

	// the path up from the leaf, and the versions of each entry along it
	const thread = $derived(app.current ? path(app.current) : []);
	const versions = $derived(app.current ? forks(app.current) : new Map<string | null, Entry[]>());
	// the turn the model writes now in the open conversation, if any
	const reply = $derived(app.current ? app.replies[app.current.id] : undefined);
	// the messages that wait for that turn, but one that entered the thread
	const waiting = $derived(
		(app.current?.waiting ?? []).filter((w) => !thread.some((e) => e.id === w.id))
	);

	function onscroll() {
		follow = box.scrollHeight - box.scrollTop - box.clientHeight < FOLLOW_PX;
	}

	$effect(() => {
		const observer = new ResizeObserver(() => {
			if (follow) box.scrollTop = box.scrollHeight;
		});
		observer.observe(content);
		observer.observe(box);
		return () => observer.disconnect();
	});
</script>

<div class="thread" bind:this={box} {onscroll}>
	<div class="content" bind:this={content}>
		{#if thread.length}
			{#each thread as entry (entry.id)}
				<Message
					{entry}
					versions={versions.get(entry.parent) ?? [entry]}
					live={entry === reply}
					last={entry === thread.at(-1)}
				/>
			{/each}
		{:else}
			<div class="empty">
				<h1>{NAME}</h1>
				<p>Point it at an LLM and just talk. A line starting with {SLASH} runs the CLI.</p>
			</div>
		{/if}
		{#each waiting as message (message.id)}
			<div class="waiting">{message.text}</div>
		{/each}
		{#if app.current?.unwritten}
			<div class="error">{UNWRITTEN}{app.current.unwritten}</div>
		{/if}
		<Ask />
	</div>
</div>

<style>
	.thread {
		--fade: 2rem;
		flex: 1;
		overflow-y: auto;
		min-height: 0;
	}
	.content {
		display: flex;
		flex-direction: column;
		gap: 1.2rem;
		max-width: var(--width);
		margin: 0 auto;
		padding: 1.5rem 1rem var(--fade);
	}
	/* the thread fades into the background above the composer: a layer held
	   at the bottom of the scrolling box, as tall as the space under the last
	   message, so the end of the thread reads whole and what scrolls up fades
	   under it; the scrollbar and the clicks pass it by */
	.thread::after {
		content: '';
		display: block;
		position: sticky;
		bottom: 0;
		height: var(--fade);
		margin-top: calc(-1 * var(--fade));
		background: linear-gradient(transparent, var(--bg));
		pointer-events: none;
	}
	/* a message that waits for the turn reads as one the user wrote, dim until
	   it enters */
	.waiting {
		align-self: flex-end;
		max-width: var(--bubble-width);
		white-space: pre-wrap;
		overflow-wrap: anywhere;
		background: var(--user-bg);
		padding: 0.6rem 1rem;
		border-radius: var(--radius);
		opacity: 0.5;
	}
	/* why the conversation is not written, read as what stopped a turn */
	.error {
		padding: 0.4rem 0 0.4rem 0.9rem;
		border-left: 2px solid var(--danger);
		font-size: var(--text-secondary);
		color: var(--danger);
		white-space: pre-wrap;
		overflow-wrap: anywhere;
	}
	.empty {
		text-align: center;
		margin-top: 22vh;
		color: var(--fg-dim);
	}
	h1 {
		font-size: var(--text-title);
		margin: 0 0 0.5rem;
		color: var(--accent-text);
		letter-spacing: -0.03em;
	}
</style>
