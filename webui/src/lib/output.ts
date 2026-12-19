// output.ts: the output of a call as it shows while it runs, the twin of
// output_lines of the server, bytes counted as UTF-8

const ENCODER = new TextEncoder();
const DECODER = new TextDecoder();

// the byte a line ends with
const LINE_END = 0x0a;

// the line that ends what an output shows while it runs once it shows its
// bound, the rest showing once the call ends
export const OUTPUT_SHOWN = 'The rest of the output shows once the call ends\n';

// the whole lines of an output as they come, for whoever shows it while it
// runs: at most max bytes of them, then the line OUTPUT_SHOWN, then nothing
export class Lines {
	// the text after the last line given
	private pending = '';
	private shown = 0;
	private full = false;

	constructor(private readonly max: number) {}

	// the lines the text completes, empty when none
	add(t: string): string {
		if (this.full) return '';
		const bytes = ENCODER.encode(this.pending + t);
		const room = this.max - this.shown;
		const end = bytes.lastIndexOf(LINE_END);
		// the whole lines that fit, the line that ends the show when the rest
		// does not: a line past the room, or one still open that already fills it
		const fits =
			end < 0 ? -1 : end < room ? end : room === 0 ? -1 : bytes.lastIndexOf(LINE_END, room - 1);
		let out = fits < 0 ? '' : DECODER.decode(bytes.subarray(0, fits + 1));
		this.shown += fits + 1;
		const rest = bytes.subarray(fits + 1);
		this.pending = DECODER.decode(rest);
		if ((end >= 0 && fits !== end) || rest.length > this.max - this.shown) {
			this.full = true;
			this.pending = '';
			out += OUTPUT_SHOWN;
		}
		return out;
	}
}
