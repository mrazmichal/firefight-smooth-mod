const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const src = name => fs.readFileSync(path.join(__dirname, '../web', name), 'utf8');

function processor(frames=4, rate=48000) {
  let Class;
  const messages = [];
  class Base {
    constructor() { this.port = {postMessage: value => messages.push(value)}; }
  }
  vm.runInNewContext(src('audio-worklet.js'), {
    AudioWorkletProcessor: Base, Float32Array, sampleRate: rate,
    registerProcessor: (name, c) => { assert.equal(name, 'ff-pcm-output'); Class = c; }
  });
  const p = new Class({processorOptions: {channels:2, frames}});
  return {
    p, messages,
    render(n=3) {
      const out = [new Float32Array(n).fill(99), new Float32Array(n).fill(99)];
      assert.equal(p.process([], [out]), true);
      return out.map(c => Array.from(c));
    },
    send(a,b) { p.port.onmessage({data:[Float32Array.from(a),Float32Array.from(b)]}); },
    fill() { while (p.pending) this.send(new Float32Array(frames).fill(1), new Float32Array(frames).fill(2)); }
  };
}

test('stereo blocks are consumed once; a blocked producer yields silence and re-primes', () => {
  const x = processor();
  assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  assert.deepEqual(x.messages, ['pull','pull','pull']);
  for (let i=0;i<5;i++) assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  assert.equal(x.messages.length, 3);
  x.send([1,2,3,4], [11,12,13,14]);
  x.send([5,6,7,8], [15,16,17,18]);
  assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  x.send([9,10,11,12], [19,20,21,22]);
  assert.deepEqual(x.render(), [[1,2,3],[11,12,13]]);
  assert.deepEqual(x.render(), [[4,5,6],[14,15,16]]);
  assert.deepEqual(x.render(), [[7,8,9],[17,18,19]]);
  assert.deepEqual(x.render(4), [[10,11,12,0],[20,21,22,0]]);
  assert.equal(x.p.underruns, 1);
  assert.equal(x.p.target, 4);
  for(let i=0;i<100;i++) assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  assert.equal(x.p.pending, 4);
  for(let i=0;i<3;i++) x.send([21,22,23,24],[31,32,33,34]);
  assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  x.send([25,26,27,28],[35,36,37,38]);
  assert.deepEqual(x.render(), [[21,22,23],[31,32,33]]);
});

test('unsolicited and invalid blocks cannot grow the queue', () => {
  const x = processor();
  x.send([1,2,3,4],[1,2,3,4]);
  assert.equal(x.p.available,0);
  x.render();
  x.send([1],[1]);
  assert.equal(x.p.available,0);
  x.render();
  for(let i=0;i<20;i++) x.send([1,2,3,4],[1,2,3,4]);
  assert.equal(x.p.available,12);
  assert.equal(x.p.pending,0);
});

test('1024-frame mixer tolerates a 50 ms producer stall at 48 kHz', () => {
  const x = processor(1024);
  x.render(128);
  x.fill();
  for(let i=0;i<19;i++) {
    const out = x.render(128);
    assert.ok(out[0].every(v=>v===1));
    assert.ok(out[1].every(v=>v===2));
  }
  assert.equal(x.p.underruns,0);
  assert.equal(x.p.pending,3);
  x.fill();
  assert.ok(x.render(128)[0].every(v=>v===1));
});

test('adaptive buffer is bounded and returns to low latency after stable playback', () => {
  const x = processor(4, 8);
  x.render(4);
  for(let i=0;i<8;i++) {
    x.fill();
    x.render((x.p.target+1)*4);
    assert.ok(x.p.target<=6);
    assert.ok(x.p.pending<=6);
    assert.equal(x.p.available,0);
  }
  assert.equal(x.p.target,6);
  assert.equal(x.p.underruns,8);
  x.fill();
  for(let i=0;i<180;i++) {
    assert.ok(x.render(4)[0].every(v=>v===1));
    x.fill();
    assert.ok(x.p.available<=7*4);
  }
  assert.equal(x.p.target,3);
  assert.equal(x.p.underruns,8);
});

function bridge({reject=false, legacyMode=false}={}) {
  const events=[];
  let node;
  const legacy={bufferSize:4, connect:()=>events.push('legacy-connect'),
    disconnect:()=>events.push('legacy-disconnect'),
    onaudioprocess:e=>{events.push('mix'); e.outputBuffer.getChannelData(0).set([1,2,3,4]);}};
  const ctx={state:'running', sampleRate:48000, destination:{},
    audioWorklet:{addModule:async()=>{if(reject) throw Error('unsupported');}},
    createBuffer:(n,frames)=>{const a=Array.from({length:n},()=>new Float32Array(frames));return {getChannelData:c=>a[c]};}};
  const sdl={audio:{scriptProcessorNode:legacy},audioContext:ctx};
  const module={SDL2:sdl};
  class Node {
    constructor(){node=this;this.port={postMessage:(pcm,transfer)=>{events.push('pcm');this.pcm=pcm;assert.equal(transfer.length,2);},close:()=>events.push('close-port')};}
    connect(){events.push('node-connect');}
    disconnect(){events.push('node-disconnect');}
  }
  const sandbox={Module:module,location:{search:legacyMode?'?legacy_audio=1':''},
    document:{baseURI:'https://example.test/branches/highFPS/'},URL,URLSearchParams,AudioWorkletNode:Node,
    console:{log(){},warn(){events.push('warn');}}};
  vm.createContext(sandbox);
  vm.runInContext(src('audio.js'),sandbox);
  return {events,ctx,sandbox,get node(){return node;}};
}
const settle=()=>new Promise(resolve=>setImmediate(resolve));

test('bridge retains SDL mixer, clears every buffer, and restores legacy on processor error', async()=>{
  const b=bridge(); b.sandbox.ffInstallAudioWorklet(2); await settle();
  assert.deepEqual(b.events,['node-connect','legacy-disconnect']);
  b.node.port.onmessage({data:'pull'});
  assert.deepEqual(Array.from(b.node.pcm[0]),[1,2,3,4]);
  assert.deepEqual(Array.from(b.node.pcm[1]),[0,0,0,0]);
  b.node.port.onmessage({data:{type:'buffer-stats',target:4,underruns:1}});
  assert.equal(b.sandbox.Module.ffAudioStats.target,4);
  assert.equal(b.sandbox.Module.ffAudioStats.underruns,1);
  b.node.onprocessorerror(Error('test'));
  assert.equal(b.sandbox.Module.ffAudioStats.active,false);
  assert.deepEqual(b.events.slice(-4),['warn','close-port','node-disconnect','legacy-connect']);
});
test('failed or cancelled installation leaves SDL output untouched',async()=>{
  const a=bridge({reject:true});a.sandbox.ffInstallAudioWorklet(2);await settle();
  assert.deepEqual(a.events,['warn']);
  const b=bridge();b.sandbox.ffInstallAudioWorklet(2);b.sandbox.ffCloseAudioWorklet();await settle();
  assert.deepEqual(b.events,[]);
  const c=bridge({legacyMode:true});c.sandbox.ffInstallAudioWorklet(2);await settle();
  assert.deepEqual(c.events,[]);
});
test('shutdown closes the worklet without reconnecting the legacy graph',async()=>{
  const b=bridge();b.sandbox.ffInstallAudioWorklet(2);await settle();
  const callback=b.node.port.onmessage;
  b.sandbox.ffCloseAudioWorklet();callback({data:'pull'});
  assert.deepEqual(b.events,['node-connect','legacy-disconnect','close-port','node-disconnect']);
});
