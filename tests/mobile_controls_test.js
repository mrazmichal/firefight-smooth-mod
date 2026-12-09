const assert=require('node:assert/strict');
const t=require('../web/mobile.js');
const near=(a,b)=>assert.ok(Math.abs(a-b)<1e-8);
let r=t.radial(0,-.12,false);assert.equal(r.moving,false);
r=t.radial(0,-.5,false);assert.equal(t.movement(r),t.FWD);assert.equal(r.active,false);
r=t.radial(0,-.899,false);assert.equal(r.active,false);
r=t.radial(0,-.90,false);assert.equal(t.movement(r),t.FWD|t.TURBO);
r=t.radial(0,-.85,r.active);assert.equal(r.active,true);
r=t.radial(0,-.80,r.active);assert.equal(r.active,true);
r=t.radial(0,-.799,r.active);assert.equal(r.active,false);
r=t.radial(-.7,.7,false);assert.equal(t.movement(r),t.BACK|t.LEFT|t.TURBO);
r=t.radial(3,4,false);near(Math.hypot(r.x,r.y),1);assert.equal(r.active,true);
r=t.radial(0,0,true);assert.equal(r.active,false);assert.equal(t.movement(r),0);
for(const [w,h] of [[800,360],[640,360],[480,360],[360,800]]){
  const f=t.fitPicture(w,h);near(f.w/f.h,712/400);near(f.x*2+f.w,w);near(f.y*2+f.h,h);
  assert.ok(f.w<=w+1e-8&&f.h<=h+1e-8);
}
assert.equal(t.autoTouch(5,true,false),true);assert.equal(t.autoTouch(10,false,true),false);
assert.equal(t.autoTouch(0,true,false),false);
console.log('mobile controls math: OK');
