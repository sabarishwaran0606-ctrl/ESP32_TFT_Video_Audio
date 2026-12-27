// The page that the phone or laptop opens at http://192.168.4.1
#pragma once

static const char WEB_PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 TFT Video</title>
<style>
body{font:17px/1.45 system-ui,sans-serif;margin:0;background:#f3f5f4;color:#17211d}
main{max-width:520px;margin:auto;padding:20px}
h1{font-size:24px;margin:0 0 16px}
label.pick,button{display:block;box-sizing:border-box;width:100%;padding:14px;margin:0 0 12px;
border:1px solid #9db0a7;border-radius:8px;background:#fff;color:inherit;font:inherit;text-align:center;cursor:pointer}
label.pick{background:#0b6b4a;border-color:#0b6b4a;color:#fff;font-weight:600}
input[type=file]{position:absolute;opacity:0;width:1px;height:1px}
input:focus-visible+span{outline:2px solid #fff;outline-offset:4px}
video{width:100%;max-height:45vh;background:#000;border-radius:8px;display:none}
#status{margin:12px 0;min-height:1.5em}
.row{display:grid;grid-template-columns:1fr 1fr;gap:0 12px}
[hidden]{display:none!important}
code{overflow-wrap:anywhere;background:#e2e8e5;padding:1px 4px}
h2{font-size:17px;margin:24px 0 10px}
input[type=range]{width:45%;margin-left:8px;vertical-align:middle}
select{font:inherit;padding:8px;margin-left:8px}
</style></head><body><main>
<h1>ESP32 TFT Video</h1>
<label class="pick"><input id="file" type="file" accept="video/*"><span>Choose a video</span></label>
<div class="row" id="starts"><button id="cam">Start live camera</button>
<button id="scr">Share laptop screen</button></div>
<p id="tip" hidden>Keep this page visible in its own small window while you share. If it is hidden or minimised, the picture can slow down.</p>
<div id="help" hidden>
<p><b>Allow camera and screen sharing once in Chrome (Android or laptop)</b></p>
<ol><li>Open a new tab and go to<br><code>chrome://flags/#unsafely-treat-insecure-origin-as-secure</code></li>
<li>In the box, type <code id="origin"></code></li>
<li>Change Disabled to <b>Enabled</b> and tap <b>Relaunch</b>.</li>
<li>Open this page again and start again.</li></ol>
<p>iPhone and iPad browsers do not allow this. There, tap Choose a video and record one instead.</p></div>
<div id="live" class="row" hidden><button id="flip">Switch camera</button><button id="stop">Stop</button></div>
<video id="v" controls playsinline loop></video>
<p id="status" role="status">Connected. Choose a video, camera or screen.</p>
<p><label>Picture<select id="mode"><option value="fast">Smooth</option><option value="sharp">Sharp, slower</option></select></label></p>
<p><label>Speaker volume<input id="vol" type="range" min="0" max="100" value="50"></label></p>
<p><label>Picture delay<input id="delay" type="range" min="0" max="900" step="25" value="400"> <output id="dv">400 ms</output></label></p>
<p><label><input id="mic" type="checkbox"> Send microphone sound with the live camera</label></p>
<p><label><input id="here" type="checkbox"> Also play sound on this device</label></p>
<h2>Test and fix</h2>
<div class="row">
<button data-go="/beep">Sound test</button>
<button data-go="/bars">Colour test</button>
<button data-go="/turn">Turn picture</button>
<button data-go="/swap">Swap red and blue</button>
<button data-go="/invert">Invert colours</button>
</div>
</main>
<script>
var RATE=32000,MAXWAIT=RATE/2;
function $(i){return document.getElementById(i)}
var v=$('v'),st=$('status'),mode=$('mode');
var cv=document.createElement('canvas'),cx=cv.getContext('2d',{willReadFrequently:true});
var url=null,commands=[],count=0,since=0,holdUntil=0;
var stream=null,sendMs=50,micNode=null,lp=null,facing="environment";
var ac=null,monitor=null,sound=[],soundLen=0,pos=0,last=0,frames=[],lastShot=0;
// Browsers slow down normal timers when another window is in front. A worker timer keeps going.
var waiting={},waitId=0,clock=null;
try{
  clock=new Worker(URL.createObjectURL(new Blob(['onmessage=function(e){setTimeout(function(){postMessage(e.data.i)},e.data.t)}'])));
  clock.onmessage=function(e){var r=waiting[e.data];delete waiting[e.data];if(r)r()};
}catch(e){clock=null}
function wait(ms){return new Promise(function(r){
  if(!clock){setTimeout(r,ms);return}
  waiting[++waitId]=r;clock.postMessage({i:waitId,t:ms});
})}
function clearQueues(){sound=[];soundLen=0;frames=[]}

// ---- sound: video -> low-pass -> 32 kHz mono 16-bit samples ----
function startSound(){
  try{
    if(!ac){
      ac=new (window.AudioContext||window.webkitAudioContext)();
      var src=ac.createMediaElementSource(v),sp=ac.createScriptProcessor(2048,2,1);
      lp=ac.createBiquadFilter();lp.type='lowpass';lp.frequency.value=13000;
      monitor=ac.createGain();monitor.gain.value=$('here').checked?1:0;
      src.connect(monitor);monitor.connect(ac.destination);
      src.connect(lp);lp.connect(sp);sp.connect(ac.destination);
      sp.onaudioprocess=onSound;
    }
    if(ac.state!=='running')ac.resume();
  }catch(e){st.textContent='This browser cannot send the sound. Try Chrome or Safari.'}
}
function onSound(e){
  if(v.paused)return;
  var b=e.inputBuffer,l=b.getChannelData(0),r=b.numberOfChannels>1?b.getChannelData(1):l;
  var g=$('vol').value/100,step=ac.sampleRate/RATE,n=l.length,out=new Int16Array(Math.ceil(n/step)+2),k=0;
  g*=g;
  // pos is measured from the last sample of the previous block
  while(pos<n){
    var i=Math.floor(pos),f=pos-i,x=i?(l[i-1]+r[i-1])/2:last,y=(l[i]+r[i])/2,s=(x+(y-x)*f)*g*32767;
    out[k++]=s>32767?32767:s<-32768?-32768:s;
    pos+=step;
  }
  pos-=n;last=(l[n-1]+r[n-1])/2;
  sound.push(out.subarray(0,k));soundLen+=k;
  while(soundLen>MAXWAIT)soundLen-=sound.shift().length;
}
function packet(pic){
  var a=soundLen*2,o=new Uint8Array(a+(pic?pic.length:0)),p=0;
  sound.forEach(function(s){o.set(new Uint8Array(s.buffer,s.byteOffset,s.length*2),p);p+=s.length*2});
  sound=[];soundLen=0;
  if(pic)o.set(pic,a);
  return {a:a,body:o};
}

// ---- page controls ----
document.addEventListener('click',startSound);
$('file').onchange=function(){
  if(!this.files[0])return;
  stopLive();
  if(url)URL.revokeObjectURL(url);
  clearQueues();
  url=URL.createObjectURL(this.files[0]);
  v.style.display='block';v.src=url;
  st.textContent='Loading video...';
  startSound();
  var p=v.play();if(p)p.catch(function(){if(!v.error)st.textContent='Press play on the video.'});
};
v.onerror=function(){st.textContent='This browser cannot play that file. Try an MP4 (H.264) video.'};
v.onpause=function(){if(!v.error)st.textContent='Paused.'};
v.onseeking=clearQueues;
v.onplaying=function(){startSound();count=0;since=performance.now();st.textContent='Sending to the display...'};
// ---- live camera and laptop screen ----
function stopLive(){
  if(micNode){micNode.disconnect();micNode=null}
  if(!stream)return;
  stream.getTracks().forEach(function(t){t.onended=null;t.stop()});
  stream=null;v.pause();v.srcObject=null;v.controls=true;v.style.display='none';
  $('live').hidden=$('tip').hidden=true;$('starts').hidden=false;clearQueues();
  st.textContent='Stopped.';
}
async function startLive(kind){
  var md=navigator.mediaDevices,screen=kind==='screen';
  if(!window.isSecureContext||!md){
    $('origin').textContent=location.origin;$('help').hidden=false;
    st.textContent='This browser is blocking the camera and screen. Follow the steps above.';
    return;
  }
  if(screen&&!md.getDisplayMedia){
    st.textContent='Mobile browsers cannot share the screen. Open this page on a laptop.';
    return;
  }
  stopLive();v.pause();
  startSound();
  st.textContent=screen?'Choose what to share...':'Starting the camera...';
  var got;
  try{
    got=screen?await md.getDisplayMedia({video:{frameRate:{ideal:30}},audio:true}):
      await md.getUserMedia({
        video:{facingMode:facing,width:{ideal:640},height:{ideal:480}},
        audio:$('mic').checked?{echoCancellation:true,noiseSuppression:true}:false});
  }catch(e){
    st.textContent=e.name==='NotAllowedError'?'Permission was refused or cancelled. Try again and allow it.':
      e.name==='NotFoundError'?'No camera or microphone was found.':'It could not start. Close other apps that use the camera and try again.';
    return;
  }
  stream=got;
  $('help').hidden=$('starts').hidden=true;$('live').hidden=false;$('flip').hidden=screen;$('tip').hidden=!screen;
  if(url){URL.revokeObjectURL(url);url=null}
  v.removeAttribute('src');v.controls=false;v.style.display='block';
  clearQueues();
  var pic=got.getVideoTracks(),snd=got.getAudioTracks();
  pic[0].onended=stopLive;
  // The video element gets the picture only; live sound goes straight to the sound path
  v.srcObject=new MediaStream(pic);
  if(ac&&snd.length){micNode=ac.createMediaStreamSource(new MediaStream(snd));micNode.connect(lp)}
  try{await v.play()}catch(e){st.textContent='Press Stop, then start again.'}
}
$('cam').onclick=function(){startLive('camera')};
$('scr').onclick=function(){startLive('screen')};
$('stop').onclick=stopLive;
$('flip').onclick=function(){facing=facing==='user'?'environment':'user';startLive('camera')};
$('mic').onchange=function(){if(stream&&!$('flip').hidden)startLive('camera')};
$('delay').oninput=function(){$('dv').textContent=this.value+' ms'};
$('here').onchange=function(){if(monitor)monitor.gain.value=this.checked?1:0};
document.querySelectorAll('[data-go]').forEach(function(b){b.onclick=function(){commands.push(b.dataset.go)}});

// ---- picture ----
function shot(){
  var sharp=mode.value==='sharp',w=sharp?320:160,h=sharp?240:120;
  if(cv.width!==w){cv.width=w;cv.height=h}
  var s=Math.min(w/v.videoWidth,h/v.videoHeight),dw=v.videoWidth*s,dh=v.videoHeight*s;
  cx.fillStyle='#000';cx.fillRect(0,0,w,h);
  cx.drawImage(v,(w-dw)/2,(h-dh)/2,dw,dh);
  var p=cx.getImageData(0,0,w,h).data,o=new Uint8Array(w*h*2);
  for(var i=0,j=0;i<p.length;i+=4){
    var c=(p[i]>>3)<<11|(p[i+1]>>2)<<5|p[i+2]>>3;
    o[j++]=c>>8;o[j++]=c&255;
  }
  return o;
}
async function send(pic,part){
  var k=packet(pic);
  if(!k.body.length)return;
  var r=await fetch('/av/'+k.a+'/'+part,{method:'POST',body:k.body});
  if(!r.ok)throw 0;
  await r.text();
}
async function run(){
  while(true){
    try{
      if(commands.length){
        var go=commands.shift();
        await fetch(go,{cache:'no-store'});
        if(go!=='/beep')holdUntil=performance.now()+1200;
        continue;
      }
      var now=performance.now(),due=null;
      // Live pictures without sound have nothing to wait for
      var hold=stream&&!micNode?0:$('delay').value-sendMs;
      if(!v.paused&&v.readyState>=2&&v.videoWidth&&now-lastShot>=30){
        lastShot=now;frames.push({t:now,d:shot()});
      }
      // Hold each picture back so that it matches the buffered sound
      while(frames.length&&now-frames[0].t>=hold)due=frames.shift().d;
      if(now<holdUntil)due=null;
      if(!due){
        if(soundLen)await send(null,0);
        await wait(5);
        continue;
      }
      var began=performance.now();
      if(due.length>38400)for(var i=0;i<4;i++)await send(due.subarray(i*38400,(i+1)*38400),i+1);
      else await send(due,0);
      sendMs+=(performance.now()-began-sendMs)*0.1;
      count++;
      var t=performance.now()-since;
      if(t>2000&&!v.paused){
        st.textContent=ac&&ac.state==='running'?'Playing: '+(count*1000/t).toFixed(1)+' pictures per second':'Tap this page to turn on the sound.';
        count=0;since=performance.now();
      }
    }catch(e){
      st.textContent='Lost connection. Check that you are still on the ESP32-TFT Wi-Fi.';
      clearQueues();
      await wait(1000);
    }
  }
}
run();
</script></body></html>)HTML";
