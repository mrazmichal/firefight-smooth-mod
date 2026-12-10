/* Touch controls for Fire Fight; pure math is shared with the Node test. */
(function(root) {
  'use strict';
  const pictureHeight=400, MIN_WIDTH=640, MAX_WIDTH=4*Math.floor(pictureHeight*(16/9)/4), LEFT_DEAD=.60, PAD_EDGE=1/3;
  const FWD=1, BACK=2, LEFT=4, RIGHT=8, TURBO=16, FIRE=32, TURN_LEFT=64, TURN_RIGHT=128;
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
  function leftRadial(x,y) {
    const r=Math.hypot(x,y), scale=Math.max(1,r);
    return {x:x/scale,y:y/scale,moving:r>LEFT_DEAD};
  }
  function movement(stick) {
    if(!stick.moving) return 0;
    const ax=Math.abs(stick.x),ay=Math.abs(stick.y);
    const longitudinal=stick.y<0?FWD:BACK, lateral=stick.x<0?TURN_LEFT:TURN_RIGHT;
    if(ax<=ay*Math.tan(Math.PI/6))return longitudinal;
    if(ay<=ax*Math.tan(Math.PI/8))return lateral;
    return longitudinal|lateral;
  }
  function rightPad(x,y) {
    x=Math.max(-1,Math.min(1,x));y=Math.max(-1,Math.min(1,y));
    return {x,y,active:y<-PAD_EDGE,strafe:x<-PAD_EDGE?LEFT:x>PAD_EDGE?RIGHT:0};
  }
  function sampleSticks(left,right,action=0,boost=false) {
    return [movement(left)|right.strafe|(boost?TURBO:0)|(right.active?FIRE:0),0,0,action,0,0];
  }
  function stickGuides() {
    const radius=50*LEFT_DEAD;
    const edges=[30,67.5,112.5,150,210,247.5,292.5,330].map(deg=>{
      const a=deg*Math.PI/180;
      return [50+radius*Math.sin(a),50-radius*Math.cos(a),
              50+50*Math.sin(a),50-50*Math.cos(a)];
    });
    return {radius,edges};
  }
  function padGuides(){return {left:50*(1-PAD_EDGE),right:50*(1+PAD_EDGE),fire:50*(1-PAD_EDGE)};}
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
  const api={pictureWidthFor,pictureHeight,leftRadial,rightPad,movement,fitPicture,sampleSticks,stickGuides,padGuides,inventoryHitAreas,menuGesture,initialMode,autoTouch,FWD,BACK,LEFT,RIGHT,TURBO,FIRE,TURN_LEFT,TURN_RIGHT};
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
    let enabled=false,started=false,playing=false,geometry=null,lockedWidth=0,turboLocked=false,pendingTurboLock=false;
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
      const knob=element('div','knob',e);knob.textContent=centerText;
      const ns='http://www.w3.org/2000/svg';
      const svg=doc.createElementNS(ns,'svg');
      svg.setAttribute('class','ff-stick-guides');
      svg.setAttribute('viewBox','0 0 100 100');
      svg.setAttribute('aria-hidden','true');
      function shape(tag,attrs,kind) {
        const node=doc.createElementNS(ns,tag);
        for(const [k,v] of Object.entries(attrs))node.setAttribute(k,String(v));
        node.setAttribute('class',kind);svg.appendChild(node);
      }
      if(side==='left'){
        const guide=stickGuides();
        for(const [x1,y1,x2,y2] of guide.edges)shape('line',{x1,y1,x2,y2},'sector');
        const ring={cx:50,cy:50,r:guide.radius};
        shape('circle',ring,'dead-outline');shape('circle',ring,'dead-ring');
        for(const [name,label] of [['forward','↑'],['back','↓'],['rotate-left','↶'],['rotate-right','↷']]){
          const hint=element('span','move-hint '+name,e);hint.textContent=label;
        }
      }else{
        const g=padGuides();
        svg.setAttribute('preserveAspectRatio','none');
        for(const x of [g.left,g.right]){
          shape('line',{x1:x,y1:0,x2:x,y2:100},'dead-outline');
          shape('line',{x1:x,y1:0,x2:x,y2:100},'dead-ring');
        }
        shape('line',{x1:0,y1:g.fire,x2:100,y2:g.fire},'fire-ring');
        for(const [name,label] of [['fire','FIRE'],['strafe-left','←'],['strafe-right','→']]){
          const hint=element('span','pad-hint '+name,e);hint.textContent=label;
        }
      }
      e.appendChild(svg);
      const label=element('div','legend',e);label.textContent=legend;
      const read=side==='left'?leftRadial:rightPad;
      let id=null,state=read(0,0,false);
      function paint() {
        const rx=e.clientWidth/2,ry=e.clientHeight/2;
        knob.style.transform='translate(-50%,-50%) translate('+(state.x*rx)+'px,'+(state.y*ry)+'px)';
        if(side==='right'){
          e.classList.toggle('strafing-left',state.strafe===LEFT);
          e.classList.toggle('strafing-right',state.strafe===RIGHT);
        }
        e.classList.toggle('active',side==='right'&&state.active);
      }
      function update(event) {
        const rect=e.getBoundingClientRect(),rx=rect.width/2,ry=rect.height/2;
        if(!rx||!ry)return;
        state=read((event.clientX-rect.left-rx)/rx,(event.clientY-rect.top-ry)/ry);paint();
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
      return {e,reset,get state(){return state;}};
    }
    const left=stick('left','MOVE · TURN','✥'),right=stick('right','STRAFE · FIRE','⊕');
    const boost=element('button','ff-boost',overlay);
    boost.type='button';boost.textContent='BOOST';
    boost.title='Hold to invert turbo lock';boost.setAttribute('aria-label','Hold to invert turbo lock');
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
    const lock=button(nr,'TURBO: OFF','Toggle turbo lock on return to mission',()=>{pendingTurboLock=!pendingTurboLock;paintLock();},'ff-turbo-lock');
    function paintLock(){const on=turboLocked!==pendingTurboLock;lock.textContent='TURBO: '+(on?'ON':'OFF');lock.setAttribute('aria-pressed',String(on));boost.textContent=turboLocked?'NORMAL':'BOOST';}
    function setTurboLocked(value){turboLocked=!!value;paintLock();}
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
      lock.hidden=playing||!geometry;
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
    function end(){reset();pendingTurboLock=false;turboLocked=false;geometry=null;paintLock();started=false;playing=false;visibility();}
    function sample(){
      if(!enabled||!playing||!started)return [0,0,0,0,0,0];
      const command=pendingTurboLock?10:actions.shift()||0;
      pendingTurboLock=false;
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
      menuScan,menuTouch,setMenuOpen,setMissionList,setNetworkList,setTurboLocked,fullscreen,reset};
  }
  root.FFTouch=Object.assign(api,{create});
})(typeof window!=='undefined'?window:null);
