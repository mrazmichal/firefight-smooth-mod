/* Touch controls for Fire Fight; pure math is shared with the Node test. */
(function(root) {
  'use strict';
  const pictureHeight=400, MIN_WIDTH=640, MAX_WIDTH=4*Math.round(pictureHeight*(16/9)/4), DEAD=.05, ON=.90, OFF=.80;
  const FWD=1, BACK=2, LEFT=4, RIGHT=8, TURBO=16, FIRE=32;
  // Video::choose_wide requires a multiple of four picture pixels and
  // cap the mobile picture at the nearest aligned 16:9 width (same as PC).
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
  function radial(x,y,wasActive) {
    const r=Math.hypot(x,y), scale=Math.max(1,r);
    return {x:x/scale,y:y/scale,r:Math.min(1,r),moving:r>DEAD,
      active:r>=ON||(wasActive&&r>=OFF)};
  }
  function floatingRadial(origin,x,y,radius,wasActive) {
    return radius>0?radial((x-origin.x)/radius,(y-origin.y)/radius,wasActive):radial(0,0,false);
  }
  const CONTROL_KEY='firefight.touch.control-mode.v1';
  const MOUSE_MODE=64, BOOST_LOCK=128;
  const BOOST_KEY='firefight.touch.boost-lock.v1';
  function boostLock(value){return value===true||value==='1';}
  function controlMode(value){return value==='mouse'?'mouse':'keyboard';}
  function sampleSticks(left,right,action=0,mode='keyboard',locked=false) {
    const component=(stick,key)=>stick.moving?Math.round(stick[key]*1000):0;
    // The engine resolves the left heading against the actual hull direction
    // each tick, rather than treating the screen axes as ship-local keys.
    const mouse=controlMode(mode)==='mouse', lock=boostLock(locked);
    // A locked boost must not be inverted by the left stick's edge.
    return [(left.active&&!lock?TURBO:0)|((mouse?right.moving:right.active)?FIRE:0)|(mouse?MOUSE_MODE:0)|(lock?BOOST_LOCK:0),component(right,'x'),component(right,'y'),action,component(left,'x'),component(left,'y')];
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
  function canResetProgress(enabled,started,missionList,playing,menuOpen) {
    return enabled&&started&&missionList&&!playing&&!menuOpen;
  }
  function systemVisibility(playing,menuOpen,dialogOpen,pauseAvailable,objectiveAvailable) {
    const clear=!menuOpen&&!dialogOpen;
    return {pause:clear&&pauseAvailable,objective:clear&&playing&&objectiveAvailable,size:clear&&playing};
  }
  // A modal borrows the ordinary Pause key, never a separate simulation flag.
  // Wait for the engine to consume each pulse before sending another one.
  function sizePauseController() {
    let open=false,owner=0,local=0,allowed=false,pending=0,owned=false;
    return {
      setOpen(value){open=!!value;},
      scan(){
        if(!allowed||pending||!local)return 0;
        if(open&&!owner){pending=1;return 69;}
        if(!open&&owned&&owner===local){pending=2;return 69;}
        return 0;
      },
      tick(before,after,id,pulse,canToggle){
        owner=after;local=id;allowed=!!canToggle;
        if(pending&&pulse){
          if(pending===1)owned=!before&&after===id;
          pending=0;
        }
        if(owner!==local)owned=false;
      },
      clear(){open=false;owner=local=pending=0;allowed=owned=false;}
    };
  }
  const SIZE_KEY='firefight.touch.stick-size.v1';
  function stickSizePercent(value) {
    if(value===null||value===undefined||String(value).trim()==='')return 100;
    const n=Number(value);
    return Number.isFinite(n)?Math.max(50,Math.min(150,Math.round(n/5)*5)):100;
  }
  function stickScale(value) {return stickSizePercent(value)/100;}
  function initialMode(choice) {return choice==='touch'||choice==='desktop'?choice:'auto';}
  function autoTouch(points,coarse,hover) {return points>0&&coarse&&!hover;}
  const api={pictureWidthFor,pictureHeight,radial,floatingRadial,fitPicture,sampleSticks,inventoryHitAreas,menuGesture,initialMode,autoTouch,canResetProgress,systemVisibility,sizePauseController,stickSizePercent,stickScale,controlMode,boostLock,MOUSE_MODE,BOOST_LOCK,FWD,BACK,LEFT,RIGHT,TURBO,FIRE};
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
    let enabled=false,started=false,playing=false,geometry=null,lockedWidth=0,pauseAvailable=false,objectiveAvailable=false;
    const menuQueue=[],actions=[],menuTouches=[];
    let menuOpen=false,missionList=false,networkList=null,netTarget=null,netLast=null,gesture=null;
    let resetDialogOpen=false,resetPending=false,sizeDialogOpen=false,controlDialogOpen=false,boostDialogOpen=false,stickSize=100,selectedMode='keyboard',lockedBoost=false;
    const steeringDialogOpen=()=>sizeDialogOpen||controlDialogOpen||boostDialogOpen;
    const sizePause=sizePauseController();
    try{stickSize=stickSizePercent(root.localStorage.getItem(SIZE_KEY));selectedMode=controlMode(root.localStorage.getItem(CONTROL_KEY));lockedBoost=boostLock(root.localStorage.getItem(BOOST_KEY));}catch(_){}
    function clearMenuTouch(){menuTouches.length=0;gesture=null;netTarget=netLast=null;}
    function setMenuOpen(open){open=!!open;if(open!==menuOpen){left.reset();right.reset();}menuOpen=open;if(open){closeResetDialog();closeSizeDialog();closeControlDialog();closeBoostDialog();}clearMenuTouch();visibility();}
    function setMissionList(open){missionList=!!open;clearMenuTouch();if(!missionList)closeResetDialog();visibility();}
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
      // A pending resume must survive closing the modal or disabling touch.
      const pauseScan=sizePause.scan();if(pauseScan)return pauseScan;
      if(!enabled||!started||resetDialogOpen||steeringDialogOpen())return 0;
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
    function iconButton(parent,title,action,path,classes='') {
      const e=button(parent,'',title,action,classes);
      const ns='http://www.w3.org/2000/svg',svg=doc.createElementNS(ns,'svg');
      svg.setAttribute('viewBox','0 0 24 24');svg.setAttribute('aria-hidden','true');svg.setAttribute('focusable','false');
      const line=doc.createElementNS(ns,'path');line.setAttribute('d',path);svg.appendChild(line);e.appendChild(svg);
      return e;
    }
    const queue=(list,value)=>{if(list.length<16) list.push(value);};
    const menu=code=>queue(menuQueue,code);
    const action=code=>{if(playing&&!steeringDialogOpen())queue(actions,code);};
    // Separate hit layers sit behind all HUD and system buttons. A finger
    // stays assigned to its initial half even if it crosses the midpoint.
    const leftZone=element('div','ff-stick-zone left',overlay);
    const rightZone=element('div','ff-stick-zone right',overlay);
    function stickVisual(parent,side,centerText,preview=false) {
      const e=element('div','ff-stick '+side+(preview?' ff-stick-preview':''),parent);
      if(preview)element('div','ff-stick-preview-ring',e);
      const center=element('div','ff-stick-center',e);center.setAttribute('aria-hidden','true');
      const knob=element('div','knob',e);knob.textContent=centerText;
      return {e,knob};
    }
    function stick(side,zone,centerText) {
      const {e,knob}=stickVisual(overlay,side,centerText);e.hidden=true;
      let id=null,origin=null,radius=0,state=radial(0,0,false);
      function paint() {
        knob.style.transform='translate(-50%,-50%) translate('+(state.x*radius)+'px,'+(state.y*radius)+'px)';
        e.classList.toggle('active',side==='left'?state.moving&&(lockedBoost||state.active):selectedMode==='mouse'?state.moving:state.active);
      }
      function update(event) {
        state=floatingRadial(origin,event.clientX,event.clientY,radius,state.active);paint();
      }
      function reset() {
        const old=id;id=null;origin=null;radius=0;state=radial(0,0,false);
        e.hidden=true;paint();
        if(old!==null&&zone.hasPointerCapture(old)) {try{zone.releasePointerCapture(old);}catch(_){}}
      }
      zone.addEventListener('pointerdown',event=>{
        if(!enabled||!started||!playing||menuOpen||steeringDialogOpen()||id!==null||event.button!==0)return;
        event.preventDefault();id=event.pointerId;
        // Exact touch point is the neutral origin, even near a screen edge.
        origin={x:event.clientX,y:event.clientY};
        e.style.left=origin.x+'px';e.style.top=origin.y+'px';e.hidden=false;
        radius=e.getBoundingClientRect().width/2;
        if(!radius){reset();return;}
        try{zone.setPointerCapture(id);}catch(_){reset();return;}
        update(event);canvas.focus({preventScroll:true});
      });
      zone.addEventListener('pointermove',event=>{if(event.pointerId===id){event.preventDefault();update(event);}});
      for(const type of ['pointerup','pointercancel','lostpointercapture'])
        zone.addEventListener(type,event=>{if(event.pointerId===id)reset();});
      return {e,reset,get state(){return state;}};
    }
    const left=stick('left',leftZone,'✥'),right=stick('right',rightZone,'⊕');
    const sl=element('div','ff-system left',overlay),sr=element('div','ff-system right',overlay);
    iconButton(sl,'Game menu / back',()=>menu(1),'M4 6H20 M4 12H20 M4 18H20');
    // Visible only at single-player mission selection; does not displace OK / Back.
    const resetButton=iconButton(sl,'Reset campaign progress',openResetDialog,'M10 3a4 4 0 1 0 0 8a4 4 0 1 0 0-8 M2 21V18Q2 12 10 13 M15 14L21 20 M21 14L15 20','ff-reset-progress');
    resetButton.setAttribute('aria-haspopup','dialog');
    const sizeButton=iconButton(sl,'Joystick size',openSizeDialog,'M9.8 5.9 A6.5 6.5 0 0 1 14.2 5.9 M18.1 9.8 A6.5 6.5 0 0 1 18.1 14.2 M14.2 18.1 A6.5 6.5 0 0 1 9.8 18.1 M5.9 14.2 A6.5 6.5 0 0 1 5.9 9.8 M12 8.5a3.5 3.5 0 1 0 0 7a3.5 3.5 0 1 0 0-7 M16.5 7.5L21 3 M17.5 3H21V6.5 M7.5 16.5L3 21 M3 17.5V21H6.5','ff-size-button');
    sizeButton.setAttribute('aria-haspopup','dialog');
    const objectiveButton=iconButton(sl,'Mission objective',()=>menu(60),'M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18 M12 9a3 3 0 1 0 0 6a3 3 0 1 0 0-6');
    // Fullscreen never moves: it is always the first, top-right system button.
    iconButton(sr,'Full screen',fullscreen,'M9 4H4V9 M15 4H20V9 M20 15V20H15 M9 20H4V15');
    const pauseButton=iconButton(sr,'Pause / resume',()=>menu(69),'M9 5V19 M15 5V19');
    const controlButton=iconButton(sr,'Control type',openControlDialog,'M7 6H17Q21 6 22 12L23 16Q23 20 19 18L15 14H9L5 18Q1 20 1 16L2 12Q3 6 7 6 M5 10V14 M3 12H7 M16 11H16.1 M19 13H19.1');
    controlButton.setAttribute('aria-haspopup','dialog');
    const boostButton=iconButton(sr,'Boost lock',openBoostDialog,'M13 2L5 14H11L10 22L19 10H13L13 2','ff-boost-button');
    boostButton.setAttribute('aria-haspopup','dialog');
    const nl=element('div','ff-menu-nav left',overlay),nr=element('div','ff-menu-nav right',overlay);
    element('span','',nl);button(nl,'↑','Menu up',()=>menu(200));element('span','',nl);
    button(nl,'←','Menu left',()=>menu(203));button(nl,'↓','Menu down',()=>menu(208));button(nl,'→','Menu right',()=>menu(205));
    button(nr,'OK','Confirm / skip intro',()=>menu(28));button(nr,'↩','Back',()=>menu(1));
    const resetDialog=element('div','ff-dialog ff-reset-dialog',overlay);resetDialog.hidden=true;
    const resetPanel=element('div','ff-dialog-panel ff-reset-panel',resetDialog);
    resetPanel.setAttribute('role','dialog');resetPanel.setAttribute('aria-modal','true');
    const resetTitle=element('h2','',resetPanel);resetTitle.id='ff-reset-title';resetTitle.textContent='RESET PROGRESS';
    resetPanel.setAttribute('aria-labelledby',resetTitle.id);
    const resetMessage=element('p','',resetPanel);
    const resetButtons=element('div','ff-dialog-actions ff-reset-actions',resetPanel);
    const cancelReset=button(resetButtons,'CANCEL','Cancel progress reset',closeResetDialog);
    const confirmReset=button(resetButtons,'RESET','Confirm progress reset',()=>{
      if(resetDialogOpen&&!resetPending&&resetAvailable()){
        resetPending=true;confirmReset.disabled=true;cancelReset.disabled=true;
        resetMessage.textContent='Saving reset…';
      }
    },'ff-danger');
    function resetAvailable(){return canResetProgress(enabled,started,missionList,playing,menuOpen);}
    function openResetDialog(){
      if(!resetAvailable()||resetDialogOpen)return;
      menuQueue.length=0;clearMenuTouch();
      resetDialogOpen=true;resetPending=false;
      resetMessage.textContent='Delete completed missions, statistics and collected items? Game settings will be kept.';
      confirmReset.disabled=cancelReset.disabled=false;visibility();
      cancelReset.focus({preventScroll:true});
    }
    function closeResetDialog(){
      resetDialogOpen=false;resetPending=false;resetDialog.hidden=true;
      menuQueue.length=0;clearMenuTouch();
    }
    function resetProgressState(){
      if(!resetAvailable()){if(resetDialogOpen)closeResetDialog();return 0;}
      return resetPending?2:resetDialogOpen?1:0;
    }
    function resetProgressResult(ok){
      if(ok){closeResetDialog();visibility();}
      else{
        resetPending=false;confirmReset.disabled=cancelReset.disabled=false;
        resetMessage.textContent='Could not save the reset. Try again or cancel.';
        visibility();
      }
    }
    const sizeDialog=element('div','ff-dialog ff-size-dialog',overlay);sizeDialog.hidden=true;
    // Preview only: children of the hidden modal share the live stick CSS size
    // without pointer handlers or simulation state. Keep them behind its panel.
    const sizePreview=element('div','ff-size-preview',sizeDialog);
    sizePreview.setAttribute('aria-hidden','true');
    stickVisual(sizePreview,'left','✥',true);
    stickVisual(sizePreview,'right','⊕',true);
    const sizePanel=element('div','ff-dialog-panel ff-size-panel',sizeDialog);
    sizePanel.setAttribute('role','dialog');sizePanel.setAttribute('aria-modal','true');
    const sizeTitle=element('h2','',sizePanel);sizeTitle.id='ff-size-title';sizeTitle.textContent='JOYSTICK SIZE';
    sizePanel.setAttribute('aria-labelledby',sizeTitle.id);
    const sizeRow=element('div','ff-size-value',sizePanel);
    const sizeLabel=element('label','ff-visually-hidden',sizeRow);sizeLabel.textContent='Size';sizeLabel.htmlFor='ff-size-range';
    const sizeValue=element('output','',sizeRow);sizeValue.htmlFor='ff-size-range';
    const sizeRange=element('input','ff-size-range',sizePanel);sizeRange.type='range';sizeRange.id='ff-size-range';sizeRange.min='50';sizeRange.max='150';sizeRange.step='5';
    const sizeMarks=element('div','ff-size-marks',sizePanel);
    element('span','',sizeMarks).textContent='50%';element('span','',sizeMarks).textContent='150%';
    const sizeActions=element('div','ff-dialog-actions ff-size-actions',sizePanel);
    button(sizeActions,'DEFAULT','Reset joystick size to default',()=>applyStickSize(100,true));
    button(sizeActions,'OK','Close joystick size',()=>{closeSizeDialog();visibility();});
    function applyStickSize(value,save=false){
      stickSize=stickSizePercent(value);
      overlay.style.setProperty('--stick-scale',String(stickScale(stickSize)));
      sizeRange.value=String(stickSize);sizeValue.textContent=stickSize+'%';
      if(save){try{root.localStorage.setItem(SIZE_KEY,String(stickSize));}catch(_){}}
    }
    function openSizeDialog(){
      if(!enabled||!started||!playing||menuOpen||resetDialogOpen||steeringDialogOpen())return;
      left.reset();right.reset();actions.length=menuQueue.length=0;clearMenuTouch();
      sizeDialogOpen=true;sizePause.setOpen(true);visibility();sizeRange.focus({preventScroll:true});
    }
    function closeSizeDialog(){sizeDialogOpen=false;sizePause.setOpen(false);sizeDialog.hidden=true;}
    sizeRange.addEventListener('input',()=>applyStickSize(sizeRange.value,true));
    sizeDialog.addEventListener('keydown',event=>{
      if(event.key==='Escape'){event.preventDefault();event.stopPropagation();closeSizeDialog();visibility();canvas.focus({preventScroll:true});}
    });
    applyStickSize(stickSize);
    const controlDialog=element('div','ff-dialog ff-control-dialog',overlay);controlDialog.hidden=true;
    const controlPanel=element('div','ff-dialog-panel ff-control-panel',controlDialog);
    controlPanel.setAttribute('role','dialog');controlPanel.setAttribute('aria-modal','true');
    const controlTitle=element('h2','',controlPanel);controlTitle.id='ff-control-title';controlTitle.textContent='CONTROL TYPE';
    controlPanel.setAttribute('aria-labelledby',controlTitle.id);
    const controlOptions=element('div','ff-control-options',controlPanel);
    let pendingMode=selectedMode;
    const keyboardOption=button(controlOptions,'Keyboard emulation','Keyboard emulation',()=>chooseControl('keyboard'));
    const mouseOption=button(controlOptions,'Mouse emulation','Mouse emulation',()=>chooseControl('mouse'));
    function chooseControl(mode){
      pendingMode=controlMode(mode);
      keyboardOption.setAttribute('aria-pressed',String(pendingMode==='keyboard'));
      mouseOption.setAttribute('aria-pressed',String(pendingMode==='mouse'));
    }
    const controlActions=element('div','ff-dialog-actions',controlPanel);
    button(controlActions,'CANCEL','Cancel control type',()=>{closeControlDialog();visibility();});
    button(controlActions,'OK','Apply control type',()=>{
      selectedMode=pendingMode;
      try{root.localStorage.setItem(CONTROL_KEY,selectedMode);}catch(_){}
      resetInputs();closeControlDialog();visibility();
    });
    function openControlDialog(){
      if(!enabled||!started||!pauseAvailable||menuOpen||resetDialogOpen||steeringDialogOpen())return;
      resetInputs();chooseControl(selectedMode);
      controlDialogOpen=true;sizePause.setOpen(true);visibility();
      (pendingMode==='mouse'?mouseOption:keyboardOption).focus({preventScroll:true});
    }
    function closeControlDialog(){
      if(!controlDialogOpen)return;
      controlDialogOpen=false;sizePause.setOpen(false);controlDialog.hidden=true;
    }
    controlDialog.addEventListener('keydown',event=>{
      if(event.key==='Escape'){event.preventDefault();event.stopPropagation();closeControlDialog();visibility();canvas.focus({preventScroll:true});}
    });
    const boostDialog=element('div','ff-dialog ff-boost-dialog',overlay);boostDialog.hidden=true;
    const boostPanel=element('div','ff-dialog-panel ff-boost-panel',boostDialog);
    boostPanel.setAttribute('role','dialog');boostPanel.setAttribute('aria-modal','true');
    const boostTitle=element('h2','',boostPanel);boostTitle.id='ff-boost-title';boostTitle.textContent='BOOST LOCK';
    boostPanel.setAttribute('aria-labelledby',boostTitle.id);
    const boostOptions=element('div','ff-control-options',boostPanel);
    let pendingBoost=lockedBoost;
    const boostOff=button(boostOptions,'OFF','Boost lock off',()=>chooseBoost(false));
    const boostOn=button(boostOptions,'ON','Boost lock on',()=>chooseBoost(true));
    function chooseBoost(value){
      pendingBoost=!!value;
      boostOff.setAttribute('aria-pressed',String(!pendingBoost));
      boostOn.setAttribute('aria-pressed',String(pendingBoost));
    }
    const boostActions=element('div','ff-dialog-actions',boostPanel);
    button(boostActions,'CANCEL','Cancel boost lock',()=>{closeBoostDialog();visibility();});
    button(boostActions,'OK','Apply boost lock',()=>{
      lockedBoost=pendingBoost;
      try{root.localStorage.setItem(BOOST_KEY,lockedBoost?'1':'0');}catch(_){}
      resetInputs();closeBoostDialog();visibility();
    });
    function openBoostDialog(){
      if(!enabled||!started||!pauseAvailable||menuOpen||resetDialogOpen||steeringDialogOpen())return;
      resetInputs();chooseBoost(lockedBoost);
      boostDialogOpen=true;sizePause.setOpen(true);visibility();
      (pendingBoost?boostOn:boostOff).focus({preventScroll:true});
    }
    function closeBoostDialog(){
      if(!boostDialogOpen)return;
      boostDialogOpen=false;sizePause.setOpen(false);boostDialog.hidden=true;
    }
    boostDialog.addEventListener('keydown',event=>{
      if(event.key==='Escape'){event.preventDefault();event.stopPropagation();closeBoostDialog();visibility();canvas.focus({preventScroll:true});}
    });
    const weapons=Array.from({length:6},(_,i)=>button(overlay,'','Select weapon '+(i+1),()=>action(i+1),'ff-hud-hit'));
    const inventory=button(overlay,'','Use inventory item',()=>action(9),'ff-hud-hit');
    const prev=button(overlay,'','Previous inventory item',()=>action(7),'ff-hud-hit');
    const next=button(overlay,'','Next inventory item',()=>action(8),'ff-hud-hit');
    const rotate=element('div','ff-rotate',overlay);rotate.textContent='Rotate your device to landscape';
    const hud=weapons.concat(inventory,prev,next);
    function resetInputs(){left.reset();right.reset();menuQueue.length=0;actions.length=0;clearMenuTouch();}
    function reset(){resetInputs();closeResetDialog();closeSizeDialog();closeControlDialog();closeBoostDialog();}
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
      overlay.hidden=!enabled||!started;leftZone.hidden=rightZone.hidden=!playing||menuOpen||steeringDialogOpen();
      nl.hidden=nr.hidden=playing||steeringDialogOpen();
      resetButton.hidden=!resetAvailable();resetDialog.hidden=!resetDialogOpen;
      const visible=systemVisibility(playing,menuOpen,resetDialogOpen||steeringDialogOpen(),pauseAvailable,objectiveAvailable);
      pauseButton.hidden=controlButton.hidden=boostButton.hidden=!visible.pause;
      boostButton.setAttribute('aria-label',lockedBoost?'Boost lock on':'Boost lock off');boostButton.title=lockedBoost?'Boost lock on':'Boost lock off';
      boostButton.classList.toggle('ff-boost-locked',lockedBoost);objectiveButton.hidden=!visible.objective;sizeButton.hidden=!visible.size;
      sizeDialog.hidden=!sizeDialogOpen;controlDialog.hidden=!controlDialogOpen;boostDialog.hidden=!boostDialogOpen;
      for(const e of hud)e.hidden=!playing||!geometry||menuOpen||steeringDialogOpen();
      layoutHud();
    }
    function scene(active,canPause=active,canObjective=active,missionActive=true){
      active=!!active;canPause=!!canPause;canObjective=!!canObjective;
      if(!missionActive){reset();sizePause.clear();}
      if(active===playing&&canPause===pauseAvailable&&canObjective===objectiveAvailable&&missionActive)return;
      if(active!==playing){
        // A paused mission is still the same scene. Do not close its own modal.
        if(canPause)resetInputs();else reset();
      }
      if(!canPause){if(sizeDialogOpen)closeSizeDialog();if(controlDialogOpen)closeControlDialog();if(boostDialogOpen)closeBoostDialog();}
      playing=active;pauseAvailable=canPause;objectiveAvailable=canObjective;visibility();
    }
    function pauseTick(before,after,id,pulse,allowed){sizePause.tick(before,after,id,pulse,allowed);}
    function setHud(w,h,wx,wy,ww,wh,step,ix,iy,iw,ih){geometry={w,h,wx,wy,ww,wh,step,ix,iy,iw,ih};visibility();}
    function configure(){
      enabled=selector.value==='touch'||(selector.value==='auto'&&autoTouch(root.navigator.maxTouchPoints,
        root.matchMedia('(pointer: coarse)').matches,root.matchMedia('(hover: hover)').matches));
      doc.body.classList.toggle('ff-touch',enabled);if(enabled)layout();else reset();visibility();return enabled;
    }
    function preparePicture(){
      lockedWidth=pictureWidthFor(root.innerWidth,root.innerHeight);layout();return lockedWidth;
    }
    function begin(){started=true;visibility();}
    function end(){reset();sizePause.clear();geometry=null;started=false;playing=pauseAvailable=objectiveAvailable=false;visibility();}
    function sample(){
      if(!enabled||!playing||!started||menuOpen||steeringDialogOpen())return [0,0,0,0,0,0];
      const command=actions.shift()||0;
      return sampleSticks(left.state,right.state,command,selectedMode,lockedBoost);
    }
    canvas.addEventListener('pointerdown',event=>{
      if(!enabled||!started||resetDialogOpen||steeringDialogOpen()||(playing&&!menuOpen)||event.pointerType!=='touch'||gesture)return;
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
      menuScan,menuTouch,setMenuOpen,setMissionList,setNetworkList,resetProgressState,resetProgressResult,pauseTick,fullscreen,reset};
  }
  root.FFTouch=Object.assign(api,{create});
})(typeof window!=='undefined'?window:null);
