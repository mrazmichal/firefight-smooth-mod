/* Touch controls for Fire Fight; pure math is shared with the Node test. */
(function(root) {
  'use strict';
  const pictureHeight=400, MIN_WIDTH=640, MAX_WIDTH=4*Math.floor(pictureHeight*(16/9)/4), RIGHT_DEAD=.15, ON=.75, OFF=.60;
  const FWD=1, BACK=2, LEFT=4, RIGHT=8, TURBO=16, FIRE=32, COMBAT=64;
  // Video::choose_wide requires a multiple of four picture pixels and
  // cap the mobile picture at 16:9 (round the maximum down, not up).
  // If started in portrait, prepare for landscape.
  function pictureWidthFor(width,height) {
    if(!(width>0&&height>0)) return MIN_WIDTH;
    const aspect=Math.max(width,height)/Math.min(width,height);
    return Math.max(MIN_WIDTH,Math.min(MAX_WIDTH,4*Math.round(pictureHeight*aspect/4)));
  }
  function fitPicture(width,height,pictureWidth=pictureWidthFor(width,height)) {
    const s=Math.min(width/pictureWidth,height/pictureHeight);
    const w=pictureWidth*s,h=pictureHeight*s;
    return {x:(width-w)/2,y:(height-h)/2,w,h};
  }
  function radial(x,y,wasActive,dead=RIGHT_DEAD) {
    const r=Math.hypot(x,y), scale=Math.max(1,r);
    return {x:x/scale,y:y/scale,r:Math.min(1,r),moving:r>dead,
      active:r>=ON||(wasActive&&r>=OFF)};
  }
  // Each finger holds one button. Cancel opposing directions, while
  // permitting simultaneous longitudinal and strafe input.
  function dpadBits(held) {
    let bits=0;
    for(const bit of held) bits|=bit;
    if((bits&(FWD|BACK))===(FWD|BACK)) bits&=~(FWD|BACK);
    if((bits&(LEFT|RIGHT))===(LEFT|RIGHT)) bits&=~(LEFT|RIGHT);
    return bits&(FWD|BACK|LEFT|RIGHT);
  }
  function dpadHit(x,y,buttons) {
    for(const {bit,rect} of buttons)
      if(x>=rect.left&&x<rect.right&&y>=rect.top&&y<rect.bottom) return bit;
    return 0;
  }
  function sampleSticks(move,right,action=0,boost=false) {
    const component=key=>right.moving?Math.round(right[key]*1000):0;
    // Keep the legacy packet shape; the left travel vector is always zero.
    return [move|(boost?TURBO:0)|(right.active?FIRE:0)|((move||right.moving)?COMBAT:0),component('x'),component('y'),action,0,0];
  }
  // Three non-overlapping touch areas on the original inventory panel.
  function inventoryHitAreas(x,y,w,h) {
    const side=w/3;
    return [
      {x,y,w:side,h},
      {x:x+side,y,w:w-2*side,h},
      {x:x+w-side,y,w:side,h}
    ];
  }
  function menuGesture(start,end,rect) {
    if(!rect.width||!rect.height)return null;
    const dx=end.x-start.x,dy=end.y-start.y;
    const threshold=Math.max(12,rect.height*.035);
    const kind=Math.hypot(dx,dy)<=threshold?1:Math.abs(dy)>Math.abs(dx)?2:3;
    const norm=(value,origin,size)=>Math.round(Math.max(0,Math.min(1,(value-origin)/size))*10000);
    return [kind,norm(end.x,rect.left,rect.width),norm(end.y,rect.top,rect.height),Math.round(dy/rect.height*10000)];
  }
  function initialMode(choice) {return choice==='touch'||choice==='desktop'?choice:'auto';}
  function autoTouch(points,coarse,hover) {return points>0&&coarse&&!hover;}
  const api={pictureWidthFor,pictureHeight,radial,dpadBits,dpadHit,fitPicture,sampleSticks,inventoryHitAreas,menuGesture,initialMode,autoTouch,FWD,BACK,LEFT,RIGHT,TURBO,FIRE,COMBAT};
  if(typeof module!=='undefined'&&module.exports) module.exports=api;
  if(!root||!root.document) return;
  const doc=root.document;
  function fullscreen() {
    if(doc.fullscreenElement||doc.webkitFullscreenElement) {
      const exit=doc.exitFullscreen||doc.webkitExitFullscreen;
      if(exit) return Promise.resolve(exit.call(doc)).catch(()=>{});
      return Promise.resolve();
    }
    const el=doc.documentElement, request=el.requestFullscreen||el.webkitRequestFullscreen;
    if(!request) return Promise.resolve();
    try {
      return Promise.resolve(el.requestFullscreen ? request.call(el,{navigationUI:'hide'}) : request.call(el)).then(()=>{
        if(root.screen.orientation&&root.screen.orientation.lock)
          return root.screen.orientation.lock('landscape').catch(()=>{});
      }).catch(()=>{});
    } catch(_) {return Promise.resolve();}
  }
  function create(canvas,selector) {
    const params=new URLSearchParams(root.location.search);
    // Always start on Auto unless the URL explicitly requests an override.
    selector.value=initialMode(params.get('touch'));
    let enabled=false,started=false,playing=false,geometry=null,lockedWidth=0;
    const menuQueue=[],actions=[],menuTouches=[];
    let menuOpen=false,missionList=false,networkList=null,netTarget=null,netLast=null,gesture=null;
    function clearMenuTouch(){menuTouches.length=0;gesture=null;netTarget=netLast=null;}
    function setMenuOpen(open){menuOpen=!!open;clearMenuTouch();}
    function setMissionList(open){missionList=!!open;clearMenuTouch();}
    function setNetworkList(list){if(!list||!networkList)clearMenuTouch();networkList=list;}
    function menuTouch(){return enabled&&started?menuTouches.shift()||[0,0,0,0]:[0,0,0,0];}
    function networkTap(event){
      const g=networkList;
      const x=event[1]*g.fullW/10000-g.offset,y=event[2]*g.h/10000;
      if(event[0]!==1||x<g.x||x>g.x+g.w||y<g.y)return;
      let row=Math.floor((y-g.y)/g.rowH);
      if(row===g.count+1)row=g.count;
      else if(row>=g.count)return;
      if(row===g.current){netTarget=netLast=null;menu(g.ready?205:28);}
      else{netTarget=row;netLast=null;}
    }
    function menuScan(){
      if(!enabled||!started)return 0;
      if(menuQueue.length)return menuQueue.shift();
      if(!menuOpen&&networkList&&netTarget!==null){
        const curr=networkList.current;
        if(curr===netTarget){netTarget=netLast=null;}
        else if(curr!==netLast){netLast=curr;return netTarget>curr?208:200;}
      }
      return 0;
    }
    const overlay=doc.createElement('div'); overlay.id='ff-touch'; overlay.hidden=true; doc.body.appendChild(overlay);
    function element(tag,classes,parent) {
      const e=doc.createElement(tag); e.className=classes; parent.appendChild(e); return e;
    }
    function button(parent,label,title,action,classes='') {
      const e=element('button',classes,parent); e.type='button'; e.textContent=label;
      e.title=title;e.setAttribute('aria-label',title);
      e.addEventListener('pointerdown',event=>{event.preventDefault();canvas.focus({preventScroll:true});});
      e.addEventListener('click',event=>{event.preventDefault();action();canvas.focus({preventScroll:true});});
      return e;
    }
    const queue=(list,value)=>{if(list.length<16) list.push(value);};
    const menu=code=>queue(menuQueue,code);
    const action=code=>{if(playing)queue(actions,code);};
    function stick(side,legend,centerText) {
      const e=element('div','ff-stick '+side,overlay);
      if(side==='right') e.style.setProperty('--aim-dead-diameter',(RIGHT_DEAD*100)+'%');
      const knob=element('div','knob',e);knob.textContent=centerText;
      const label=element('div','legend',e);label.textContent=legend;
      const read=radial;
      let id=null,state=read(0,0,false);
      function paint() {
        const radius=e.clientWidth/2;
        knob.style.transform='translate(-50%,-50%) translate('+(state.x*radius)+'px,'+(state.y*radius)+'px)';
        e.classList.toggle('active',side==='right'&&state.active);
      }
      function update(event) {
        const rect=e.getBoundingClientRect(),r=rect.width/2;
        if(!r)return;
        state=read((event.clientX-rect.left-r)/r,(event.clientY-rect.top-r)/r,state.active);paint();
      }
      function reset() {
        const old=id;id=null;state=read(0,0,false);
        if(old!==null&&e.hasPointerCapture(old)) {try{e.releasePointerCapture(old);}catch(_){}}
        paint();
      }
      e.addEventListener('pointerdown',event=>{
        if(!playing||id!==null||event.button!==0)return;
        event.preventDefault();id=event.pointerId;
        try{e.setPointerCapture(id);}catch(_){reset();return;}
        update(event);canvas.focus({preventScroll:true});
      });
      e.addEventListener('pointermove',event=>{if(event.pointerId===id){event.preventDefault();update(event);}});
      for(const type of ['pointerup','pointercancel','lostpointercapture'])
        e.addEventListener(type,event=>{if(event.pointerId===id)reset();});
      return {e,reset,get state(){return state;},get held(){return id!==null;}};
    }
    function dpad() {
      const e=element('div','ff-dpad',overlay);
      e.setAttribute('role','group');e.setAttribute('aria-label','Ship-relative movement');
      const buttons=[
        [FWD,'↑','Move forward','up'],
        [LEFT,'←','Strafe left','left'],
        [RIGHT,'→','Strafe right','right'],
        [BACK,'↓','Move backward','down']
      ].map(([bit,label,title,side])=>{
        const node=element('button','ff-dpad-'+side,e);
        node.type='button';node.textContent=label;node.title=title;
        node.setAttribute('aria-label',title);
        return {bit,node};
      });
      const held=new Map();
      const hit=event=>dpadHit(event.clientX,event.clientY,
        buttons.map(({bit,node})=>({bit,rect:node.getBoundingClientRect()})));
      function paint(){
        const bits=dpadBits(held.values());
        for(const {bit,node} of buttons)node.classList.toggle('active',!!(bits&bit));
      }
      function release(id){
        if(!held.delete(id))return;
        if(e.hasPointerCapture(id)){try{e.releasePointerCapture(id);}catch(_){}}
        paint();
      }
      function reset(){for(const id of [...held.keys()])release(id);paint();}
      e.addEventListener('pointerdown',event=>{
        if(!playing||event.button!==0||held.has(event.pointerId))return;
        const bit=hit(event);if(!bit)return;
        event.preventDefault();held.set(event.pointerId,bit);
        try{e.setPointerCapture(event.pointerId);}catch(_){release(event.pointerId);return;}
        paint();canvas.focus({preventScroll:true});
      });
      e.addEventListener('pointermove',event=>{
        if(!held.has(event.pointerId))return;
        event.preventDefault();held.set(event.pointerId,hit(event));paint();
      });
      for(const type of ['pointerup','pointercancel','lostpointercapture'])
        e.addEventListener(type,event=>release(event.pointerId));
      return {e,reset,get state(){return dpadBits(held.values());}};
    }
    const left=dpad(),right=stick('right','TURN / FIRE','⊕');
    const boost=element('button','ff-boost',overlay);
    boost.type='button';boost.textContent='BOOST';
    boost.title='Hold for turbo';boost.setAttribute('aria-label','Hold for turbo');
    let boostId=null;
    function resetBoost(){
      const old=boostId;boostId=null;boost.classList.remove('active');
      if(old!==null&&boost.hasPointerCapture(old)){try{boost.releasePointerCapture(old);}catch(_){}}
    }
    boost.addEventListener('pointerdown',event=>{
      if(!playing||boostId!==null||event.button!==0)return;
      event.preventDefault();boostId=event.pointerId;
      try{boost.setPointerCapture(boostId);}catch(_){resetBoost();return;}
      boost.classList.add('active');canvas.focus({preventScroll:true});
    });
    for(const type of ['pointerup','pointercancel','lostpointercapture'])
      boost.addEventListener(type,event=>{if(event.pointerId===boostId)resetBoost();});
    const sl=element('div','ff-system left',overlay),sr=element('div','ff-system right',overlay);
    button(sl,'☰','Game menu / back',()=>menu(1));
    button(sl,'◎','Mission objective',()=>menu(60));
    button(sr,'Ⅱ','Pause / resume',()=>menu(69));
    button(sr,'⛶','Full screen',fullscreen);
    const nl=element('div','ff-menu-nav left',overlay),nr=element('div','ff-menu-nav right',overlay);
    element('span','',nl);button(nl,'↑','Menu up',()=>menu(200));element('span','',nl);
    button(nl,'←','Menu left',()=>menu(203));button(nl,'↓','Menu down',()=>menu(208));button(nl,'→','Menu right',()=>menu(205));
    button(nr,'OK','Confirm / skip intro',()=>menu(28));button(nr,'↩','Back',()=>menu(1));
    const weapons=Array.from({length:6},(_,i)=>button(overlay,'','Select weapon '+(i+1),()=>action(i+1),'ff-hud-hit'));
    const inventory=button(overlay,'','Use inventory item',()=>action(9),'ff-hud-hit');
    const prev=button(overlay,'','Previous inventory item',()=>action(7),'ff-hud-hit');
    const next=button(overlay,'','Next inventory item',()=>action(8),'ff-hud-hit');
    const rotate=element('div','ff-rotate',overlay);rotate.textContent='Rotate your device to landscape';
    const hud=weapons.concat(inventory,prev,next);
    function reset(){left.reset();right.reset();resetBoost();menuQueue.length=0;actions.length=0;clearMenuTouch();}
    function layoutHud(){
      if(!geometry||!playing||!started)return;
      const rect=canvas.getBoundingClientRect(),g=geometry,sx=rect.width/g.w,sy=rect.height/g.h;
      function place(e,x,y,w,h){Object.assign(e.style,{left:x+'px',top:y+'px',width:w+'px',height:h+'px'});}
      const top=rect.top+g.wy*sy,hitH=Math.max(44,g.wh*sy);
      for(let i=0;i<6;i++){
        const x=rect.left+(g.wx+i*g.step)*sx,step=g.step*sx;
        place(weapons[i],x-(step-g.ww*sx)/2,Math.max(0,top-(hitH-g.wh*sy)/2),step,hitH);
      }
      const x=rect.left+g.ix*sx,y=rect.top+g.iy*sy,w=g.iw*sx,h=Math.max(44,g.ih*sy);
      const areas=inventoryHitAreas(x,Math.max(0,y-(h-g.ih*sy)/2),w,h);
      [prev,inventory,next].forEach((e,i)=>{
        const a=areas[i];place(e,a.x,a.y,a.w,a.h);
      });
    }
    function layout(){
      if(!enabled)return;
      const w=root.innerWidth,h=root.innerHeight,f=fitPicture(w,h,lockedWidth||pictureWidthFor(w,h));
      doc.body.style.setProperty('--ff-w',f.w+'px');doc.body.style.setProperty('--ff-h',f.h+'px');
      rotate.hidden=w>=h;layoutHud();
    }
    function visibility(){
      overlay.hidden=!enabled||!started;left.e.hidden=right.e.hidden=boost.hidden=!playing;
      nl.hidden=nr.hidden=playing;
      for(const e of hud)e.hidden=!playing||!geometry;
      layoutHud();
    }
    function scene(active){active=!!active;if(active===playing)return;reset();playing=active;visibility();}
    function setHud(w,h,wx,wy,ww,wh,step,ix,iy,iw,ih){geometry={w,h,wx,wy,ww,wh,step,ix,iy,iw,ih};visibility();}
    function configure(){
      enabled=selector.value==='touch'||(selector.value==='auto'&&autoTouch(root.navigator.maxTouchPoints,
        root.matchMedia('(pointer: coarse)').matches,root.matchMedia('(hover: hover)').matches));
      doc.body.classList.toggle('ff-touch',enabled);if(enabled)layout();return enabled;
    }
    function preparePicture(){
      lockedWidth=pictureWidthFor(root.innerWidth,root.innerHeight);layout();return lockedWidth;
    }
    function begin(){started=true;visibility();}
    function end(){reset();geometry=null;started=false;playing=false;visibility();}
    function sample(){
      if(!enabled||!playing||!started)return [0,0,0,0,0,0];
      const command=actions.shift()||0;
      return sampleSticks(left.state,right.state,command,boostId!==null);
    }
    canvas.addEventListener('pointerdown',event=>{
      if(!enabled||!started||(playing&&!menuOpen)||event.pointerType!=='touch'||gesture)return;
      event.preventDefault();canvas.focus({preventScroll:true});
      gesture={id:event.pointerId,x:event.clientX,y:event.clientY};
      try{canvas.setPointerCapture(event.pointerId);}catch(_){gesture=null;}
    });
    canvas.addEventListener('pointerup',event=>{
      if(!gesture||gesture.id!==event.pointerId)return;
      event.preventDefault();
      const start=gesture;gesture=null;
      const hit=menuGesture(start,{x:event.clientX,y:event.clientY},canvas.getBoundingClientRect());
      if(!hit)return;
      if(menuOpen||missionList)queue(menuTouches,hit);
      else if(networkList)networkTap(hit);
      else if(hit[0]===1)menu(28);
      canvas.focus({preventScroll:true});
    });
    for(const type of ['pointercancel','lostpointercapture'])
      canvas.addEventListener(type,event=>{if(gesture&&gesture.id===event.pointerId)gesture=null;});
    root.addEventListener('blur',reset);
    doc.addEventListener('visibilitychange',()=>{if(doc.hidden)reset();});
    root.addEventListener('resize',()=>{reset();layout();});
    doc.addEventListener('fullscreenchange',()=>{reset();layout();});
    overlay.addEventListener('contextmenu',event=>event.preventDefault());
    return {get enabled(){return enabled;},configure,preparePicture,begin,end,scene,setHud,sample,
      menuScan,menuTouch,setMenuOpen,setMissionList,setNetworkList,fullscreen,reset};
  }
  root.FFTouch=Object.assign(api,{create});
})(typeof window!=='undefined'?window:null);
