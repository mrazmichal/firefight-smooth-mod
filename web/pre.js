// Fire Fight in the browser (phase 9): the module side of the page (web/index.html). Emscripten
// puts this at the start of firefight.js (--pre-js), so it sees the runtime: FS, IDBFS, the run
// dependencies and the game's exports.

// The preferences directory (settings, pilots, recorded demos) is SDL_GetPrefPath's, under
// /libsdl. IndexedDB keeps it: it loads before the game starts and saves after the game writes
// to it (ffPrefWritten).
Module.preRun = [].concat(Module.preRun || [], () => {
  FS.mkdir('/libsdl');
  FS.mount(IDBFS, {}, '/libsdl');
  addRunDependency('ff-pref');
  FS.syncfs(true, (error) => {
    ffPrefLoaded = !error;
    if (error) console.warn('Fire Fight: the saved settings do not load', error);
    if (ffPrefRestore() && ffPrefLoaded) ffPrefWritten();
    removeRunDependency('ff-pref');
  });
  // The soundtrack downloads in the background after the data. Until a track has arrived its
  // file is empty, and the game waits for it (CD::play).
  FS.mkdir('/music');
  for (const name of Module.ffTracks || [])
    FS.writeFile('/music/' + name, new Uint8Array(0));
});

// One track at a time, in the order of the list. When a track arrives the game starts it if it
// is waiting for it (ff_music_arrived in 1ss_song.cpp).
Module.postRun = [].concat(Module.postRun || [], async () => {
  for (const name of Module.ffTracks || []) {
    try {
      const response = await fetch('music/' + name);
      if (!response.ok)
        throw new Error(response.status + ' ' + response.statusText);
      const data = new Uint8Array(await response.arrayBuffer());
      if (ABORT || runtimeExited)
        return;
      FS.writeFile('/music/' + name, data);
      _ff_music_arrived();
    } catch (error) {
      console.warn('Fire Fight: music track ' + name + ' does not download', error);
    }
  }
});

// The game wrote to the preferences directory (browser_pref_written in compat/browser.cpp).
// Saved once the writes have settled, one save at a time, and at once when the page is hidden:
// a page may be closed at any time.
var ffPrefTimer = null;
var ffPrefSaving = false;
var ffPrefAgain = false;
var ffPrefLoaded = false;
const ffPrefPrefix = 'firefight.pref.pending.v1:';
// Same origin as the existing IDBFS saves; no account or server required.
function ffPrefPath(path) {
  return typeof path === 'string' && /^\/libsdl\/(?:[^/]+\/)*(?:pilot-[^/]+\.dat|settings\.ini)$/.test(path)
    && !path.split('/').some(p => p === '.' || p === '..');
}
function ffPrefJournal(path) {
  if (!ffPrefPath(path)) return;
  try {
    const bytes=FS.readFile(path);
    if(bytes.length>262144) return;
    let binary='';
    for(const byte of bytes) binary+=String.fromCharCode(byte);
    localStorage.setItem(ffPrefPrefix+path, JSON.stringify({
      mtime:FS.stat(path).mtime.getTime(), bytes:btoa(binary)
    }));
  } catch(error) {
    console.warn('Fire Fight: immediate preference backup unavailable',error);
  }
}
function ffPrefEntries() {
  const entries=[];
  try {
    for(let i=0;i<localStorage.length;i++) {
      const key=localStorage.key(i);
      if(key && key.startsWith(ffPrefPrefix) && ffPrefPath(key.slice(ffPrefPrefix.length)))
        entries.push([key,localStorage.getItem(key)]);
    }
  } catch(error) { console.warn('Fire Fight: preference backup unavailable',error); }
  return entries;
}
function ffPrefRestore() {
  let restored=false;
  for(const [key,value] of ffPrefEntries()) {
    try {
      const path=key.slice(ffPrefPrefix.length), data=JSON.parse(value);
      if(!data || !Number.isFinite(data.mtime) || typeof data.bytes!=='string' || data.bytes.length>350000) continue;
      const existing=FS.analyzePath(path).exists;
      // Do not replace a newer file loaded from IndexedDB.
      if(existing && FS.stat(path).mtime.getTime()>data.mtime) continue;
      const binary=atob(data.bytes);
      if(path.endsWith('.dat') && binary.length!==3388) continue;
      FS.mkdirTree(path.slice(0,path.lastIndexOf('/')));
      FS.writeFile(path,Uint8Array.from(binary,c=>c.charCodeAt(0)));
      FS.utime(path,data.mtime,data.mtime);
      restored=true;
    } catch(error) { console.warn('Fire Fight: preference recovery failed',error); }
  }
  return restored;
}
function ffPrefWritten(path) {
  ffPrefJournal(path);
  if(!ffPrefLoaded) return;
  clearTimeout(ffPrefTimer);
  ffPrefTimer=setTimeout(ffPrefSave,path && path.endsWith('.dat')?0:500);
}
function ffPrefSave() {
  clearTimeout(ffPrefTimer);
  ffPrefTimer=null;
  if(!ffPrefLoaded) return;
  if(ffPrefSaving) { ffPrefAgain=true; return; }
  ffPrefSaving=true;
  const pending=ffPrefEntries();
  FS.syncfs(false,error=>{
    if(error) console.warn('Fire Fight: the settings are not saved',error);
    else {
      try {
        for(const [key,value] of pending)
          if(localStorage.getItem(key)===value) localStorage.removeItem(key);
      } catch(error) { console.warn('Fire Fight: backup cleanup failed',error); }
    }
    ffPrefSaving=false;
    if(ffPrefAgain) { ffPrefAgain=false; ffPrefSave(); }
  });
}
addEventListener('visibilitychange',()=>{
  if(document.hidden && ffPrefTimer!==null) ffPrefSave();
});
addEventListener('pagehide',()=>{
  if(ffPrefTimer!==null) ffPrefSave();
});

// Record context loss even if the browser restores it before C++ resumes.
// The engine consumes the sticky flag at a render boundary; no GL work in
// these event handlers. A restored event does not clear the sticky loss:
// the renderer must abandon old names and rebuild before acknowledging it.
Module.ffGlContextLost = false;
Module.ffGlContextRestored = false;
// Event epochs are observations only: the n-th loss and the loss the last
// restore event answered. Recovery acknowledges a restore for its own epoch.
Module.ffGlLossEpoch = 0;
Module.ffGlRestoredEpoch = 0;
if (Module.canvas) {
  Module.canvas.addEventListener('webglcontextlost', (event) => {
    event.preventDefault();
    Module.ffGlContextLost = true;
    Module.ffGlContextRestored = false;
    ++Module.ffGlLossEpoch;
  });
  Module.canvas.addEventListener('webglcontextrestored', () => {
    if (Module.ffGlContextLost) {
      Module.ffGlContextRestored = true;
      Module.ffGlRestoredEpoch = Module.ffGlLossEpoch;
    }
  });
}


// Opt-in gameplay profiler. Queries are asynchronous: never gl.finish(), readPixels,
// or a blocking query result. Frame and per-batch queries use separate modes.
(function () {
  const mode = new URLSearchParams(location.search).get('profile');
  if (mode !== '1' && mode !== 'tiles' && mode !== 'split' && mode !== 'detail') return;
  const limit = mode === 'detail' ? 2048 : 8192, maxPending = 512;
  let gl = null, ext = null, pending = [], active = null, frame = null;
  let previous = null, samples = [], serial = 0, dropped = 0, paused = false;
  let lastStart = 0, lastUi = 0;
  let label = null;
  function abandon() {
    pending.forEach(p => { p.row.gpuValid = false; });
    if (frame) frame.gpuValid = false;
    pending = []; active = null; gl = ext = null;
  }
  function ensure() {
    const current = Module.canvas;
    if (gl && gl.isContextLost()) abandon();
    if (!gl && current) {
      gl = current.getContext('webgl2');
      if (gl && !gl.isContextLost()) ext = gl.getExtension('EXT_disjoint_timer_query_webgl2');
    }
    return !!(gl && ext && !gl.isContextLost());
  }
  function poll() {
    if (!gl || !ext || gl.isContextLost()) { if(gl && gl.isContextLost()) abandon(); return; }
    if (gl.getParameter(ext.GPU_DISJOINT_EXT)) {
      pending.forEach(p => { p.row.gpuValid = false; gl.deleteQuery(p.q); });
      pending = [];
      if (frame) frame.gpuValid = false;
      return;
    }
    while (pending.length && gl.getQueryParameter(pending[0].q, gl.QUERY_RESULT_AVAILABLE)) {
      const p = pending.shift();
      const ms = gl.getQueryParameter(p.q, gl.QUERY_RESULT) / 1e6;
      gl.deleteQuery(p.q);
      p.row[p.key] = (p.row[p.key] || 0) + ms;
      p.row.gpuResolved++;
    }
  }
  function beginQuery(key) {
    if (!frame || !ensure() || active) return;
    if (pending.length >= maxPending) { frame.gpuValid = false; dropped++; return; }
    const q = gl.createQuery();
    if (!q) { frame.gpuValid = false; return; }
    gl.beginQuery(ext.TIME_ELAPSED_EXT, q);
    frame.gpuExpected++;
    active = {q, row:frame, key};
  }
  function endQuery() {
    if (!active) return;
    if (gl && !gl.isContextLost()) {
      gl.endQuery(ext.TIME_ELAPSED_EXT);
      pending.push(active);
      active = null;
    } else abandon();
  }
  function begin() {
    endQuery(); poll();
    const now = performance.now();
    if (previous && lastStart) previous.intervalMs = now - lastStart;
    previous = null; lastStart = now;
    if (paused) { frame = null; return; }
    frame = {id:++serial, startMs:now, intervalMs:null, gpuValid:true,
      gpuExpected:0, gpuResolved:0, gpuFrameMs:null, gpuTileDrawMs:null, gpuSnapshotMs:null,
      gpuSceneMs:null,gpuPresentMs:null};
  }
  function finish(data) {
    endQuery();
    if (!frame) return;
    Object.assign(frame,data);
    frame.cpuWorkMs = performance.now() - frame.startMs;
    if (!ext) frame.gpuValid = false;
    samples.push(frame); previous = frame; frame = null;
    if (samples.length > limit) samples.splice(0, samples.length - limit);
    const now=performance.now();
    if (label && now-lastUi>500) {
      lastUi=now;
      const recent=samples.slice(-120).filter(s=>s.intervalMs!==null);
      const mean=key=>recent.length?recent.reduce((a,s)=>a+(s[key]||0),0)/recent.length:0;
      const gpu=recent.filter(s=>s.gpuValid&&s.gpuExpected>0&&s.gpuExpected===s.gpuResolved);
      const key=mode==='1'||mode==='detail'?'gpuFrameMs':'gpuTileDrawMs';
      const gpuMean=gpu.length?gpu.reduce((a,s)=>a+(mode==='split'?
        (s.gpuSceneMs||0)+(s.gpuPresentMs||0):(s[key]||0)),0)/gpu.length:null;
      label.textContent=paused?'Profile paused':('Profile '+samples.length+' | '+mean('intervalMs').toFixed(2)+' ms frame | CPU '+mean('cpuWorkMs').toFixed(2)+' ms | GPU '+(gpuMean===null?'n/a':gpuMean.toFixed(2)+' ms'));
    }
  }
  function data() {
    poll();
    return {version:1,mode,extension:!!ext,droppedQueries:dropped,userAgent:navigator.userAgent,
      drawable:Module.canvas?[Module.canvas.width,Module.canvas.height]:null,
      samples:samples.map(s=>({...s,gpuComplete:s.gpuValid&&s.gpuExpected>0&&s.gpuResolved===s.gpuExpected}))};
  }
  function download() {
    const url=URL.createObjectURL(new Blob([JSON.stringify(data(),null,2)],{type:'application/json'}));
    const a=document.createElement('a'); a.href=url; a.download='firefight-profile-'+mode+'.json'; a.click();
    setTimeout(()=>URL.revokeObjectURL(url),1000);
  }
  const api={begin,finish,detail:mode==='detail',render:()=>{if(mode==='1'||mode==='detail')beginQuery('gpuFrameMs');},
    tileBegin:kind=>{
      if(mode==='tiles' && kind<2)beginQuery(kind===0?'gpuSnapshotMs':'gpuTileDrawMs');
      if(mode==='split' && kind>=2)beginQuery(kind===2?'gpuSceneMs':'gpuPresentMs');
    },
    tileEnd:()=>{if(mode==='tiles'||mode==='split')endQuery();},data,download,
    pause:()=>{paused=true;},resume:()=>{paused=false;},
    reset:()=>{samples=[];previous=null;dropped=0;},abandon};
  Module['ffProfiler']=api;
  window.ffProfile=api;
  function install() {
    const bar=document.createElement('div');
    bar.style.cssText='position:fixed;bottom:4px;left:4px;z-index:2147483647;background:#111;color:#fff;padding:5px;font:12px monospace;display:flex;gap:6px;align-items:center;';
    label=document.createElement('span'); label.textContent='Profile ready'; bar.appendChild(label);
    for(const [name,fn] of [['Reset',api.reset],['Pause/resume',()=>{paused=!paused;label.textContent=paused?'Profile paused':'Profile recording';}],['Download JSON',download]]) {
      const b=document.createElement('button');b.textContent=name;b.onclick=fn;bar.appendChild(b);
    }
    document.body.appendChild(bar);
  }
  if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',install,{once:true});else install();
})();
