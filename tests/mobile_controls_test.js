const assert=require('node:assert/strict');
const t=require('../web/mobile.js');
const near=(a,b)=>assert.ok(Math.abs(a-b)<1e-8);
for(const [x,y,bits] of [[0,-1,t.FWD],[1,-1,t.FWD|t.TURN_RIGHT],[1,0,t.TURN_RIGHT],[1,1,t.BACK|t.TURN_RIGHT],[0,1,t.BACK],[-1,1,t.BACK|t.TURN_LEFT],[-1,0,t.TURN_LEFT],[-1,-1,t.FWD|t.TURN_LEFT]]) {
  assert.equal(t.movement(t.leftRadial(x,y)),bits);
  assert.equal(t.movement(t.leftRadial(x*.2,y*.2)),0);
}
assert.equal(t.leftRadial(0,-.60).moving,false);
assert.equal(t.leftRadial(0,-.601).moving,true);
near(Math.hypot(t.leftRadial(3,4).x,t.leftRadial(3,4).y),1);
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
const up=t.leftRadial(0,-.7),idle=t.rightPad(0,0);
assert.deepEqual(t.sampleSticks(up,idle),[t.FWD,0,0,0,0,0]);
assert.deepEqual(t.sampleSticks(up,t.rightPad(1,-1),5,true),[t.FWD|t.RIGHT|t.FIRE|t.TURBO,0,0,5,0,0]);
for(const [x,y,bits] of [[0,0,0],[-1,0,t.LEFT],[1,0,t.RIGHT],[0,-1,t.FIRE],[-1,-1,t.LEFT|t.FIRE],[1,-1,t.RIGHT|t.FIRE],[0,1,0],[-1,1,t.LEFT],[1,1,t.RIGHT],[1/3,-1/3,0],[-.334,-.334,t.LEFT|t.FIRE]]){
  assert.deepEqual(t.sampleSticks(t.leftRadial(1,0),t.rightPad(x,y)),[t.TURN_RIGHT|bits,0,0,0,0,0]);
}
const lg=t.stickGuides(),pg=t.padGuides();
assert.equal(lg.radius,30);assert.equal(lg.edges.length,8);
near(pg.left,100/3);near(pg.right,200/3);near(pg.fire,100/3);
const dirs=[t.FWD,t.FWD|t.TURN_RIGHT,t.TURN_RIGHT,t.BACK|t.TURN_RIGHT,t.BACK,t.BACK|t.TURN_LEFT,t.TURN_LEFT,t.FWD|t.TURN_LEFT];
assert.deepEqual(t.sampleSticks(t.leftRadial(-1,-1),t.rightPad(1,-1),10,true),[t.FWD|t.TURN_LEFT|t.RIGHT|t.FIRE|t.TURBO,0,0,10,0,0]);
for(let i=0;i<8;i++){
  const [x1,y1,x2,y2]=lg.edges[i];
  near(Math.hypot(x1-50,y1-50),30);near(Math.hypot(x2-50,y2-50),50);
  const a=[30,67.5,112.5,150,210,247.5,292.5,330][i]*Math.PI/180;
  near(x2,50+50*Math.sin(a));near(y2,50-50*Math.cos(a));
  for(const [offset,expected] of [[-.001,dirs[i]],[.001,dirs[(i+1)%8]]])
    assert.equal(t.movement(t.leftRadial(Math.sin(a+offset),-Math.cos(a+offset))),expected);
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
