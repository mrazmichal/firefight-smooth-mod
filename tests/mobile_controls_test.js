const assert=require('node:assert/strict');
const t=require('../web/mobile.js');
const near=(a,b)=>assert.ok(Math.abs(a-b)<1e-8);
let r=t.radial(0,-.15,false);assert.equal(r.moving,false);
r=t.radial(0,-.5,false);assert.equal(t.movement(r),t.FWD);assert.equal(r.active,false);
r=t.radial(0,-.749,false);assert.equal(r.active,false);
r=t.radial(0,-.75,false);assert.equal(r.active,true);assert.equal(t.movement(r),t.FWD);
r=t.radial(0,-.65,r.active);assert.equal(r.active,true);
r=t.radial(0,-.60,r.active);assert.equal(r.active,true);
r=t.radial(0,-.599,r.active);assert.equal(r.active,false);
for(const [x,y,bits] of [[0,-1,t.FWD],[1,-1,t.FWD|t.RIGHT],[1,0,t.RIGHT],[1,1,t.BACK|t.RIGHT],[0,1,t.BACK],[-1,1,t.BACK|t.LEFT],[-1,0,t.LEFT],[-1,-1,t.FWD|t.LEFT]]) {
  assert.equal(t.movement(t.leftRadial(x,y)),bits);
  assert.equal(t.movement(t.leftRadial(x*.2,y*.2)),0);
  assert.equal(t.movement(t.leftRadial(x*.61,y*.61)),bits);
}
r=t.radial(3,4,false);near(Math.hypot(r.x,r.y),1);assert.equal(r.active,true);
r=t.radial(0,0,true);assert.equal(r.active,false);assert.equal(t.movement(r),0);
for(const [w,h] of [[800,360],[640,360],[480,360],[360,800]]){
  const f=t.fitPicture(w,h);near(f.w/f.h,t.pictureWidthFor(w,h)/400);near(f.x*2+f.w,w);near(f.y*2+f.h,h);
  assert.ok(f.w<=w+1e-8&&f.h<=h+1e-8);
}
assert.equal(t.autoTouch(5,true,false),true);assert.equal(t.autoTouch(10,false,true),false);
assert.equal(t.autoTouch(0,true,false),false);
for(const choice of [null,'','auto','invalid']) assert.equal(t.initialMode(choice),'auto');
assert.equal(t.initialMode('touch'),'touch');assert.equal(t.initialMode('desktop'),'desktop');
assert.equal(t.pictureWidthFor(2400,1080),708);
assert.equal(t.pictureWidthFor(1920,1080),708);
assert.equal(t.pictureWidthFor(2560,1080),708);
assert.equal(t.pictureWidthFor(1080,2400),708);
assert.equal(t.pictureWidthFor(480,360),640);
assert.equal(t.pictureWidthFor(4000,400),708);
assert.equal(t.pictureWidthFor(660,400),660);
assert.equal(t.pictureWidthFor(700,400),700);
for(let w=400;w<=4000;w++) assert.ok(t.pictureWidthFor(w,400)/400<=16/9);
const phone=t.fitPicture(2400,1080);near(phone.h,1080);near(phone.x,244.2);near(phone.w,1911.6);
const idle=t.radial(0,0,false),outer=t.leftRadial(0,-1),aim=t.radial(.5,0,false);
const up=t.leftRadial(0,-.7),right=t.radial(1,0,false);
assert.deepEqual(t.sampleSticks(up,right,5),[t.FWD|t.FIRE|t.TURN_RIGHT,0,0,5,0,0]);
assert.deepEqual(t.sampleSticks(up,right,5,true),[t.FWD|t.FIRE|t.TURBO|t.TURN_RIGHT,0,0,5,0,0]);
assert.deepEqual(t.sampleSticks(outer,idle),[t.FWD,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(idle,idle,0,true),[t.TURBO,0,0,0,0,0]);
// BOOST is a held action, never latched across samples or other commands.
for(const held of [false,true,true,false,false,true,false]){
  assert.equal(t.sampleSticks(outer,right,9,held)[0]&t.TURBO,held?t.TURBO:0);
}
assert.equal(t.sampleSticks(outer,right)[0]&t.TURBO,0);
assert.deepEqual(t.sampleSticks(outer,aim),[t.FWD|t.TURN_RIGHT,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(idle,idle),[0,0,0,0,0,0]);
for(const v of [.12,.2,.599,.60]) {
  const left=t.leftRadial(0,-v);
  assert.equal(left.moving,false);
  assert.deepEqual(t.sampleSticks(left,aim),[t.TURN_RIGHT,0,0,0,0,0]);
}
assert.equal(t.leftRadial(0,-.601).moving,true);
assert.equal(t.radial(0,-.149,false).moving,false);
assert.equal(t.radial(0,-.150,false).moving,false);
assert.equal(t.radial(0,-.151,false).moving,true);
assert.deepEqual(t.sampleSticks(idle,t.radial(.149,0,false)),[0,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(idle,t.radial(.151,0,false)),[t.TURN_RIGHT,0,0,0,0,0]);
// Verify all eight angular transitions at three radii, plus the full circle.
const bounds=[30,67.5,112.5,150,210,247.5,292.5,330];
const sectors=[t.FWD,t.FWD|t.RIGHT,t.RIGHT,t.BACK|t.RIGHT,t.BACK,t.BACK|t.LEFT,t.LEFT,t.FWD|t.LEFT,t.FWD];
function at(deg,radius){const a=deg*Math.PI/180;return t.leftRadial(radius*Math.sin(a),-radius*Math.cos(a));}
for(const radius of [.601,.8,1]){
  for(let i=0;i<bounds.length;i++){
    assert.equal(t.movement(at(bounds[i]-.001,radius)),sectors[i]);
    assert.equal(t.movement(at(bounds[i]+.001,radius)),sectors[i+1]);
  }
  for(let deg=.125;deg<360;deg+=.25){
    const i=bounds.findIndex(b=>deg<b);
    assert.equal(t.movement(at(deg,radius)),sectors[i<0?8:i]);
  }
}
for(let deg=0;deg<360;deg+=5){
  assert.equal(t.movement(at(deg,.599)),0);
  const a=deg*Math.PI/180;
  const inner=t.radial(.149*Math.sin(a),-.149*Math.cos(a),false);
  const outer=t.radial(.151*Math.sin(a),-.151*Math.cos(a),false);
  assert.equal(inner.moving,false);
  assert.equal(outer.moving,true);
  assert.equal(outer.active,false);
}
assert.deepEqual(t.sampleSticks(t.leftRadial(0,-.601),idle),[t.FWD,0,0,0,0,0]);
// Sweep the entire right stick at several radii and verify fire hysteresis
// separately from stateless turning. Up is neutral; down splits left/right.
function rightAt(deg,radius,was=false){
  const a=deg*Math.PI/180;
  return t.radial(radius*Math.sin(a),-radius*Math.cos(a),was);
}
for(const [radius,was,fire] of [[.149,false,0],[.151,false,0],[.5,false,0],[.75,false,t.FIRE],[.65,true,t.FIRE],[.59,true,0],[1,false,t.FIRE]]){
  for(let deg=.125;deg<360;deg+=.25){
    const turn=radius<=.15||deg<30||deg>330?0:deg<180?t.TURN_RIGHT:t.TURN_LEFT;
    const rs=rightAt(deg,radius,was);
    // Use the axis-aligned checks above for the exact .75 threshold;
    // floating-point polar conversion can move it by one ULP.
    const expectedFire=radius===.75?(rs.active?t.FIRE:0):fire;
    assert.equal(t.turning(rs),turn);
    assert.deepEqual(t.sampleSticks(idle,rs),[turn|expectedFire,0,0,0,0,0]);
  }
}
for(const [deg,turn] of [[29.999,0],[30.001,t.TURN_RIGHT],[179.999,t.TURN_RIGHT],[180.001,t.TURN_LEFT],[329.999,t.TURN_LEFT],[330.001,0]])
  assert.equal(t.turning(rightAt(deg,.5)),turn);
assert.equal(t.turning(t.radial(0,1,false)),t.TURN_RIGHT);
assert.equal(t.turning(t.radial(0,-1,false)),0);
assert.deepEqual(t.sampleSticks(idle,t.radial(0,-1,false)),[t.FIRE,0,0,0,0,0]);
// Verify immediate direction reversal, without turn hysteresis.
for(const deg of [179.999,180.001,179.999,180.001])
  assert.equal(t.turning(rightAt(deg,.5)),deg<180?t.TURN_RIGHT:t.TURN_LEFT);
// All movement/turn/fire/boost combinations preserve independent actions.
const expected=[t.FWD,t.FWD|t.RIGHT,t.RIGHT,t.BACK|t.RIGHT,t.BACK,t.BACK|t.LEFT,t.LEFT,t.FWD|t.LEFT];
for(let i=0;i<8;i++){
  const a=i*Math.PI/4,left=t.leftRadial(Math.sin(a),-Math.cos(a));
  for(const [rs,turn] of [[idle,0],[rightAt(0,1),0],[rightAt(90,.5),t.TURN_RIGHT],[rightAt(270,1),t.TURN_LEFT],[rightAt(135,1),t.TURN_RIGHT],[idle,0]])
    for(const boost of [false,true]){
      assert.deepEqual(t.sampleSticks(left,rs,9,boost),[expected[i]|turn|(rs.active?t.FIRE:0)|(boost?t.TURBO:0),0,0,9,0,0]);
    }
}
const locked=t.fitPicture(800,400,708); near(locked.w/locked.h,708/400);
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
console.log('mobile controls math: OK');
