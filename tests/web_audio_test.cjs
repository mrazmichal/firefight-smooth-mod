const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const src = name => fs.readFileSync(path.join(__dirname, '../web', name), 'utf8');

function processor() {
  let Class;
  const messages = [];
  class Base {
    constructor() { this.port = {postMessage: value => messages.push(value)}; }
  }
  vm.runInNewContext(src('audio-worklet.js'), {
    AudioWorkletProcessor: Base, Float32Array,
    registerProcessor: (name, c) => { assert.equal(name, 'ff-pcm-output'); Class = c; }
  });
  const p = new Class({processorOptions: {channels:2, frames:4}});
  return {
    p, messages,
    render(n=3) {
      const out = [new Float32Array(n).fill(99), new Float32Array(n).fill(99)];
      assert.equal(p.process([], [out]), true);
      return out.map(c => Array.from(c));
    },
    send(a,b) { p.port.onmessage({data:[Float32Array.from(a),Float32Array.from(b)]}); }
  };
}

test('stereo blocks are consumed once; a blocked producer yields silence and re-primes', () => {
  const x = processor();
  assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  assert.deepEqual(x.messages, ['pull']);
  for (let i=0;i<5;i++) assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  assert.equal(x.messages.length, 1);
  x.send([1,2,3,4], [11,12,13,14]);
  assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  x.send([5,6,7,8], [15,16,17,18]);
  assert.deepEqual(x.render(), [[1,2,3],[11,12,13]]);
  assert.deepEqual(x.render(), [[4,5,6],[14,15,16]]);
  assert.deepEqual(x.render(), [[7,8,0],[17,18,0]]);
  for(let i=0;i<100;i++) assert.deepEqual(x.render(), [[0,0,0],[0,0,0]]);
  assert.equal(x.messages.length, 3);
  x.send([21,22,23,24],[31,32,33,34]);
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
  x.send([1,2,3,4],[1,2,3,4]);
  for(let i=0;i<20;i++) x.send([1,2,3,4],[1,2,3,4]);
  assert.equal(x.p.available,4);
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
  b.node.onprocessorerror(Error('test'));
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
