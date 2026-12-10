const assert=require('node:assert/strict');
const t=require('../web/mobile.js');
const near=(a,b)=>assert.ok(Math.abs(a-b)<1e-8);
let r=t.radial(0,-.25,false);assert.equal(r.moving,false);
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
assert.deepEqual(t.sampleSticks(outer,aim),[t.FWD|t.TURN_RIGHT,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(idle,idle),[0,0,0,0,0,0]);
for(const v of [.12,.2,.599,.60]) {
  const left=t.leftRadial(0,-v);
  assert.equal(left.moving,false);
  assert.deepEqual(t.sampleSticks(left,aim),[t.TURN_RIGHT,0,0,0,0,0]);
}
assert.equal(t.leftRadial(0,-.601).moving,true);
assert.equal(t.radial(0,-.249,false).moving,false);
assert.equal(t.radial(0,-.251,false).moving,true);
assert.deepEqual(t.sampleSticks(t.leftRadial(0,-.601),idle),[t.FWD,0,0,0,0,0]);
// Check all eight directions at the inner dead zone, turning-only ring,
// outer firing ring and hysteresis ring. Vertical sectors never turn.
const expected=[t.FWD,t.FWD|t.RIGHT,t.RIGHT,t.BACK|t.RIGHT,t.BACK,t.BACK|t.LEFT,t.LEFT,t.FWD|t.LEFT];
const turns=[0,t.TURN_RIGHT,t.TURN_RIGHT,t.TURN_RIGHT,0,t.TURN_LEFT,t.TURN_LEFT,t.TURN_LEFT];
for(let i=0;i<8;i++){
  const a=i*Math.PI/4,left=t.leftRadial(Math.sin(a),-Math.cos(a));
  for(let j=0;j<8;j++){
    const b=j*Math.PI/4;
    for(const [radius,was,turn,fire] of [[.24,false,0,0],[.5,false,turns[j],0],[.8,false,turns[j],t.FIRE],[.65,true,turns[j],t.FIRE],[.59,true,turns[j],0]])
      for(const boost of [false,true]){
        const rs=t.radial(radius*Math.sin(b),-radius*Math.cos(b),was);
        assert.deepEqual(t.sampleSticks(left,rs,10,boost),[expected[i]|turn|fire|(boost?t.TURBO:0),0,0,10,0,0]);
      }
  }
  assert.deepEqual(t.sampleSticks(left,idle),[expected[i],0,0,0,0,0]);
}
for(const v of [-1,1]){
  assert.deepEqual(t.sampleSticks(idle,t.radial(0,v,false)),[t.FIRE,0,0,0,0,0]);
  assert.equal(t.turning(t.radial(v*.25,0,false)),0);
  assert.equal(t.turning(t.radial(v*.251,0,false)),v<0?t.TURN_LEFT:t.TURN_RIGHT);
}
const guides=t.turnGuides();
for(let i=0;i<4;i++){
  const a=[22.5,157.5,202.5,337.5][i]*Math.PI/180;
  const [x1,y1,x2,y2]=guides[i];
  near(Math.hypot(x1-50,y1-50),12.5);
  near(x2,50+50*Math.sin(a));near(y2,50-50*Math.cos(a));
  const before=t.turning(t.radial(Math.sin(a-.001),-Math.cos(a-.001),false));
  const after=t.turning(t.radial(Math.sin(a+.001),-Math.cos(a+.001),false));
  assert.equal(before,[0,t.TURN_RIGHT,0,t.TURN_LEFT][i]);
  assert.equal(after,[t.TURN_RIGHT,0,t.TURN_LEFT,0][i]);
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
