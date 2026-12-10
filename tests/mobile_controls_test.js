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
assert.deepEqual(t.sampleSticks(up,right,5),[t.FWD|t.FIRE|t.COMBAT,1000,0,5,0,0]);
assert.deepEqual(t.sampleSticks(up,right,5,true),[t.FWD|t.FIRE|t.TURBO|t.COMBAT,1000,0,5,0,0]);
assert.deepEqual(t.sampleSticks(outer,idle),[t.FWD|t.COMBAT,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(idle,idle,0,true),[t.TURBO,0,0,0,0,0]);
// BOOST is a held action, never latched across samples or other commands.
for(const held of [false,true,true,false,false,true,false]){
  assert.equal(t.sampleSticks(outer,right,9,held)[0]&t.TURBO,held?t.TURBO:0);
}
assert.equal(t.sampleSticks(outer,right)[0]&t.TURBO,0);
assert.deepEqual(t.sampleSticks(outer,aim),[t.FWD|t.COMBAT,500,0,0,0,0]);
assert.deepEqual(t.sampleSticks(idle,idle),[0,0,0,0,0,0]);
for(const v of [.12,.2,.599,.60]) {
  const left=t.leftRadial(0,-v);
  assert.equal(left.moving,false);
  assert.deepEqual(t.sampleSticks(left,aim),[t.COMBAT,500,0,0,0,0]);
}
assert.equal(t.leftRadial(0,-.601).moving,true);
assert.equal(t.radial(0,-.149,false).moving,false);
assert.equal(t.radial(0,-.150,false).moving,false);
assert.equal(t.radial(0,-.151,false).moving,true);
assert.deepEqual(t.sampleSticks(idle,t.radial(.149,0,false)),[0,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(idle,t.radial(.151,0,false)),[t.COMBAT,151,0,0,0,0]);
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
assert.deepEqual(t.sampleSticks(t.leftRadial(0,-.601),idle),[t.FWD|t.COMBAT,0,0,0,0,0]);
// Every left sector remains ship-relative through right-stick press, aim,
// fire and release, with and without boost. No travel heading may be sent.
const expected=[t.FWD,t.FWD|t.RIGHT,t.RIGHT,t.BACK|t.RIGHT,t.BACK,t.BACK|t.LEFT,t.LEFT,t.FWD|t.LEFT];
for(let i=0;i<8;i++){
  const a=i*Math.PI/4,left=t.leftRadial(Math.sin(a),-Math.cos(a));
  for(const [rs,held] of [[idle,false],[idle,true],[aim,true],[right,true],[idle,false]])
    for(const boost of [false,true]){
      const packet=t.sampleSticks(left,rs,0,boost,held);
      assert.equal(packet[0]&15,expected[i]);
      assert.equal(packet[0]&t.COMBAT,t.COMBAT);
      assert.equal(packet[0]&t.FIRE,rs.active?t.FIRE:0);
      assert.equal(packet[0]&t.TURBO,boost?t.TURBO:0);
      assert.deepEqual(packet.slice(1),[rs.moving?Math.round(rs.x*1000):0,rs.moving?Math.round(rs.y*1000):0,0,0,0]);
    }
}
assert.deepEqual(t.sampleSticks(idle,idle,0,false,true),[t.COMBAT,0,0,0,0,0]);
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
