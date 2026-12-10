const assert=require('node:assert/strict');
const t=require('../web/mobile.js');
const near=(a,b)=>assert.ok(Math.abs(a-b)<1e-8);
let r=t.radial(0,-.12,false);assert.equal(r.moving,false);
r=t.radial(0,-.5,false);assert.equal(t.movement(r),t.FWD);assert.equal(r.active,false);
r=t.radial(0,-.749,false);assert.equal(r.active,false);
r=t.radial(0,-.75,false);assert.equal(r.active,true);assert.equal(t.movement(r),t.FWD);
r=t.radial(0,-.65,r.active);assert.equal(r.active,true);
r=t.radial(0,-.60,r.active);assert.equal(r.active,true);
r=t.radial(0,-.599,r.active);assert.equal(r.active,false);
for(const [x,y,bits] of [[0,-1,t.FWD],[1,-1,t.FWD|t.RIGHT],[1,0,t.RIGHT],[1,1,t.BACK|t.RIGHT],[0,1,t.BACK],[-1,1,t.BACK|t.LEFT],[-1,0,t.LEFT],[-1,-1,t.FWD|t.LEFT]]) {
  assert.equal(t.movement(t.radial(x,y,false)),bits);
  assert.equal(t.movement(t.radial(x*.2,y*.2,false)),bits);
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
const up=t.radial(0,-.7,false),right=t.radial(1,0,false);
assert.deepEqual(t.sampleSticks(up,right,5),[t.FWD|t.FIRE,1000,0,5,0,-700]);
assert.deepEqual(t.sampleSticks(up,right,5,true),[t.FWD|t.FIRE|t.TURBO,1000,0,5,0,-700]);
const idle=t.radial(0,0,false),outer=t.radial(0,-1,false),aim=t.radial(.5,0,false);
assert.deepEqual(t.sampleSticks(outer,idle),[t.FWD,0,0,0,0,-1000]);
assert.deepEqual(t.sampleSticks(idle,idle,0,true),[t.TURBO,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(outer,aim),[t.FWD,500,0,0,0,-1000]);
assert.deepEqual(t.sampleSticks(t.radial(0,0,true),t.radial(0,0,true)),[0,0,0,0,0,0]);
const locked=t.fitPicture(800,400,708); near(locked.w/locked.h,708/400);
console.log('mobile controls math: OK');
