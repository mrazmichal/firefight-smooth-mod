const assert=require('node:assert/strict');
const t=require('../web/mobile.js');
const near=(a,b)=>assert.ok(Math.abs(a-b)<1e-8);
const leftDirs=[t.FWD,t.FWD|t.TURN_RIGHT,t.TURN_RIGHT,t.BACK|t.TURN_RIGHT,t.BACK,t.BACK|t.TURN_LEFT,t.TURN_LEFT,t.FWD|t.TURN_LEFT,0];
const rightDirs=[t.FIRE,t.FIRE|t.RIGHT,t.RIGHT,t.TURBO|t.RIGHT,t.TURBO,t.TURBO|t.LEFT,t.LEFT,t.FIRE|t.LEFT,0];
const dir=(i,r=1)=>i===8?t.radial(0,0):t.radial(r*Math.sin(i*Math.PI/4),-r*Math.cos(i*Math.PI/4));
for(let i=0;i<8;i++){
  assert.equal(dir(i).zone,i);
  assert.equal(dir(i,.499).zone,-1);
  assert.equal(dir(i,.501).zone,i);
}
assert.equal(t.radial(0,-.5).zone,-1);
assert.equal(t.radial(0,-.500001).zone,0);
near(Math.hypot(t.radial(3,4).x,t.radial(3,4).y),1);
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
// Exhaustively test all 81 pairs of zones, including neutral and both diagonals.
for(let l=0;l<9;l++)for(let r=0;r<9;r++){
  const result=t.sampleSticks(dir(l),dir(r),10);
  assert.deepEqual(result,[leftDirs[l]|rightDirs[r],0,0,10,0,0]);
  assert.ok(!(result[0]&t.FIRE)||!(result[0]&t.TURBO));
}
assert.deepEqual(t.sampleSticks(dir(8),dir(8)),[0,0,0,0,0,0]);
const g=t.stickGuides();
assert.equal(g.radius,25);assert.equal(g.edges.length,8);assert.equal(g.zones.length,8);
for(let i=0;i<8;i++){
  const [x1,y1,x2,y2]=g.edges[i],a=(i+.5)*Math.PI/4;
  near(Math.hypot(x1-50,y1-50),25);near(Math.hypot(x2-50,y2-50),50);
  near(x2,50+50*Math.sin(a));near(y2,50-50*Math.cos(a));
  near(g.zones[i].x,50+37.5*Math.sin(i*Math.PI/4));
  near(g.zones[i].y,50-37.5*Math.cos(i*Math.PI/4));
  for(const [offset,expected] of [[-.001,i],[.001,(i+1)%8]]){
    const state=t.radial(Math.sin(a+offset),-Math.cos(a+offset));
    assert.equal(state.zone,expected);
    assert.equal(t.stickBits('left',state),leftDirs[expected]);
    assert.equal(t.stickBits('right',state),rightDirs[expected]);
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
