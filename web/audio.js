// Web-only adapter for the SDL2 Emscripten playback device. SDL_mixer still mixes
// and converts on the main thread; a pull-based AudioWorklet owns the audible
// output. The SDL callback is invoked with a fresh (cleared) AudioBuffer, just
// as it would be by ScriptProcessorNode. No pthreads or SharedArrayBuffer.
var ffAudioGeneration = 0;
var ffAudioStop = null;

function ffCloseAudioWorklet() {
  ++ffAudioGeneration;
  if (ffAudioStop) ffAudioStop();
  ffAudioStop = null;
}

function ffInstallAudioWorklet(channels) {
  ffCloseAudioWorklet();
  if (new URLSearchParams(location.search).has('legacy_audio')) return;
  const generation = ffAudioGeneration;
  const sdl = Module['SDL2'];
  const audio = sdl && sdl.audio;
  const context = sdl && sdl.audioContext;
  const legacy = audio && audio.scriptProcessorNode;
  if (!context || !legacy || !context.audioWorklet ||
      typeof AudioWorkletNode !== 'function' ||
      typeof legacy.onaudioprocess !== 'function' || channels < 1) return;
  const mix = legacy.onaudioprocess;
  const frames = legacy.bufferSize;
  const current = () => generation === ffAudioGeneration &&
    Module['SDL2'] === sdl && sdl.audio === audio &&
    sdl.audioContext === context && context.state !== 'closed';

  // Keep the original route alive until module loading and graph creation succeed.
  context.audioWorklet.addModule(new URL('audio-worklet.js', document.baseURI).href).then(() => {
    if (!current()) return;
    let node = null;
    let detached = false;
    let stopped = false;
    let stats = null;
    function stop(restore) {
      if (stopped) return;
      stopped = true;
      if (stats) stats.active = false;
      if (node) {
        node.port.onmessage = null;
        node.onprocessorerror = null;
        node.port.close();
        node.disconnect();
      }
      if (restore && detached && current()) legacy.connect(context.destination);
    }
    function fallback(error) {
      console.warn('Fire Fight: AudioWorklet failed; using SDL audio', error);
      stop(true);
    }
    try {
      const buffer = context.createBuffer(channels, frames, context.sampleRate);
      node = new AudioWorkletNode(context, 'ff-pcm-output', {
        numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [channels],
        processorOptions: {channels, frames}
      });
      // Diagnostic state for distinguishing mixer starvation from device issues.
      stats = Module['ffAudioStats'] = {
        sampleRate: context.sampleRate, blockFrames: frames, target: 3, underruns: 0, active: true
      };
      node.port.onmessage = (event) => {
        if (stopped || !current()) return;
        if (event.data && event.data.type === 'buffer-stats') {
          stats.target = event.data.target;
          stats.underruns = event.data.underruns;
          return;
        }
        if (event.data !== 'pull') return;
        try {
          // SDL2's playback callback only reads e.outputBuffer. It also clears
          // its own autoplay timer when playback begins, so retain that callback.
          for (let c = 0; c < channels; ++c) buffer.getChannelData(c).fill(0);
          mix.call(legacy, {outputBuffer: buffer});
          const pcm = Array.from({length: channels}, (_, c) => buffer.getChannelData(c).slice());
          node.port.postMessage(pcm, pcm.map(channel => channel.buffer));
        } catch (error) {
          fallback(error);
        }
      };
      node.onprocessorerror = fallback;
      node.connect(context.destination);
      legacy.disconnect();
      detached = true;
      ffAudioStop = () => stop(false);
      console.log('Fire Fight: AudioWorklet output (' + frames + ' frames per mixer block)');
    } catch (error) {
      fallback(error);
    }
  }).catch(error => {
    if (current()) console.warn('Fire Fight: AudioWorklet unavailable; using SDL audio', error);
  });
}
