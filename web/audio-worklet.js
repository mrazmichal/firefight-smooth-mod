// The render thread never calls WASM or waits for the main thread. A block
// is consumed exactly once; gaps are zero-filled. At most one pull is pending,
// and the queue is bounded to three mixer blocks (two blocks of refill lead).
class FireFightPcmOutput extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const {channels, frames} = options.processorOptions;
    this.channels = channels;
    this.block = frames;
    this.queue = [];
    this.offset = 0;
    this.available = 0;
    this.pending = false;
    this.priming = true;
    this.port.onmessage = ({data}) => {
      if (!this.pending) return;
      this.pending = false;
      if (!Array.isArray(data) || data.length !== this.channels ||
          !data.every(c => c instanceof Float32Array && c.length === this.block)) return;
      if (this.available + this.block > 3 * this.block) return;
      this.queue.push(data);
      this.available += this.block;
    };
  }

  process(inputs, outputs) {
    const out = outputs[0];
    if (!out || !out.length) return true;
    // Explicit silence, including partial underruns; never repeat old samples.
    for (const channel of out) channel.fill(0);
    if (this.priming && this.available >= 2 * this.block) this.priming = false;
    if (!this.priming) {
      let written = 0;
      while (written < out[0].length && this.available) {
        const n = Math.min(out[0].length - written, this.block - this.offset);
        const pcm = this.queue[0];
        for (let c = 0; c < Math.min(out.length, this.channels); ++c)
          out[c].set(pcm[c].subarray(this.offset, this.offset + n), written);
        this.offset += n;
        this.available -= n;
        written += n;
        if (this.offset === this.block) {
          this.queue.shift();
          this.offset = 0;
        }
      }
      if (written < out[0].length) this.priming = true;
    }
    if (!this.pending && this.available < 2 * this.block) {
      this.pending = true;
      this.port.postMessage('pull');
    }
    return true;
  }
}
registerProcessor('ff-pcm-output', FireFightPcmOutput);
