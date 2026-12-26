/**
 * A small synthesizer in ordinary TypeScript: sixteen voices (a band-limited saw, a noise source, a filter, an envelope)
 * and a stereo echo. The same file runs in a browser's AudioWorklet, in Node.js and, compiled ahead of time, as native code.
 *
 * Everything is allocated in the constructors. Rendering a block allocates nothing.
 */
export const BLOCK = 128;
export const VOICES = 16;
/** Numbers per command: voice, frequency in Hz, seconds until silence, brightness 0 to 1, share of noise 0 to 1, pan -1 to 1. */
export const STRIDE = 6;

class Voice {
  active = false;
  private phase = 0;
  private step = 0;
  private level = 0;
  private fall = 0;
  private cutoff = 0;
  private noise = 0;
  private left = 0;
  private right = 0;
  private low = 0;
  private band = 0;
  private readonly rate: number;
  /** 32 bits of state in a typed array: as a plain field a large integer can become a heap number at every sample. */
  private readonly seed = new Uint32Array(1);

  constructor(rate: number, seed: number) {
    this.rate = rate;
    this.seed[0] = seed;
  }

  start(hz: number, seconds: number, bright: number, noise: number, pan: number): void {
    this.step = hz / this.rate;
    this.level = 0.25;
    this.fall = Math.exp(-6.9 / (seconds * this.rate));
    this.cutoff = Math.tan(Math.PI * Math.min(0.45, (200 + bright * 8000) / this.rate));
    this.noise = noise;
    this.left = Math.sqrt(0.5 * (1 - pan));
    this.right = Math.sqrt(0.5 * (1 + pan));
    this.active = true;
  }

  /** Adds one block to `left` and `right`. */
  render(left: Float32Array, right: Float32Array): void {
    const { step, fall, noise, cutoff } = this;
    const damp = 0.7;
    const a = 1 / (1 + cutoff * (cutoff + damp));
    let { phase, level, low, band } = this;
    let x = (this.seed[0] as number) | 0;
    for (let i = 0; i < BLOCK; i++) {
      phase += step;
      if (phase >= 1) phase -= 1;
      // The jump of the saw, rounded over one sample on each side.
      let edge = 0;
      if (phase < step) {
        const t = phase / step;
        edge = t + t - t * t - 1;
      } else if (phase > 1 - step) {
        const t = (phase - 1) / step;
        edge = t * t + t + t + 1;
      }
      x ^= x << 13;
      x ^= x >>> 17;
      x ^= x << 5;
      const hiss = (x >>> 0) / 2147483648 - 1;
      const input = (2 * phase - 1 - edge) * (1 - noise) + hiss * noise;
      const high = (input - low - (cutoff + damp) * band) * a;
      const middle = band + cutoff * high;
      const out = low + cutoff * middle;
      band = middle + cutoff * high;
      low = out + cutoff * middle;
      const y = out * level;
      left[i] = (left[i] as number) + y * this.left;
      right[i] = (right[i] as number) + y * this.right;
      level *= fall;
    }
    this.phase = phase;
    this.level = level;
    this.low = low;
    this.band = band;
    this.seed[0] = x;
    if (level < 1e-5) this.active = false;
  }
}

class Echo {
  private readonly line: Float32Array;
  private at = 0;

  constructor(samples: number) {
    this.line = new Float32Array(samples);
  }

  render(block: Float32Array): void {
    const line = this.line;
    let at = this.at;
    for (let i = 0; i < BLOCK; i++) {
      const y = (block[i] as number) + 0.35 * (line[at] as number);
      line[at] = y;
      block[i] = y;
      at = at + 1 === line.length ? 0 : at + 1;
    }
    this.at = at;
  }
}

export class Synth {
  private readonly voices: Voice[] = [];
  private readonly echoLeft: Echo;
  private readonly echoRight: Echo;

  constructor(rate: number, seed: number) {
    let s = seed >>> 0 || 1;
    for (let v = 0; v < VOICES; v++) {
      s = (Math.imul(s, 1664525) + 1013904223) >>> 0;
      this.voices.push(new Voice(rate, s || 1));
    }
    this.echoLeft = new Echo(Math.floor(rate * 0.29));
    this.echoRight = new Echo(Math.floor(rate * 0.37));
  }

  /** Starts `count` notes from numbers laid out as STRIDE says. */
  command(data: Float32Array, count: number): void {
    for (let c = 0; c < count; c++) {
      const o = c * STRIDE;
      const voice = this.voices[data[o] as number];
      if (voice) voice.start(data[o + 1] as number, data[o + 2] as number, data[o + 3] as number, data[o + 4] as number, data[o + 5] as number);
    }
  }

  render(left: Float32Array, right: Float32Array): void {
    left.fill(0);
    right.fill(0);
    for (const voice of this.voices) if (voice.active) voice.render(left, right);
    this.echoLeft.render(left);
    this.echoRight.render(right);
  }
}
