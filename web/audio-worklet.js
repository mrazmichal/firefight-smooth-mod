// The render thread never calls WASM or waits for the main thread. Blocks
// are consumed exactly once; gaps are zero-filled. Keep several pulls in
// flight so refilling does not require a separate round trip per block.
class FireFightPcmOutput extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const {channels, frames} = options.processorOptions;
    this.channels = channels;
    this.block = frames;
    this.queue = [];
    this.offset = 0;
    this.available = 0;
    this.pending = 0;
    this.target = 3;
    this.maxTarget = 6;
    this.stableFrames = 0;
    this.underruns = 0;
    this.priming = true;
    this.port.onmessage = ({data}) => {
      if (!this.pending) return;
      --this.pending;
      if (!Array.isArray(data) || data.length !== this.channels ||
          !data.every(c => c instanceof Float32Array && c.length === this.block)) return;
      if (this.available + this.block > (this.maxTarget + 1) * this.block) return;
      this.queue.push(data);
      this.available += this.block;
    };
  }

  process(inputs, outputs) {
    const out = outputs[0];
    if (!out || !out.length) return true;
    // Explicit silence, including partial underruns; never repeat old samples.
    for (const channel of out) channel.fill(0);
    if (this.priming && this.available >= this.target * this.block) this.priming = false;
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
      if (written < out[0].length) {
        this.priming = true;
        this.stableFrames = 0;
        ++this.underruns;
        this.target = Math.min(this.maxTarget, this.target + 1);
        this.report();
      } else if (this.target > 3) {
        this.stableFrames += written;
        // Reduce extra latency gradually after 30 seconds of clean playback.
        // Do not discard queued audio: simply let the queue drain naturally.
        if (this.stableFrames >= 30 * sampleRate) {
          --this.target;
          this.stableFrames = 0;
          this.report();
        }
      }
    }
    // Count reserved frames as well as received PCM. A stalled producer cannot
    // build an unbounded message backlog; at most target+1 blocks are reserved.
    while (this.available + this.pending * this.block < this.target * this.block) {
      ++this.pending;
      this.port.postMessage('pull');
    }
    return true;
  }

  report() {
    this.port.postMessage({type: 'buffer-stats', target: this.target, underruns: this.underruns});
  }
}
registerProcessor('ff-pcm-output', FireFightPcmOutput);
