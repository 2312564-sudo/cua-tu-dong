#pragma once
// Trang quet mat: http://<ESP32>/face
// - Hinh: luong MJPEG cong 81.
// - Nhan dien: tim mat tren ca anh, cat vung mat roi phong to len 224 diem anh moi tinh dac trung,
//   nen dung xa (mat nho) van so duoc.
// - Dang ky: nhap PIN quan tri -> tu chup 5 mau khi thay mat -> nhap ten -> luu.
const char FACE_PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Quét mặt</title>
<style>
:root{--bg:#eef1f0;--card:#fff;--fg:#1c2422;--mu:#5e6b67;--line:#d4dbd8;--ok:#1f7a55;--bad:#a8432d;--ac:#2a5d8f;--warn:#b07d10}
@media(prefers-color-scheme:dark){:root{--bg:#111716;--card:#1a2220;--fg:#e4ebe8;--mu:#93a29d;--line:#2c3734;--ok:#3fa77a;--bad:#d0664e;--ac:#6fa3d6;--warn:#d9a640}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font-family:system-ui,sans-serif;font-size:15px}
main{max-width:480px;margin:0 auto;padding:14px;display:flex;flex-direction:column;gap:12px}
.top{display:flex;justify-content:space-between;align-items:center}h1{font-size:20px;margin:0}a{color:var(--ac);text-decoration:none}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:14px;display:flex;flex-direction:column;gap:10px}
#wrap{position:relative;background:#000;border-radius:10px;overflow:hidden;aspect-ratio:3/2}#view{width:100%;height:100%;display:block;background:#000}
#ov{position:absolute;inset:0;width:100%;height:100%}
#banner{font-size:19px;font-weight:600;text-align:center;padding:12px;border-radius:10px;background:var(--bg)}
#banner.ok{background:var(--ok);color:#fff}#banner.bad{background:var(--bad);color:#fff}#banner.warn{background:var(--warn);color:#fff}
.mu{color:var(--mu);font-size:13px}
.tabs{display:grid;grid-template-columns:1fr 1fr;gap:8px}
button{font:inherit;font-size:16px;font-weight:600;border:0;border-radius:12px;padding:14px;color:#fff;background:var(--ac);cursor:pointer}
button:active{transform:scale(.97)}button.sel{outline:3px solid var(--fg)}.g{background:#666}.r{background:var(--bad)}.o{background:var(--ok)}
input{font:inherit;width:100%;padding:12px;border-radius:10px;border:1px solid var(--line);background:var(--bg);color:var(--fg)}
.bar{height:10px;border-radius:5px;background:var(--bg);overflow:hidden}.bar i{display:block;height:100%;width:0;background:var(--ok);transition:width .3s}
li{display:flex;justify-content:space-between;align-items:center;padding:8px 0;border-bottom:1px solid var(--line)}
li button{padding:6px 12px;font-size:14px}ul{list-style:none;padding:0;margin:0}
</style></head><body><main>
<div class="top"><h1>Quét mặt mở cửa</h1><a href="/">&larr; Điều khiển</a></div>
<div class="card"><div id="wrap"><canvas id="view"></canvas><canvas id="ov"></canvas></div>
 <div id="banner">Đang tải mô hình nhận diện...</div><div class="mu" id="info"></div></div>
<div class="tabs"><button id="tScan" class="sel" onclick="goScan()">Quét để mở</button><button id="tReg" class="g" onclick="goReg()">Đăng ký mặt</button></div>

<div class="card" id="pinBox" hidden><b>Nhập mã PIN quản trị</b>
 <input id="pin" type="password" inputmode="numeric" placeholder="Mã PIN (mặc định 1234)">
 <button onclick="checkPin()">Xác nhận</button><div class="mu" id="pinMsg"></div></div>

<div class="card" id="regBox" hidden><b>Đăng ký gương mặt</b>
 <div class="mu" id="regHelp">Nhìn vào camera. Hệ thống tự chụp 5 mẫu, mỗi lần chụp hãy nghiêng đầu nhẹ.</div>
 <div class="bar"><i id="prog"></i></div>
 <div id="nameBox" hidden><input id="nm" placeholder="Tên người (vd: Thien)"><button class="o" style="width:100%;margin-top:8px" onclick="saveFace()">Lưu gương mặt</button></div>
 <button class="g" onclick="restartReg()">Chụp lại từ đầu</button></div>

<div class="card"><b>Đã đăng ký</b><ul id="list"></ul><div class="mu">Xóa cần mã PIN quản trị.</div></div>
<details class="card"><summary><b>Mẹo quét nhanh</b></summary><div class="mu">
Đứng cách camera 40 cm đến 1,2 m. Mặt đủ sáng, không ngồi ngược sáng, không chiếu đèn thẳng vào camera.
Ảnh bị ngược thì bấm nút dưới.</div><button class="g" onclick="flip()">Xoay ảnh 180 độ</button></details>
</main>
<script src="https://cdn.jsdelivr.net/npm/@vladmandic/face-api@1.7.13/dist/face-api.js"></script>
<script>
const MODEL='https://cdn.jsdelivr.net/npm/@vladmandic/face-api@1.7.13/model';
const THRESH=0.42, NEED=3, COOLDOWN=8000, SAMPLES=5, MIN_PX=40, FRAME_MS=1000;  // 1 anh/giay; THRESH nho = kho mo bang mat la
const $=i=>document.getElementById(i),view=$('view'),vc=view.getContext('2d'),ov=$('ov'),oc=ov.getContext('2d');
const cam=new Image();cam.crossOrigin='anonymous';  // tai anh ngam, loi thi giu anh cu: khong bi man den
const work=document.createElement('canvas'),wc=work.getContext('2d',{willReadFrequently:true});
const crop=document.createElement('canvas');crop.width=crop.height=224;const cc=crop.getContext('2d');
let lastSeen=0,mode='scan',ready=false,opt=null,cropOpt=null,matcher=null,hits={},lastUnlock=0,pinOk='',samples=[],lastShot=0,miss=0,fps=0,frames=0;
const JPG='http://'+location.hostname+':81/jpg';
function banner(t,c){const b=$('banner');b.textContent=t;b.className=c||''}
function tab(s){$('tScan').className=s?'sel':'g';$('tReg').className=s?'g':'sel'}
function goScan(){mode='scan';tab(true);$('pinBox').hidden=true;$('regBox').hidden=true;banner('Đang quét...')}
function goReg(){tab(false);$('regBox').hidden=true;if(pinOk){startReg();return}mode='pin';$('pinBox').hidden=false;$('pin').focus();banner('Nhập mã PIN để đăng ký')}
async function checkPin(){const p=$('pin').value;if(!p){$('pinMsg').textContent='Nhập mã PIN';return}
 try{const r=await (await fetch('/pin',{method:'POST',body:new URLSearchParams({pin:p})})).json();
  if(r.ok){pinOk=p;$('pinBox').hidden=true;startReg()}else{$('pinMsg').textContent='Sai mã PIN, thử lại'}}catch(e){$('pinMsg').textContent='Không nối được ESP32'}}
function startReg(){mode='reg';samples=[];$('prog').style.width='0';$('nameBox').hidden=true;$('regBox').hidden=false;
 $('regHelp').textContent='Nhìn vào camera. Hệ thống tự chụp 5 mẫu, mỗi lần chụp hãy nghiêng đầu nhẹ.';banner('Nhìn vào camera để đăng ký','warn')}
function restartReg(){startReg()}
async function saveFace(){const n=$('nm').value.trim();if(!n){banner('Nhập tên trước khi lưu','bad');return}
 const all=samples.flat();  // luu ca 5 mau, khong lay trung binh
 try{const r=await (await fetch('/faces/add',{method:'POST',body:new URLSearchParams({name:n,pin:pinOk,d:all.map(v=>v.toFixed(4)).join(',')})})).json();
  if(r.ok){banner('Đã lưu '+n+'. Chuyển sang quét thử','ok');await loadFaces();$('regBox').hidden=true;setTimeout(goScan,1500)}else banner(r.msg||'Lưu lỗi','bad')}
 catch(e){banner('Không lưu được, kiểm tra kết nối','bad')}}
async function loadFaces(){let f=[];try{f=await (await fetch('/faces')).json()}catch(e){}
 $('list').innerHTML=f.length?'':'<li class="mu">Chưa có ai</li>';
 f.forEach(x=>{const li=document.createElement('li');li.innerHTML='<span>'+x.name+'</span>';const b=document.createElement('button');
  b.className='r';b.textContent='Xóa';b.onclick=()=>delFace(x.name);li.appendChild(b);$('list').appendChild(li)});
 const lab=f.filter(x=>x.d&&x.d.length>=128&&x.d.length%128==0).map(x=>{const ds=[];for(let i=0;i<x.d.length;i+=128)ds.push(new Float32Array(x.d.slice(i,i+128)));return new faceapi.LabeledFaceDescriptors(x.name,ds)});
 matcher=lab.length?new faceapi.FaceMatcher(lab,THRESH):null}
async function delFace(n){if(!pinOk){goReg();banner('Nhập PIN rồi bấm Xóa lại','warn');return}
 await fetch('/faces/del',{method:'POST',body:new URLSearchParams({name:n,pin:pinOk})});loadFaces();banner('Đã xóa '+n)}
async function unlock(n){lastUnlock=Date.now();banner('Xin chào '+n+'. Đang mở cửa...','ok');
 try{const r=await (await fetch('/face/unlock',{method:'POST',body:new URLSearchParams({name:n})})).json();if(!r.ok)banner(r.msg,'warn')}catch(e){banner('Không gửi được lệnh mở cửa','bad')}}
async function flip(){try{await fetch('/flip',{method:'POST'});banner('Đã xoay ảnh')}catch(e){}}
let frameStart=0;
function grab(){frameStart=Date.now();cam.src=JPG+'?t='+frameStart}
function next(){setTimeout(grab,Math.max(0,FRAME_MS-(Date.now()-frameStart)))}
cam.onerror=async()=>{let m='Camera chưa gửi được ảnh, đang thử lại...';
 try{const d=await (await fetch('/status')).json();if(!d.cam)m='ESP32 không thấy camera. Rút điện, cắm chặt cáp camera, cắm điện lại.'}catch(e){m='Mất kết nối tới ESP32, đang thử lại...'}
 $('info').textContent=m;setTimeout(grab,2000)};
function box(b,label,c){ov.width=work.width;ov.height=work.height;oc.clearRect(0,0,ov.width,ov.height);if(!b)return;
 oc.strokeStyle=c;oc.lineWidth=4;oc.strokeRect(b.x,b.y,b.width,b.height);if(label){oc.fillStyle=c;oc.font='bold 20px sans-serif';oc.fillText(label,b.x,Math.max(20,b.y-8))}}
// Cat vung mat (rong them 60%) va phong to len 224x224 de tinh dac trung chinh xac hon khi mat nho
async function describe(b){const m=Math.max(b.width,b.height)*1.6,cx=b.x+b.width/2,cy=b.y+b.height/2;
 cc.fillStyle='#000';cc.fillRect(0,0,224,224);cc.drawImage(work,cx-m/2,cy-m/2,m,m,0,0,224,224);
 return await faceapi.detectSingleFace(crop,cropOpt).withFaceLandmarks(true).withFaceDescriptor()}
cam.onload=async()=>{
 if(view.width!==cam.naturalWidth){view.width=cam.naturalWidth;view.height=cam.naturalHeight}
 vc.drawImage(cam,0,0);
 if(ready&&mode!=='pin'){
  if(work.width!==cam.naturalWidth){work.width=cam.naturalWidth;work.height=cam.naturalHeight}
  try{wc.drawImage(cam,0,0);frames++;$('info').textContent='Camera: '+fps+' khung/giây';
   const det=await faceapi.detectSingleFace(work,opt);
   if(!det){hits={};box(null);miss++;if(mode=='scan'&&Date.now()-lastUnlock>3000)banner(miss>10?'Không thấy mặt. Nhìn thẳng vào camera':'Đang quét...')}
   else{miss=0;const b=det.box;
    if(b.width<MIN_PX){box(b,'Lại gần hơn','#d9a400');banner('Thấy mặt nhưng xa quá, lại gần một chút','warn')}
    else{const f=await describe(b);
     if(!f){box(b,'Nhìn thẳng','#d9a400');banner('Nhìn thẳng vào camera','warn')}
     else if(mode=='reg'){box(b,'Đang chụp','#1f7a55');
      if(samples.length<SAMPLES&&Date.now()-lastShot>700){samples.push(Array.from(f.descriptor));lastShot=Date.now();
       $('prog').style.width=(samples.length/SAMPLES*100)+'%';banner('Đã chụp '+samples.length+'/'+SAMPLES+'. Nghiêng đầu nhẹ','warn');
       if(samples.length==SAMPLES){$('nameBox').hidden=false;$('regHelp').textContent='Chụp xong. Nhập tên rồi bấm Lưu.';banner('Chụp xong. Nhập tên và bấm Lưu','ok');$('nm').focus()}}}
     else if(!matcher){box(b,'','#d9a400');banner('Chưa có gương mặt nào. Bấm Đăng ký mặt','warn')}
     else{const m=matcher.findBestMatch(f.descriptor);
      if(m.label!=='unknown'){if(Date.now()-lastSeen>1000){lastSeen=Date.now();fetch('/face/seen',{method:'POST'}).catch(()=>{})}for(const k in hits)if(k!==m.label)delete hits[k];hits[m.label]=(hits[m.label]||0)+1;box(b,m.label+' '+Math.round((1-m.distance)*100)+'%','#1f7a55');
       if(Date.now()-lastUnlock>3000)banner('Nhận ra '+m.label,'ok');
       if(hits[m.label]>=NEED&&Date.now()-lastUnlock>COOLDOWN){hits={};unlock(m.label)}}
      else{hits={};box(b,'Người lạ','#a8432d');banner('Không nhận ra gương mặt này','bad')}}}}}
  catch(e){$('info').textContent='Lỗi: '+e.message}}
 next()};
setInterval(()=>{fps=frames;frames=0},1000);
$('pin').addEventListener('keydown',e=>{if(e.key==='Enter')checkPin()});
(async()=>{grab();
 if(typeof faceapi==='undefined'){banner('Không tải được thư viện. Máy này cần Internet lần đầu','bad');return}
 try{await faceapi.tf.setBackend('webgl');await faceapi.tf.ready();
  await Promise.all([faceapi.nets.tinyFaceDetector.loadFromUri(MODEL),faceapi.nets.faceLandmark68TinyNet.loadFromUri(MODEL),faceapi.nets.faceRecognitionNet.loadFromUri(MODEL)]);
  opt=new faceapi.TinyFaceDetectorOptions({inputSize:416,scoreThreshold:0.3});
  cropOpt=new faceapi.TinyFaceDetectorOptions({inputSize:224,scoreThreshold:0.3});
  ready=true;await loadFaces();goScan()}
 catch(e){banner('Không tải được mô hình: '+e.message,'bad')}
 })();
</script></body></html>)HTML";
