const assert=require('node:assert/strict');
const t=require('../web/mobile.js');
const near=(a,b)=>assert.ok(Math.abs(a-b)<1e-8);
let r=t.radial(0,-.05,false);assert.equal(r.moving,false);
r=t.radial(0,-.5,false);assert.equal(r.moving,true);assert.equal(r.active,false);
r=t.radial(0,-.899,false);assert.equal(r.active,false);
r=t.radial(0,-.90,false);assert.equal(r.active,true);
r=t.radial(0,-.85,r.active);assert.equal(r.active,true);
r=t.radial(0,-.80,r.active);assert.equal(r.active,true);
r=t.radial(0,-.799,r.active);assert.equal(r.active,false);
r=t.radial(-.7,.7,false);assert.equal(r.active,true);
r=t.radial(3,4,false);near(Math.hypot(r.x,r.y),1);assert.equal(r.active,true);
r=t.radial(0,0,true);assert.equal(r.active,false);assert.equal(r.moving,false);
for(const [w,h] of [[800,360],[640,360],[480,360],[360,800]]){
  const f=t.fitPicture(w,h);near(f.w/f.h,t.pictureWidthFor(w,h)/400);near(f.x*2+f.w,w);near(f.y*2+f.h,h);
  assert.ok(f.w<=w+1e-8&&f.h<=h+1e-8);
}
assert.equal(t.autoTouch(5,true,false),true);assert.equal(t.autoTouch(10,false,true),false);
assert.equal(t.autoTouch(0,true,false),false);
for(const choice of [null,'','auto','invalid']) assert.equal(t.initialMode(choice),'auto');
assert.equal(t.initialMode('touch'),'touch');assert.equal(t.initialMode('desktop'),'desktop');
assert.equal(t.pictureWidthFor(2400,1080),712);
assert.equal(t.pictureWidthFor(1920,1080),712);
assert.equal(t.pictureWidthFor(2560,1080),712);
assert.equal(t.pictureWidthFor(1080,2400),712);
assert.equal(t.pictureWidthFor(480,360),640);
assert.equal(t.pictureWidthFor(4000,400),712);
assert.equal(t.pictureWidthFor(660,400),660);
assert.equal(t.pictureWidthFor(700,400),700);
for(let w=400;w<=4000;w++) assert.ok(t.pictureWidthFor(w,400)<=712);
const phone=t.fitPicture(2400,1080);near(phone.h,1080);near(phone.x,238.8);near(phone.w,1922.4);
const idle=t.radial(0,0,false);
function at(deg,radius,was=false){
  const a=deg*Math.PI/180;
  return t.radial(radius*Math.sin(a),-radius*Math.cos(a),was);
}
for(let deg=.125;deg<360;deg+=.5){
  for(const [radius,was,active] of [[.049,false,false],[.051,false,false],[.5,false,false],[.899,false,false],[.901,false,true],[.85,true,true],[.799,true,false],[1,false,true]]){
    const s=at(deg,radius,was);
    assert.equal(s.moving,radius>.05);
    assert.equal(s.active,active);
    const x=radius>.05?Math.round(s.x*1000):0,y=radius>.05?Math.round(s.y*1000):0;
    assert.deepEqual(t.sampleSticks(s,idle,9),[active?t.TURBO:0,0,0,9,x,y]);
    assert.deepEqual(t.sampleSticks(idle,s,9),[active?t.FIRE:0,x,y,9,0,0]);
  }
}
for(let a=0;a<8;a++){
  for(let b=0;b<8;b++){
    const left=at(a*45,1),right=at(b*45,1);
    assert.deepEqual(t.sampleSticks(left,right),[t.TURBO|t.FIRE,Math.round(right.x*1000),Math.round(right.y*1000),0,Math.round(left.x*1000),Math.round(left.y*1000)]);
  }
}
assert.deepEqual(t.sampleSticks(idle,idle),[0,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(t.radial(0,0,true),t.radial(0,0,true)),[0,0,0,0,0,0]);
const locked=t.fitPicture(800,400,712); near(locked.w/locked.h,712/400);
const inv=t.inventoryHitAreas(100,10,120,44);
assert.deepEqual(inv,[{x:100,y:10,w:40,h:44},{x:140,y:10,w:40,h:44},{x:180,y:10,w:40,h:44}]);
const narrow=t.inventoryHitAreas(5,10,55,44);
near(narrow[0].x+narrow[0].w,narrow[1].x);
near(narrow[1].x+narrow[1].w,narrow[2].x);
near(narrow[2].x+narrow[2].w,60);
const rect={left:100,top:50,width:600,height:300};
assert.deepEqual(t.menuGesture({x:400,y:200},{x:400,y:200},rect),[1,5000,5000,0]);
assert.deepEqual(t.menuGesture({x:400,y:250},{x:400,y:100},rect),[2,5000,1667,-5000]);
assert.deepEqual(t.menuGesture({x:300,y:200},{x:450,y:200},rect),[3,5833,5000,0]);
assert.equal(t.menuGesture({x:0,y:0},{x:0,y:0},{width:0,height:0}),null);
// Floating origins start neutral, keep screen-space direction across the
// center seam, and preserve the original radial activation thresholds.
for(const origin of [{x:2,y:3},{x:350,y:180},{x:799,y:355}]){
  for(const radius of [45.6,72,96]){
    assert.deepEqual(t.floatingRadial(origin,origin.x,origin.y,radius,false),t.radial(0,0,false));
    for(const [x,y,was] of [[.5,0,false],[0,-.95,false],[-.85,0,true],[.79,0,true],[0,2,false]]){
      const f=t.floatingRadial(origin,origin.x+x*radius,origin.y+y*radius,radius,was);
      const expected=t.radial(x,y,was);
      near(f.x,expected.x);near(f.y,expected.y);
      assert.equal(f.moving,expected.moving);assert.equal(f.active,expected.active);
      assert.deepEqual(t.sampleSticks(f,idle),t.sampleSticks(expected,idle));
    }
  }
}
assert.deepEqual(t.floatingRadial({x:1,y:1},2,3,0,false),t.radial(0,0,false));
// Reset is available only in the touch single-player mission list, outside native menus.
for(let mask=0;mask<32;mask++){
  const flags=Array.from({length:5},(_,i)=>!!(mask&(1<<i)));
  assert.equal(t.canResetProgress(...flags),mask===7);
}
// Fixed CSS-pixel dimensions reproduce the previous 800 x 360 viewport sizes.
// The visual knob and origin marker do not depend on the user-selected travel scale.
const css=require('node:fs').readFileSync(require('node:path').join(__dirname,'../web/mobile.css'),'utf8');
const knobRule=css.match(/\.ff-stick \.knob\s*\{([^}]+)\}/)[1];
const centerRule=css.match(/\.ff-stick-center\s*\{([^}]+)\}/)[1];
assert.ok(!/var\(--stick(?:-scale)?\)/.test(knobRule));
const fixedDiameter=Number(css.match(/--stick-base:([\d.]+)px;/)[1]);
const fixedKnob=Number(knobRule.match(/width:([\d.]+)px;/)[1]);
assert.ok(knobRule.includes('height:'+fixedKnob+'px;'));
assert.ok(css.includes('--stick-scale:1; --stick-base:249.50268px;'));
const previousBase=Math.max(159.6,Math.min(.77007*360,.756*800,336));
near(fixedDiameter,previousBase*.9);
near(fixedKnob,previousBase*.20475+.351);
assert.ok(knobRule.includes('font-size:16.2px'));
assert.ok(centerRule.includes('width:10px; height:10px'));
for(const value of [null,undefined,'','bad',NaN,Infinity]) assert.equal(t.stickSizePercent(value),100);
for(const [value,expected] of [[0,50],[49,50],[52,50],[53,55],['125',125],[151,150]]) assert.equal(t.stickSizePercent(value),expected);
for(let percent=50;percent<=150;percent+=5){
  const scale=t.stickScale(percent);near(scale,percent/100);
  const radius=fixedDiameter*scale/2;
  near(radius,previousBase*.9*percent/200);
  const origin={x:100,y:100};
  assert.equal(t.floatingRadial(origin,100+.049*radius,100,radius,false).moving,false);
  assert.equal(t.floatingRadial(origin,100+.051*radius,100,radius,false).moving,true);
  assert.equal(t.floatingRadial(origin,100+.901*radius,100,radius,false).active,true);
  assert.equal(t.floatingRadial(origin,100+.79*radius,100,radius,true).active,false);
  assert.equal(t.floatingRadial(origin,100+.81*radius,100,radius,true).active,true);
}
// Pause remains reachable when steering is disabled by a paused mission.
assert.deepEqual(t.systemVisibility(false,false,false,true,false),{pause:true,objective:false,size:false});
assert.deepEqual(t.systemVisibility(false,false,false,false,false),{pause:false,objective:false,size:false});
assert.deepEqual(t.systemVisibility(true,false,false,true,true),{pause:true,objective:true,size:true});
assert.deepEqual(t.systemVisibility(true,false,false,true,false),{pause:true,objective:false,size:true});
for(let mask=0;mask<32;mask++){
  const [playing,menu,dialog,pause,objective]=Array.from({length:5},(_,i)=>!!(mask&(1<<i)));
  const v=t.systemVisibility(playing,menu,dialog,pause,objective);
  assert.equal(v.pause,!menu&&!dialog&&pause);
  assert.equal(v.objective,!menu&&!dialog&&playing&&objective);
  assert.equal(v.size,!menu&&!dialog&&playing);
}
// The preview shares the real stick's dimensions and unscaled knob, and
// is contained in the size modal instead of entering gameplay input state.
const script=require('node:fs').readFileSync(require('node:path').join(__dirname,'../web/mobile.js'),'utf8');
assert.ok(script.includes("element('div','ff-size-preview',sizeDialog)"));
assert.ok(script.includes("stickVisual(sizePreview,'left','✥',true)"));
assert.ok(script.includes("stickVisual(sizePreview,'right','⊕',true)"));
assert.ok(script.includes('function closeSizeDialog(){sizeDialogOpen=false;sizePause.setOpen(false);sizeDialog.hidden=true;}'));
assert.ok(css.includes('.ff-stick { position:absolute; width:var(--stick); height:var(--stick);'));
assert.ok(css.includes('.ff-stick-preview-ring { position:absolute; inset:0;'));
assert.ok(css.includes('border:2px dashed'));
assert.ok(css.includes('#ff-touch button.ff-danger { background:var(--ui-bg); border-color:#e66a63; color:#ff8980; }'));
// The modal emits ordinary Pause pulses, with an engine acknowledgement.
function pauseFixture(){const p=t.sizePauseController();p.tick(0,0,1,false,true);return p;}
{
  const p=pauseFixture();p.setOpen(true);
  assert.equal(p.scan(),69);assert.equal(p.scan(),0);
  p.tick(0,1,1,true,true);assert.equal(p.scan(),0);
  p.setOpen(false);assert.equal(p.scan(),69);assert.equal(p.scan(),0);
  p.tick(1,0,1,true,true);assert.equal(p.scan(),0);
}
{
  // Close before the first pulse is consumed, including network latency.
  const p=pauseFixture();p.setOpen(true);assert.equal(p.scan(),69);
  p.setOpen(false);assert.equal(p.scan(),0);
  p.tick(0,0,1,false,true);assert.equal(p.scan(),0);
  p.tick(0,1,1,true,true);assert.equal(p.scan(),69);
  p.tick(1,0,1,true,true);assert.equal(p.scan(),0);
}
{
  // Existing or competing remote pause never belongs to the modal.
  const p=pauseFixture();p.tick(0,2,1,false,true);
  p.setOpen(true);assert.equal(p.scan(),0);p.setOpen(false);assert.equal(p.scan(),0);
  p.tick(2,0,1,false,true);p.setOpen(true);assert.equal(p.scan(),69);
  p.tick(0,2,1,true,true);p.setOpen(false);assert.equal(p.scan(),0);
}
{
  // Fade rejects the key. Retry only after it becomes legal.
  const p=pauseFixture();p.setOpen(true);assert.equal(p.scan(),69);
  p.tick(0,0,1,true,false);assert.equal(p.scan(),0);
  p.tick(0,0,1,false,true);assert.equal(p.scan(),69);
  p.tick(0,1,1,true,true);p.setOpen(false);assert.equal(p.scan(),69);
  p.tick(1,1,1,true,false);assert.equal(p.scan(),0);
  p.tick(1,1,1,false,true);assert.equal(p.scan(),69);
  p.clear();assert.equal(p.scan(),0);
}
console.log('mobile controls math, joystick sizing, preview, pause ownership and contextual button visibility: OK');

// Mouse mode fires on any non-neutral aim and retains the left-stick turbo threshold.
assert.equal(t.controlMode(null),'keyboard');
assert.equal(t.controlMode('unknown'),'keyboard');
assert.equal(t.controlMode('mouse'),'mouse');
assert.deepEqual(t.sampleSticks(t.radial(.5,0,false),t.radial(0,-.2,false),0,'mouse'),[t.MOUSE_MODE|t.FIRE,0,-200,0,500,0]);
assert.deepEqual(t.sampleSticks(t.radial(1,0,false),t.radial(0,0,false),0,'mouse'),[t.MOUSE_MODE|t.TURBO,0,0,0,1000,0]);
assert.deepEqual(t.sampleSticks(t.radial(0,0,false),t.radial(.01,0,false),0,'mouse'),[t.MOUSE_MODE,0,0,0,0,0]);

// Boost lock suppresses the momentary Shift action at every stick position.
assert.equal(t.boostLock('1'),true);
assert.equal(t.boostLock('0'),false);
assert.equal(t.boostLock(null),false);
for(const mode of ['keyboard','mouse']){
  const modeBit=mode==='mouse'?t.MOUSE_MODE:0;
  const idle=t.radial(0,0,false), edge=t.radial(1,0,false);
  assert.equal(t.sampleSticks(idle,idle,0,mode,true)[0],modeBit|t.BOOST_LOCK);
  assert.equal(t.sampleSticks(edge,idle,0,mode,true)[0],modeBit|t.BOOST_LOCK);
  assert.equal(t.sampleSticks(edge,idle,0,mode,false)[0],modeBit|t.TURBO);
  for(let deg=0;deg<360;deg+=5){
    for(const [radius,was] of [[0,false],[.5,false],[.899,false],[.901,false],[.85,true],[.799,true],[1,false],[2,true]]){
      const left=at(deg,radius,was);
      for(const right of [idle,t.radial(.5,0,false),edge]){
        const unlocked=t.sampleSticks(left,right,9,mode,false);
        assert.equal(unlocked[0]&t.TURBO,left.active?t.TURBO:0);
        for(const lock of [true,'1']){
          const expected=[(unlocked[0]&~t.TURBO)|t.BOOST_LOCK,...unlocked.slice(1)];
          assert.deepEqual(t.sampleSticks(left,right,9,mode,lock),expected);
        }
      }
    }
  }
}
