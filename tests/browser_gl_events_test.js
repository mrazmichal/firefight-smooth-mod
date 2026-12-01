// Exercise the actual pre.js event handlers without a browser or GL context.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const source = fs.readFileSync(path.join(__dirname, '../web/pre.js'), 'utf8');
const start = source.indexOf('Module.ffGlContextLost = false;');
assert.ok(start >= 0);
const listeners = {};
const Module = {canvas: {addEventListener(name, callback) {
  assert.ok(!listeners[name]);
  listeners[name] = callback;
}}};
vm.runInNewContext(source.slice(start), {Module});
const state = (lost, restored) => {
  assert.equal(Module.ffGlLossEpoch, lost);
  assert.equal(Module.ffGlRestoredEpoch, restored);
  assert.equal(Module.ffGlContextLost, lost !== 0);
};
let prevented = 0;
const lose = () => listeners.webglcontextlost({preventDefault() { ++prevented; }});
const restore = () => listeners.webglcontextrestored();
state(0, 0);
restore(); state(0, 0);
lose(); state(1, 0);
restore(); state(1, 1);
restore(); state(1, 1);
lose(); state(2, 1);
restore(); state(2, 2);
assert.equal(prevented, 2);
const noCanvas = {};
vm.runInNewContext(source.slice(start), {Module: noCanvas});
assert.equal(noCanvas.ffGlContextLost, false);
assert.equal(noCanvas.ffGlLossEpoch, 0);
assert.equal(noCanvas.ffGlRestoredEpoch, 0);
console.log('WebGL event epochs and sticky loss passed');
