/* Touch controls for Fire Fight; pure math is shared with the Node test. */
(function(root) {
  'use strict';
  const pictureHeight=400, MIN_WIDTH=640, MAX_WIDTH=4*Math.floor(pictureHeight*(16/9)/4), LEFT_DEAD=.60, RIGHT_DEAD=.25, ON=.75, OFF=.60;
  const FWD=1, BACK=2, LEFT=4, RIGHT=8, TURBO=16, FIRE=32;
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
  function leftRadial(x,y) {return radial(x,y,false,LEFT_DEAD);}
  function movement(stick) {
    if(!stick.moving) return 0;
    const limit=Math.hypot(stick.x,stick.y)*Math.sin(Math.PI/8);
    return (stick.y < -limit?FWD:stick.y > limit?BACK:0) |
      (stick.x < -limit?LEFT:stick.x > limit?RIGHT:0);
  }
  function sampleSticks(left,right,action=0,boost=false) {
    const component=(stick,key)=>stick.moving?Math.round(stick[key]*1000):0;
    // Keep the six-int browser ABI; the last two travel coordinates are unused.
    return [movement(left)|(boost?TURBO:0)|(right.active?FIRE:0),component(right,'x'),component(right,'y'),action,0,0];
  }
  // Draw in normalized stick coordinates: the outer radius is 50.
  // Eight sector edges match movement()'s 22.5-degree boundaries.
  function stickGuides(side) {
    const radius=50*(side==='left'?LEFT_DEAD:RIGHT_DEAD);
    const edges=side==='left'?Array.from({length:8},(_,i)=>{
      const a=(i+.5)*Math.PI/4;
      return [50+radius*Math.sin(a),50-radius*Math.cos(a),
              50+50*Math.sin(a),50-50*Math.cos(a)];
    }):[];
    return {radius,edges,fireRadius:side==='right'?50*ON:0};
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
  function initialMode(choice) {return choice==='touch'||choice==='desktop'?choice:'auto';}
  function autoTouch(points,coarse,hover) {return points>0&&coarse&&!hover;}
  const api={pictureWidthFor,pictureHeight,radial,leftRadial,movement,fitPicture,sampleSticks,stickGuides,inventoryHitAreas,initialMode,autoTouch,FWD,BACK,LEFT,RIGHT,TURBO,FIRE};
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
    const menuQueue=[],actions=[];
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
      const guide=stickGuides(side);
      for(const [x1,y1,x2,y2] of guide.edges)shape('line',{x1,y1,x2,y2},'sector');
      if(guide.fireRadius)shape('circle',{cx:50,cy:50,r:guide.fireRadius},'fire-ring');
      // Both layers sit above the moving knob. The dark solid outline
      // ensures the light dashed line stays readable on bright scenery.
      const ring={cx:50,cy:50,r:guide.radius};
      shape('circle',ring,'dead-outline');
      shape('circle',ring,'dead-ring');
      e.appendChild(svg);
      const label=element('div','legend',e);label.textContent=legend;
      const read=side==='left'?leftRadial:radial;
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
      return {e,reset,get state(){return state;}};
    }
    const left=stick('left','MOVE','✥'),right=stick('right','TURN · FIRE','⊕');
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
    function reset(){left.reset();right.reset();resetBoost();menuQueue.length=0;actions.length=0;}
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
    function end(){reset();started=false;playing=false;visibility();}
    function sample(){
      if(!enabled||!playing||!started)return [0,0,0,0,0,0];
      return sampleSticks(left.state,right.state,actions.shift()||0,boostId!==null);
    }
    canvas.addEventListener('pointerdown',event=>{
      if(enabled&&started&&!playing&&event.pointerType==='touch'){
        event.preventDefault();menu(28);canvas.focus({preventScroll:true});
      }
    });
    root.addEventListener('blur',reset);
    doc.addEventListener('visibilitychange',()=>{if(doc.hidden)reset();});
    root.addEventListener('resize',()=>{reset();layout();});
    doc.addEventListener('fullscreenchange',()=>{reset();layout();});
    overlay.addEventListener('contextmenu',event=>event.preventDefault());
    return {get enabled(){return enabled;},configure,preparePicture,begin,end,scene,setHud,sample,
      menuScan:()=>enabled&&started?(menuQueue.shift()||0):0,fullscreen,reset};
  }
  root.FFTouch=Object.assign(api,{create});
})(typeof window!=='undefined'?window:null);
