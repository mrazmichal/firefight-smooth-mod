const assert=require('node:assert/strict');
const t=require('../web/mobile.js');
const near=(a,b)=>assert.ok(Math.abs(a-b)<1e-8);
let r=t.radial(0,-.15,false);assert.equal(r.moving,false);
r=t.radial(0,-.5,false);assert.equal(r.moving,true);assert.equal(r.active,false);
r=t.radial(0,-.749,false);assert.equal(r.active,false);
r=t.radial(0,-.75,false);assert.equal(r.active,true);
r=t.radial(0,-.65,r.active);assert.equal(r.active,true);
r=t.radial(0,-.60,r.active);assert.equal(r.active,true);
r=t.radial(0,-.599,r.active);assert.equal(r.active,false);
r=t.radial(3,4,false);near(Math.hypot(r.x,r.y),1);assert.equal(r.active,true);
r=t.radial(0,0,true);assert.equal(r.active,false);assert.equal(r.moving,false);
// Four buttons, opposing directions cancel, adjacent buttons combine.
const keys=[t.FWD,t.BACK,t.LEFT,t.RIGHT];
for(let mask=0;mask<16;mask++){
  const held=keys.filter((_,i)=>mask&(1<<i));
  const expected=(held.includes(t.FWD)!==held.includes(t.BACK)?held.includes(t.FWD)?t.FWD:t.BACK:0)|
    (held.includes(t.LEFT)!==held.includes(t.RIGHT)?held.includes(t.LEFT)?t.LEFT:t.RIGHT:0);
  assert.equal(t.dpadBits(held),expected);
}
assert.equal(t.dpadBits([t.FWD,t.FWD,t.RIGHT]),t.FWD|t.RIGHT);
const rectFor=(x,y)=>({left:x,top:y,right:x+44,bottom:y+44});
const buttons=[{bit:t.FWD,rect:rectFor(46,0)},{bit:t.LEFT,rect:rectFor(0,46)},{bit:t.RIGHT,rect:rectFor(92,46)},{bit:t.BACK,rect:rectFor(46,92)}];
for(const {bit,rect} of buttons){
  assert.equal(t.dpadHit(rect.left+22,rect.top+22,buttons),bit);
  assert.equal(t.dpadHit(rect.left,rect.top,buttons),bit);
  assert.equal(t.dpadHit(rect.right,rect.bottom,buttons),0);
}
for(const [x,y] of [[68,68],[0,0],[135,135],[45,68],[-1,68],[136,68]])
  assert.equal(t.dpadHit(x,y,buttons),0);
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
const idle=t.radial(0,0,false),aim=t.radial(.5,0,false),right=t.radial(1,0,false);
assert.deepEqual(t.sampleSticks(t.FWD,right,5),[t.FWD|t.FIRE|t.COMBAT,1000,0,5,0,0]);
assert.deepEqual(t.sampleSticks(t.FWD,right,5,true),[t.FWD|t.FIRE|t.TURBO|t.COMBAT,1000,0,5,0,0]);
assert.deepEqual(t.sampleSticks(t.FWD,idle),[t.FWD|t.COMBAT,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(0,idle,0,true),[t.TURBO,0,0,0,0,0]);
for(const held of [false,true,true,false,false,true,false])
  assert.equal(t.sampleSticks(t.FWD,right,9,held)[0]&t.TURBO,held?t.TURBO:0);
assert.deepEqual(t.sampleSticks(t.FWD,aim),[t.FWD|t.COMBAT,500,0,0,0,0]);
assert.deepEqual(t.sampleSticks(0,idle),[0,0,0,0,0,0]);
assert.equal(t.radial(0,-.149,false).moving,false);
assert.equal(t.radial(0,-.150,false).moving,false);
assert.equal(t.radial(0,-.151,false).moving,true);
assert.deepEqual(t.sampleSticks(0,t.radial(.149,0,false)),[0,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(0,t.radial(.151,0,false)),[t.COMBAT,151,0,0,0,0]);
// Absolute aim vector must survive every heading, movement and boost state.
for(let deg=.125;deg<360;deg+=.5){
  const a=deg*Math.PI/180;
  for(const [radius,was] of [[.149,false],[.151,false],[.5,false],[.8,false],[.65,true],[.59,true],[1,false]]){
    const x=radius*Math.sin(a),y=-radius*Math.cos(a);
    const rs=t.radial(x,y,was);
    for(const move of [0,t.FWD,t.BACK,t.LEFT,t.RIGHT,t.FWD|t.RIGHT,t.FWD|t.LEFT,t.BACK|t.RIGHT,t.BACK|t.LEFT])
      for(const boost of [false,true]){
        const packet=t.sampleSticks(move,rs,9,boost);
        assert.equal(packet[0]&15,move);
        assert.equal(packet[0]&t.TURBO,boost?t.TURBO:0);
        assert.equal(packet[0]&t.FIRE,rs.active?t.FIRE:0);
        assert.deepEqual(packet.slice(1),[radius>.15?Math.round(rs.x*1000):0,radius>.15?Math.round(rs.y*1000):0,9,0,0]);
      }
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
