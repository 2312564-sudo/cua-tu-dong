#pragma once
// Trang dieu khien chinh: http://192.168.4.1 hoac http://cuathongminh.local
const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Cửa thông minh</title>
<style>
:root{--bg:#eef1f0;--card:#fff;--fg:#1c2422;--mu:#5e6b67;--line:#d4dbd8;--ok:#1f7a55;--bad:#a8432d;--ac:#2a5d8f;--warn:#b07d10}
@media(prefers-color-scheme:dark){:root{--bg:#111716;--card:#1a2220;--fg:#e4ebe8;--mu:#93a29d;--line:#2c3734;--ok:#3fa77a;--bad:#d0664e;--ac:#6fa3d6;--warn:#d9a640}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font-family:system-ui,sans-serif;font-size:15px}
main{max-width:460px;margin:0 auto;padding:16px;display:flex;flex-direction:column;gap:12px}
h1{font-size:22px;margin:4px 0 0}.mu{color:var(--mu);font-size:13px}
.net{display:flex;justify-content:space-between;align-items:center;width:100%;padding:12px;margin-top:6px;border:1px solid var(--line);border-radius:10px;background:var(--bg);color:var(--fg);font-size:15px;font-weight:500}
.net small{color:var(--mu);font-weight:400}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px;display:flex;flex-direction:column;gap:10px}
.lbl{font-size:12px;letter-spacing:.06em;text-transform:uppercase;color:var(--mu)}
.door{display:flex;align-items:center;gap:14px}
.icon{width:64px;height:64px;border-radius:16px;display:grid;place-items:center;font-size:30px;background:var(--bg);transition:.3s}
.door.open .icon{background:var(--ok);color:#fff}.door.move .icon{background:var(--warn);color:#fff}
.dst{font-size:26px;font-weight:600}
.row{display:grid;grid-template-columns:1fr 1fr;gap:10px}
button{font:inherit;font-size:17px;font-weight:600;border:0;border-radius:12px;padding:16px;color:#fff;cursor:pointer;transition:transform .1s,opacity .2s}
button:active{transform:scale(.96)}button:disabled{opacity:.4}
.o{background:var(--ok)}.c{background:var(--bad)}.a{background:var(--ac)}.n{background:var(--fg);color:var(--bg)}
.st{display:flex;align-items:center;gap:8px;font-size:14px}.dot{width:10px;height:10px;border-radius:50%;background:var(--mu);flex:none}
.on .dot{background:var(--ok)}.off .dot{background:var(--bad)}
input{font:inherit;width:100%;padding:12px;border-radius:10px;border:1px solid var(--line);background:var(--bg);color:var(--fg)}
#toast{position:fixed;left:50%;bottom:24px;transform:translateX(-50%) translateY(120px);background:var(--fg);color:var(--bg);padding:12px 18px;border-radius:12px;transition:.3s;max-width:90%;text-align:center}
#toast.show{transform:translateX(-50%) translateY(0)}
details summary{cursor:pointer;font-weight:600}ol{margin:6px 0;padding-left:20px;line-height:1.7}
.pop{position:fixed;inset:0;background:rgba(0,0,0,.5);display:flex;align-items:center;justify-content:center;padding:16px;z-index:50}
.pop[hidden]{display:none}.popbox{background:var(--panel,var(--card));color:var(--fg);border-radius:16px;padding:22px;max-width:360px;width:100%;text-align:center;display:flex;flex-direction:column;gap:12px}
.popbox h2{margin:0;font-size:20px}.popbox p{margin:0;line-height:1.5}.popbox .okc{color:var(--open,var(--ok))}.popbox .badc{color:var(--close,var(--bad))}
.popbox button{width:100%}
</style></head><body><main>
<div><h1>Cửa thông minh</h1><div class="mu">ESP32-S3 · servo · camera OV5640</div></div>
<div class="card">
 <div class="door" id="door"><div class="icon" id="icon">&#128274;</div><div><div class="lbl">Trạng thái cửa</div><div class="dst" id="dst">Đang đọc...</div></div></div>
 <div class="row"><button class="o" id="bo" onclick="cmd('open')">Mở cửa</button><button class="c" id="bc" onclick="cmd('close')">Đóng cửa</button></div>
 <button class="a" onclick="location.href='/face'">Quét mặt mở cửa</button>
</div>
<div class="card"><div class="lbl">Kết nối</div>
 <div class="st" id="sEsp"><span class="dot"></span><span>Đang nối tới ESP32...</span></div>
 <div class="st" id="sSta"><span class="dot"></span><span>WiFi nhà: ...</span></div>
 <div class="st" id="sBle"><span class="dot"></span><span>Bluetooth: ...</span></div>
</div>
<div class="card"><details><summary>Chỉnh góc cửa (khi bị lệch)</summary>
 <p class="mu">Mỗi lần bấm, servo nhích khoảng 10 độ. Đưa cửa về đúng vị trí đóng rồi bấm "Đặt làm vị trí đóng".</p>
 <div class="row"><button class="n" onclick="nudge('close')">&larr; Nhích về đóng</button><button class="n" onclick="nudge('open')">Nhích về mở &rarr;</button></div>
 <button class="a" style="margin-top:8px;width:100%" onclick="setClosed()">Đặt làm vị trí đóng</button></details></div>
<div class="card"><details><summary>Cài WiFi nhà cho ESP32</summary>
 <p class="mu">Sau khi lưu, điện thoại ở WiFi nhà mở http://cuathongminh.local hoặc IP hiện ở mục Kết nối.</p>
 <button class="a" style="width:100%" id="bScan" onclick="scan()">Quét WiFi xung quanh</button>
 <div id="nets" class="mu"></div>
 <input id="s" placeholder="Tên WiFi nhà" style="margin-top:8px"><input id="p" placeholder="Mật khẩu" type="password" style="margin-top:8px">
 <button class="n" style="margin-top:8px;width:100%" onclick="wifi()">Lưu và kết nối</button>
 <button class="n" style="margin-top:8px;width:100%" id="bTry" onclick="wifiTry()" hidden>Dừng thử kết nối</button>
 <button class="c" style="margin-top:8px;width:100%" id="bReset" onclick="resetWifi()">Reset WiFi (về WiFi mặc định CuaThongMinh)</button>
 <p class="mu" style="margin:4px 0 0">ESP32 quên WiFi nhà đã lưu, chỉ còn phát WiFi CuaThongMinh (mật khẩu 12345678, http://192.168.4.1). Bluetooth vẫn dùng được.</p></details></div>
<div class="card"><details><summary>Điều khiển bằng Bluetooth</summary>
 <p class="mu">Trình duyệt chỉ cho dùng Bluetooth trên trang an toàn, nên trang này (mở từ ESP32) không nối Bluetooth được. Có 2 cách:</p>
 <ol><li>Mở file <b>dieu-khien.html</b> (thư mục web của dự án) bằng Chrome trên Android hoặc máy tính, bấm <b>Kết nối CuaThongMinh-BLE</b>.</li>
 <li>Hoặc cài app <b>nRF Connect</b>: Scan, chọn CuaThongMinh-BLE, Connect, ghi chữ <b>OPEN</b> hoặc <b>CLOSE</b> vào đặc tính 6e400002.</li>
 <li>Không ghép đôi (pair) trong cài đặt Bluetooth của máy.</li></ol></details></div>
</main><div id="toast"></div>
<div class="pop" id="pop" hidden><div class="popbox"><h2 id="popT"></h2><p id="popM"></p><button class="b-conn a" onclick="document.getElementById('pop').hidden=true">Đóng</button></div></div>

<script>
const $=i=>document.getElementById(i);const names={MO:'Đang mở',DONG:'Đang đóng','DANG MO':'Đang quay mở...','DANG DONG':'Đang quay đóng...'};

// Cho ket qua sau khi gui WiFi: ESP32 noi duoc thi hien popup thanh cong, qua 30 giay chua duoc thi bao loi
let waitSsid='',waitUntil=0,espLost=false;
function popup(ok,title,msg){const t=document.getElementById('popT');t.textContent=title;t.className=ok?'okc':'badc';document.getElementById('popM').textContent=msg;document.getElementById('pop').hidden=false}
function watchWifi(ssid){waitSsid=ssid;waitUntil=Date.now()+30000;espLost=false}
function checkWifi(sta,ssid,ip){if(!waitSsid)return;
  if(sta&&ssid===waitSsid){popup(true,'Kết nối thành công','ESP32 đã vào WiFi "'+ssid+'". Địa chỉ mới: http://'+ip+(ip?' (hoặc http://cuathongminh.local)':''));waitSsid='';return}
  if(Date.now()>waitUntil){if(espLost)popup(false,'Mất kết nối với ESP32','Trang không còn nối được ESP32 nên không biết kết quả. Có thể ESP32 đã chuyển sang WiFi "'+waitSsid+'": nối máy vào WiFi đó rồi mở http://cuathongminh.local, hoặc mở lại qua WiFi CuaThongMinh (192.168.4.1).');
    else popup(false,'Chưa kết nối được','ESP32 không vào được WiFi "'+waitSsid+'". Kiểm tra lại mật khẩu, hoặc mạng đó chỉ phát 5 GHz.');waitSsid=''}}
setInterval(()=>{if(waitSsid&&Date.now()>waitUntil)checkWifi(false,'','')},2000);
let tt;function toast(m){$('toast').textContent=m;$('toast').classList.add('show');clearTimeout(tt);tt=setTimeout(()=>$('toast').classList.remove('show'),2200)}
function set(id,ok,t){const e=$(id);e.className='st '+(ok?'on':'off');e.lastElementChild.textContent=t}
async function upd(){try{const c=new AbortController();setTimeout(()=>c.abort(),2500);const d=await (await fetch('/status',{signal:c.signal})).json();
 $('dst').textContent=names[d.door]||d.door;const mv=d.door.startsWith('DANG');
 $('door').className='door'+(mv?' move':(d.door=='MO'?' open':''));$('icon').innerHTML=d.door=='MO'||d.door=='DANG MO'?'&#128275;':'&#128274;';
 $('bo').disabled=mv||d.door=='MO';$('bc').disabled=mv||d.door=='DONG';
 checkWifi(d.sta,d.ssid,d.ip);set('sEsp',true,'Đã nối tới ESP32');wstop=!!d.wstop;set('sSta',d.sta,d.sta?('WiFi nhà: đã nối "'+d.ssid+'", IP '+d.ip):(d.ssid?(d.wstop?('WiFi nhà: đã dừng thử nối "'+d.ssid+'"'):('WiFi nhà: đang thử nối "'+d.ssid+'" (chưa được)')):'WiFi nhà: chưa cài (vẫn dùng được qua CuaThongMinh)'));
 set('sBle',d.ble,d.ble?'Bluetooth: có thiết bị đang nối':'Bluetooth: sẵn sàng, chưa ai nối');
 $('bReset').disabled=!d.ssid;
 const bt=$('bTry');bt.hidden=!d.ssid||d.sta;bt.textContent=d.wstop?('Thử kết nối lại WiFi "'+d.ssid+'"'):('Dừng thử kết nối WiFi "'+d.ssid+'"')}
 catch(e){espLost=true;set('sEsp',false,'Mất kết nối tới ESP32, đang thử lại...');$('bo').disabled=$('bc').disabled=true}}
async function cmd(c){$('bo').disabled=$('bc').disabled=true;try{const d=await (await fetch('/'+c,{method:'POST'})).json();
 toast(d.ok?(c=='open'?'Đã gửi lệnh mở cửa':'Đã gửi lệnh đóng cửa'):d.msg)}catch(e){toast('Không gửi được lệnh. Kiểm tra WiFi CuaThongMinh')}upd()}
function bars(r){return r>-55?'Sóng mạnh':r>-70?'Sóng khá':'Sóng yếu'}
function showNets(l){if(!l.length){$('nets').textContent='Không thấy WiFi 2.4 GHz nào.';return}$('nets').innerHTML='Chọn WiFi (ESP32 chỉ thấy mạng 2.4 GHz):';
 l.forEach(n=>{const b=document.createElement('button');b.className='net';b.type='button';b.innerHTML='<span></span><small></small>';
  b.firstChild.textContent=(n.k?'\u{1F512} ':'')+n.s;b.lastChild.textContent=bars(n.r)+' ('+n.r+' dBm)';
  b.onclick=()=>{$('s').value=n.s;$('p').value='';$('p').focus();toast('Đã chọn '+n.s+'. Nhập mật khẩu')};$('nets').appendChild(b)})}
async function scan(){$('bScan').disabled=true;$('nets').textContent='Đang quét, khoảng 3-5 giây...';
 let done=false;try{await fetch('/scan?start=1')}catch(e){}
 for(let i=0;i<20&&!done;i++){await new Promise(r=>setTimeout(r,800));try{const d=await (await fetch('/scan')).json();if(!d.busy){showNets(d.list);done=true}}catch(e){}}  // luc quet WiFi co the chap chon 1-2 giay
 if(!done)$('nets').textContent='Quét chưa xong, bấm lại.';$('bScan').disabled=false}
async function wifi(){const s=$('s').value.trim();if(!s){toast('Nhập tên WiFi trước');return}
 await fetch('/wifi',{method:'POST',body:new URLSearchParams({ssid:s,pass:$('p').value})});toast('Đã lưu. ESP32 đang nối "'+s+'"...');watchWifi(s)}
// Reset WiFi: ESP32 quen WiFi nha. Neu trang dang mo qua WiFi nha thi ESP32 se roi mang nay -> trang mat ket noi
async function resetWifi(){
 if(!confirm('ESP32 sẽ quên WiFi nhà và chỉ dùng WiFi mặc định CuaThongMinh. Tiếp tục?'))return;
 const viaAp=location.hostname==='192.168.4.1';waitSsid='';$('bReset').disabled=true;
 try{const c=new AbortController();setTimeout(()=>c.abort(),4000);
  await (await fetch('/wifi/reset',{method:'POST',signal:c.signal})).json();
  if(viaAp)popup(true,'Đã reset WiFi','ESP32 đã quên WiFi nhà, giờ chỉ dùng WiFi CuaThongMinh (http://192.168.4.1). Muốn nối lại WiFi nhà thì quét và nhập lại ở mục này.');
  else popup(true,'Đã reset WiFi, đã ngắt kết nối','ESP32 đã quên WiFi nhà và rời mạng này, nên trang sẽ mất kết nối. Để điều khiển tiếp: nối máy vào WiFi CuaThongMinh (mật khẩu 12345678) rồi mở http://192.168.4.1');
  $('s').value='';$('p').value='';$('nets').textContent=''}
 catch(e){toast('Không gửi được lệnh reset. Kiểm tra kết nối');$('bReset').disabled=false}}
let wstop=false;
// Dung / thu lai viec tu dong ket noi WiFi nha (WiFi da luu van giu nguyen)
async function wifiTry(){waitSsid='';try{const d=await (await fetch(wstop?'/wifi/go':'/wifi/stop',{method:'POST'})).json();toast(d.ok?(wstop?'Đang thử kết nối lại...':'Đã dừng thử kết nối'):d.msg)}catch(e){toast('Không gửi được lệnh')}upd()}
async function nudge(d){try{const r=await (await fetch('/nudge',{method:'POST',body:new URLSearchParams({dir:d})})).json();toast(r.ok?'Đã nhích':r.msg)}catch(e){toast('Không gửi được')}}
async function setClosed(){try{await fetch('/setclosed',{method:'POST'});toast('Đã đặt vị trí hiện tại là ĐÓNG');upd()}catch(e){toast('Không gửi được')}}
upd();setInterval(upd,1500);
</script></body></html>)HTML";
