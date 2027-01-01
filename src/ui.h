// Weboberfläche des xtreme house iPlug S60: nur der gerätespezifische Teil. Design, Kopfzeile, Reiter, Sprache, Sicherung, Firmware und Neustart kommen aus xtreme-house-core (web_ui.h).
#pragma once
#include <Arduino.h>
#include <web_ui.h>   // gemeinsames Design aus xtreme-house-core

static const char XH_P_TITLE[] PROGMEM = "xtreme house iPlug S60";
static const char XH_P_HEADEXTRA[] PROGMEM = R"HTML(<link rel="icon" type="image/png" href="data:,">
)HTML";
static const char XH_P_LOGO[] PROGMEM = R"HTML(<img class="logo" alt="" src="data:image/png;base64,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">)HTML";
static const char XH_P_DEVJS[] PROGMEM = R"HTML(
var GW=[["Steckdose","Socket"],["Licht","Light"],["Heizlüfter","Fan heater"],["Elektrische Heizung","Electric heater"],["Ventilator","Fan"],["Pumpe","Pump"],["Lautsprecher","Speaker"],["Frei","Free"]];
function DEV_NAME(c){return "iPlug S60";}  // Name ohne eigenen Eintrag
var DEV_VIEWS=["relais","status","einst"];
var TXD={
de:{relais:"Steuerung",konfig:"Konfiguration",netz:"Netzwerk",aus:"Aus",an:"An",name:"Gerätename",gewerk:"Gewerk",mroom:"Raum",ortHint:"Name und Raum erscheinen in Home Assistant. Licht und Ventilator werden dort auch als solche angelegt.",
 raumKeiner:"– kein Raum –",raumEigen:"Eigener Raum…",raumEigenPh:"Raumname eingeben",
 wlan1:"WLAN 1",wlan2:"WLAN 2",ssid:"Netzwerk (SSID)",passwort:"Passwort",gespeichertPw:"gespeichert, leer lassen zum Behalten",leerPw:"Passwort",mqtt:"MQTT-Server",host:"Adresse",port:"Port",benutzer:"Benutzer",mqttPass:"Passwort",
 setupHinweis:"Kein WLAN verbunden. Das Gerät ist im offenen Setup-Netz „XHS60-Setup“ erreichbar (ohne Passwort).",
 version:"Version",ip:"IP-Adresse",wlanStatus:"WLAN",mqttStatus:"MQTT",verbunden:"Verbunden",getrennt:"Getrennt",betrieb:"Betriebszeit",speicher:"Freier Speicher",neustartGrund:"Letzter Neustart",signal:"Signal",setupNetz:"Setup-Netz",ja:"Ja",nein:"Nein",
 leistung:"Leistung",strom:"Stromstärke",heute:"Heute",woche:"Woche",monat:"Monat",jahr:"Jahr",gesamt:"Gesamt",spannung:"Spannung",schein:"Scheinleistung",blind:"Blindleistung",pf:"Leistungsfaktor",temperatur:"Chip-Temperatur",meldung:"Meldung",verbrauch:"Messung",messung:"Strommessung",alles:"Alles in Ordnung",kalib:"Kalibrierung",kalWerk:"ab Werk",kalFehlt:"fehlt",
 countdown:"Countdown",cdHint:"Schaltet nach Ablauf einmal um: aus, wenn eingeschaltet ist, sonst ein.",cdStart:"Starten",cdStop:"Abbrechen",cdEin:"Schaltet ein in",cdAus:"Schaltet aus in",minuten:"Minuten",
 taster:"Taster",tasterKnopf:"Taster drücken",tstHint:"Gedrückt halten wirkt wie der Taster am Gerät.",einzel:"Einzel",mehrfach:"Mehrfach",aktiv:"Gedrückt",inaktiv:"Nicht gedrückt",
 kopplung:"Schaltet",kGeraet:"im Gerät",kHa:"nur Home Assistant",kHintAn:"Der Taster schaltet direkt im Gerät, auch ohne WLAN.",kHintMehr:"Einzel schaltet im Gerät. Doppel, dreifach und lang gehen an Home Assistant.",kHintAus:"Der Taster meldet sich nur bei Home Assistant.",
 haltezeit:"Haltezeit (ms)",langdruck:"Langdruck auslösen",langNachZeit:"nach Haltezeit",langLoslassen:"beim Loslassen",
 geraet:"Verhalten und Schutz",pon:"Einschaltverhalten",letzter:"Letzter Zustand",ponHint:"Gilt nach einem Stromausfall. Bei Neustart oder Update bleibt das Relais unverändert.",maxp:"Überlast-Grenze (W)",schutzHint:"Liegt die Leistung 5 Sekunden darüber, schaltet das Gerät aus.",led:"LED",ledStoer:"nur Störungen",ledRelais:"zeigt Schaltzustand",
 bt:"Bluetooth-Proxy",btSchalter:"Bluetooth-Proxy",btHint:"Reicht Bluetooth-Geräte aus der Umgebung an Home Assistant weiter. Home Assistant findet den Proxy über die ESPHome-Integration. Beim Umschalten startet das Gerät neu, das Relais bleibt dabei unverändert.",btAn:"Ein, wartet auf Home Assistant",btHa:"Ein, mit Home Assistant verbunden",btFehler:"Startet nicht",btConn:"Verbundene Geräte",btAdv:"Empfangene Pakete",
 sicherheit:"Sicherheit",newpass:"Neues Passwort",pwHint:"Mindestens 8 Zeichen. Zum Entfernen den Knopf darunter nutzen.",setpw:"Passwort setzen",clearpw:"Passwort entfernen",pwset:"Passwort gespeichert",pwclr:"Passwort entfernt",pwKurz:"Mindestens 8 Zeichen",
 werk:"Werkseinstellungen",werkHint:"Löscht alle Einstellungen, auch WLAN und MQTT, und den Energiezähler. Die Kalibrierung ab Werk bleibt.",werkWarn:"Wirklich alle Einstellungen löschen? Das Gerät ist danach nur noch über sein Setup-Netz erreichbar.",
 offline:"Gerät nicht erreichbar"},
en:{relais:"Control",konfig:"Configuration",netz:"Network",aus:"Off",an:"On",name:"Device name",gewerk:"Type",mroom:"Room",ortHint:"Name and room are shown in Home Assistant. Light and fan are created there as such.",
 raumKeiner:"– no room –",raumEigen:"Custom room…",raumEigenPh:"Enter room name",
 wlan1:"Wi-Fi 1",wlan2:"Wi-Fi 2",ssid:"Network (SSID)",passwort:"Password",gespeichertPw:"saved, leave empty to keep",leerPw:"Password",mqtt:"MQTT server",host:"Address",port:"Port",benutzer:"User",mqttPass:"Password",
 setupHinweis:"No Wi-Fi connected. The device is reachable in the open setup network “XHS60-Setup” (no password).",
 version:"Version",ip:"IP address",wlanStatus:"Wi-Fi",mqttStatus:"MQTT",verbunden:"Connected",getrennt:"Disconnected",betrieb:"Uptime",speicher:"Free memory",neustartGrund:"Last restart",signal:"Signal",setupNetz:"Setup network",ja:"Yes",nein:"No",
 leistung:"Power",strom:"Current",heute:"Today",woche:"Week",monat:"Month",jahr:"Year",gesamt:"Total",spannung:"Voltage",schein:"Apparent power",blind:"Reactive power",pf:"Power factor",temperatur:"Chip temperature",meldung:"Message",verbrauch:"Measurement",messung:"Power metering",alles:"Everything is fine",kalib:"Calibration",kalWerk:"factory",kalFehlt:"missing",
 countdown:"Countdown",cdHint:"Switches over once when it ends: off if it is on, otherwise on.",cdStart:"Start",cdStop:"Cancel",cdEin:"Switches on in",cdAus:"Switches off in",minuten:"Minutes",
 taster:"Button",tasterKnopf:"Press button",tstHint:"Holding it works like the button on the device.",einzel:"Single",mehrfach:"Multi",aktiv:"Pressed",inaktiv:"Not pressed",
 kopplung:"Controls",kGeraet:"the device",kHa:"Home Assistant only",kHintAn:"The button switches directly in the device, even without Wi-Fi.",kHintMehr:"Single switches in the device. Double, triple and long go to Home Assistant.",kHintAus:"The button only reports to Home Assistant.",
 haltezeit:"Hold time (ms)",langdruck:"Long press triggers",langNachZeit:"after hold time",langLoslassen:"on release",
 geraet:"Behaviour and protection",pon:"Power-on behaviour",letzter:"Last state",ponHint:"Applies after a power failure. The relay keeps its state during a restart or update.",maxp:"Overload limit (W)",schutzHint:"If the power stays above it for 5 seconds, the device switches off.",led:"LED",ledStoer:"faults only",ledRelais:"shows switch state",
 bt:"Bluetooth proxy",btSchalter:"Bluetooth proxy",btHint:"Forwards nearby Bluetooth devices to Home Assistant, which finds the proxy through its ESPHome integration. Changing this restarts the device, the relay keeps its state.",btAn:"On, waiting for Home Assistant",btHa:"On, connected to Home Assistant",btFehler:"Does not start",btConn:"Connected devices",btAdv:"Received packets",
 sicherheit:"Security",newpass:"New password",pwHint:"At least 8 characters. Use the button below to remove it.",setpw:"Set password",clearpw:"Remove password",pwset:"Password saved",pwclr:"Password removed",pwKurz:"At least 8 characters",
 werk:"Factory reset",werkHint:"Deletes all settings, including Wi-Fi and MQTT, and the energy counter. The factory calibration is kept.",werkWarn:"Really delete all settings? Afterwards the device is only reachable through its setup network.",
 offline:"Device not reachable"}
};

document.querySelector("link[rel=icon]").href=document.querySelector(".logo").src;  // das Logo nur einmal im Speicher
var D=null, roomOwn=false, tstHeld=false;
function gn(list,g){var e=list[g];return e?(LANG==="en"?e[1]:e[0]):"?";}
function num(v,n){return Number(v||0).toFixed(n).replace(".",LANG==="en"?".":",");}
function kv(k,v){return '<div class="k">'+esc(t(k))+'</div><div class="v">'+v+'</div>';}
function devRender(v){if(v==="relais")renderRelais();else renderStatus();}
function poll(id,url,ms,draw){
  var load=function(){
    api("GET",url).then(function(s){if($(id))draw(s);}).catch(function(e){
      if(e&&e.message==="HTTP 503")return;  // Update-Prüfung läuft, gleich erneut
      var b=$(id);if(b)b.innerHTML='<div class="banner">'+esc(t("offline"))+'</div>';
    });
  };
  load();setTimer(load,ms);
}

// ---------- Steuerung
function energyKv(e){
  return [["d","heute"],["w","woche"],["m","monat"],["y","jahr"],["e","gesamt"]].map(function(k){return kv(k[1],num(e[k[0]],3)+" kWh");}).join("");
}
function clock(s){
  var h=Math.floor(s/3600),m=Math.floor(s%3600/60),x=s%60,p=function(n){return (n<10?"0":"")+n;};
  return (h?h+":":"")+p(m)+":"+p(x);
}
function renderRelais(){
  // Eingabefeld und Testknopf stehen außerhalb des Teils, der laufend neu gezeichnet wird
  $("view").innerHTML='<h1>'+t("relais")+'</h1><div id="rbody"></div>'+
    '<div class="section"><h2>'+t("countdown")+'</h2><div class="card"><div class="fields"><div><label for="cdMin">'+t("minuten")+'</label><input id="cdMin" type="number" min="1" max="1440" value="30"></div></div>'+
    '<div class="state" id="cdSt" style="margin-top:10px"></div><div class="btns" style="margin-top:12px"><button class="btn" id="cdGo" type="button">'+t("cdStart")+'</button><button class="btn sec" id="cdNo" type="button">'+t("cdStop")+'</button></div>'+
    '<div class="hint">'+esc(t("cdHint"))+'</div></div></div>'+
    '<div class="section"><h2>'+t("taster")+'</h2><div class="card"><div class="row"><div class="state" id="btnSt" style="flex:1"></div><button class="btn sec tst" type="button" style="padding:10px 16px">'+esc(t("tasterKnopf"))+'</button></div><div class="hint">'+esc(t("tstHint"))+'</div></div></div>'+
    '<div class="hint" id="foot" style="margin-top:16px;text-align:center"></div>';
  poll("rbody","/api/state",1500,function(s){
    var y=s.sys,m=s.m;
    $("rbody").innerHTML=(y.ap?'<div class="banner">'+esc(t("setupHinweis"))+'</div>':"")+(m.msg!=="ok"?'<div class="banner">'+esc(m.msg)+'</div>':"")+
      '<div class="card"><div class="row"><div style="flex:1;min-width:0"><h3>'+esc(s.n)+'</h3><div class="kind">'+esc(gn(GW,s.g))+'</div></div>'+
      '<button class="switch" role="switch" aria-checked="'+(s.on?"true":"false")+'" data-act="relay" data-v="'+(s.on?0:1)+'" aria-label="'+esc(s.n)+'"></button></div>'+
      '<div class="state" style="margin-top:10px">'+(s.on?t("an"):t("aus"))+'</div></div>'+
      '<div class="section"><h2>'+t("messung")+'</h2><div class="card kv">'+kv("leistung",m.ok?num(m.p,1)+" W":"–")+kv("strom",m.ok?num(m.a,2)+" A":"–")+kv("spannung",m.ok?num(m.v,1)+" V":"–")+energyKv(s.e)+'</div></div>';
    $("cdSt").textContent=s.cd?t(s.on?"cdAus":"cdEin")+" "+clock(s.cd):"";
    $("cdSt").hidden=!s.cd;
    $("cdNo").disabled=!s.cd;
    $("btnSt").textContent=s.btn.t?t(s.btn.on?"aktiv":"inaktiv"):t("aus");
    $("foot").textContent=y.ip+" · v"+y.v;
  });
}
function bad(){toast(t("fehler"));}
document.addEventListener("click",function(e){
  var el=e.target.closest('[data-act="relay"]');
  if(!el)return;
  el.disabled=true;api("POST","/api/relay?v="+el.dataset.v).catch(bad);
});
function tstSend(v){return api("POST","/api/input?v="+v).catch(function(){});}
document.addEventListener("pointerdown",function(e){
  if(e.target.closest&&e.target.closest(".tst")){tstHeld=true;tstSend(1);}
});
function tstRelease(){if(tstHeld){tstHeld=false;tstSend(0).then(function(){setTimeout(function(){tstSend("x");},100);});}}
document.addEventListener("pointerup",tstRelease);
document.addEventListener("pointercancel",tstRelease);

// ---------- Status
function btText(b){return b.run?t(b.ha?"btHa":"btAn"):b.on?t("btFehler"):t("aus");}
function renderStatus(){
  $("view").innerHTML='<h1>'+t("status")+'</h1><div id="sbody"><div class="empty">…</div></div>';
  poll("sbody","/api/state",3000,function(s){
    var y=s.sys,m=s.m,b=s.bt,up=y.up,h=Math.floor(up/3600),mi=Math.floor((up%3600)/60);
    var u=function(v,n,x){return m.ok&&v!==undefined?num(v,n)+x:"–";};
    $("sbody").innerHTML='<div class="card kv">'+
      kv("version",esc(y.v))+
      kv("wlanStatus",'<span class="dot'+(y.sta?' ok':'')+'"></span>'+esc(y.sta?y.ssid:t("getrennt")))+
      kv("ip",esc(y.ip))+kv("signal",y.sta?esc(y.rssi+" dBm"):"–")+
      kv("mqttStatus",'<span class="dot'+(y.mqtt?' ok':'')+'"></span>'+esc(t(y.mqtt?"verbunden":"getrennt")))+
      kv("setupNetz",t(y.ap?"ja":"nein"))+
      kv("betrieb",esc((h?h+"h ":"")+(mi?mi+"min ":"")+up%60+"s"))+
      kv("speicher",Math.round(y.heap/1024)+" KB")+kv("neustartGrund",esc(y.reset))+'</div>'+
      '<div class="section"><h2>'+t("verbrauch")+'</h2><div class="card kv">'+
      kv("meldung",'<span class="dot'+(m.msg==="ok"?' ok':'')+'"></span>'+esc(m.msg==="ok"?t("alles"):m.msg))+
      kv("spannung",u(m.v,1," V"))+kv("strom",u(m.a,2," A"))+kv("leistung",u(m.p,1," W"))+kv("schein",u(m.s,1," VA"))+kv("blind",u(m.q,1," var"))+kv("pf",u(m.pf,2,""))+
      energyKv(s.e)+kv("kalib",'<span class="dot'+(m.cal?' ok':'')+'"></span>'+esc(t(m.cal?"kalWerk":"kalFehlt")))+
      kv("temperatur",m.t===undefined?"–":num(m.t,1)+" °C")+'</div></div>'+
      '<div class="section"><h2>'+t("bt")+'</h2><div class="card kv">'+
      kv("status",(b.on?'<span class="dot'+(b.ha?' ok':'')+'"></span>':"")+esc(btText(b)))+
      (b.run?kv("btConn",b.conn+" / "+b.max)+kv("btAdv",b.adv):"")+'</div></div>';
  });
}

// ---------- Einstellungen: alles auf einer Seite, als Karten
function saveBtn(id){return '<div class="btns" style="margin-top:12px"><button class="btn" id="'+id+'" type="button">'+esc(t("speichern"))+'</button></div>';}
function devEinstCards(){
  return card(t("konfig"),'<div id="kbody"><div class="empty">…</div></div>'+saveBtn("saveK"),false)+
    card(t("geraet"),'<div id="gbody"><div class="empty">…</div></div>'+saveBtn("saveG"),false)+
    card(t("bt"),'<div id="bbody"><div class="empty">…</div></div>'+saveBtn("saveB"),false)+
    card(t("netz"),'<div id="nbody"><div class="empty">…</div></div>'+saveBtn("saveN"),false)+
    card(t("sicherheit"),'<div class="fields"><div class="wide"><label for="newPw">'+esc(t("newpass"))+'</label>'+
      '<input id="newPw" type="password" autocomplete="new-password" placeholder="'+esc(t("pwHint"))+'"></div></div>'+
      '<div class="btns" style="margin-top:12px"><button class="btn" id="pwSet" type="button">'+esc(t("setpw"))+'</button><button class="btn bad" id="pwClr" type="button">'+esc(t("clearpw"))+'</button></div>'+
      '<div class="hint" style="margin-top:18px">'+esc(t("werkHint"))+'</div><div class="btns" style="margin-top:8px"><button class="btn bad" id="werk" type="button">'+esc(t("werk"))+'</button></div>',false);
}
function devEinstAfter(){
  api("GET","/api/config").then(function(c){D=c;roomOwn=false;drawKonfig();drawGeraet();drawBt();drawNetz();}).catch(function(){
    ["kbody","gbody","bbody","nbody"].forEach(function(i){if($(i))$(i).innerHTML='<div class="banner">'+esc(t("offline"))+'</div>';});
  });
}
var ROOMS=["Wohnzimmer","Schlafzimmer","Küche","Esszimmer","Bad","Gäste-WC","Flur","Treppenhaus","Büro","Labor","Kinderzimmer","Keller","Garage","Hauswirtschaftsraum","Dachboden","Garten","Terrasse"];
function roomField(){
  var cur=D.groom,own=roomOwn||(cur&&ROOMS.indexOf(cur)<0);
  return '<div><label>'+t("mroom")+'</label><select data-room="1" data-k="groom"><option value="">'+esc(t("raumKeiner"))+'</option>'+
    ROOMS.map(function(r){return '<option'+(cur===r?' selected':'')+'>'+esc(r)+'</option>';}).join("")+
    '<option value="__own"'+(own?' selected':'')+'>'+esc(t("raumEigen"))+'</option></select>'+
    (own?'<input maxlength="24" placeholder="'+esc(t("raumEigenPh"))+'" value="'+esc(cur)+'" data-k="groom" style="margin-top:8px">':'')+'</div>';
}
function nmb(lbl,key,val,min,max){return '<div><label>'+t(lbl)+'</label><input type="number" min="'+min+'" max="'+max+'" value="'+val+'" data-n="1" data-k="'+key+'"></div>';}
function sel(lbl,key,val,opts){return '<div><label>'+t(lbl)+'</label><select data-n="1" data-k="'+key+'">'+opts.map(function(o){return '<option value="'+o[0]+'"'+(o[0]===val?' selected':'')+'>'+esc(o[1])+'</option>';}).join("")+'</select></div>';}
function seg(key,val,opts){return '<div class="seg" role="radiogroup">'+opts.map(function(o){return '<button type="button" data-k="'+key+'" data-val="'+o[0]+'" class="'+(val===o[0]?"on":"")+'">'+esc(o[1])+'</button>';}).join("")+'</div>';}
function drawKonfig(){
  var b=D.btn,h='<div class="card" style="margin-bottom:14px"><div class="fields"><div><label>'+t("name")+'</label><input maxlength="24" value="'+esc(D.name)+'" data-k="name"></div>'+roomField()+
    sel("gewerk","g",D.g,GW.map(function(g,k){return [k,gn(GW,k)];}))+'</div><div class="hint">'+esc(t("ortHint"))+'</div></div>';
  h+='<div class="section"><h2>'+t("taster")+'</h2><div class="card">'+seg("btn",b,[[0,t("aus")],[3,t("einzel")],[4,t("mehrfach")]]);
  if(b)h+='<label>'+t("kopplung")+'</label>'+seg("link",D.link?1:0,[[1,t("kGeraet")],[0,t("kHa")]])+'<div class="hint" style="margin:0 0 10px">'+esc(t(!D.link?"kHintAus":b===4?"kHintMehr":"kHintAn"))+'</div>';
  if(b===4)h+='<div class="fields">'+nmb("haltezeit","hold",D.hold,100,5000)+sel("langdruck","longRelease",D.longRelease?1:0,[[0,t("langNachZeit")],[1,t("langLoslassen")]])+'</div>';
  $("kbody").innerHTML=h+'</div></div>';
}
function drawGeraet(){
  $("gbody").innerHTML='<div class="fields">'+sel("pon","pon",D.pon,[[0,t("aus")],[1,t("an")],[2,t("letzter")]])+sel("led","led",D.led,[[0,t("ledStoer")],[1,t("ledRelais")]])+'</div><div class="hint" style="margin-bottom:12px">'+esc(t("ponHint"))+'</div>'+
    '<div class="fields">'+nmb("maxp","maxp",D.maxp,100,4000)+'</div><div class="hint">'+esc(t("schutzHint"))+'</div>';
}
function drawBt(){
  $("bbody").innerHTML='<label>'+t("btSchalter")+'</label>'+seg("bt",D.bt?1:0,[[0,t("aus")],[1,t("an")]])+'<div class="hint" style="margin-top:0">'+esc(t("btHint"))+'</div>';
}
document.addEventListener("click",function(e){
  var b=e.target.closest("button[data-k]");
  if(!b||!D)return;
  var v=+b.dataset.val,k=b.dataset.k;
  D[k]=k==="btn"?v:v===1;
  if(k==="bt")drawBt();else drawKonfig();
});
document.addEventListener("change",function(e){
  var el=e.target,k=el.dataset&&el.dataset.k,v=el.value;
  if(!k||!D||el.tagName==="BUTTON")return;
  if(el.dataset.room){
    roomOwn=v==="__own";D.groom=roomOwn?"":v;drawKonfig();return;
  }
  if(el.dataset.n){v=+v||0;if(el.min)v=Math.min(+el.max,Math.max(+el.min,v));}
  D[k]=k==="longRelease"?!!v:v;
});
function save(btn,body){
  $(btn).disabled=true;
  api("POST","/api/config",body).then(function(r){
    if(r.restart)restarting(t("neustart"));else{setBrand(D);toast(t("gespeichert"));}
  }).catch(bad).then(function(){$(btn).disabled=false;});
}
function drawNetz(){
  var n=D.net,pw=function(has){return esc(t(has?"gespeichertPw":"leerPw"));};
  var f=function(id,l,v,x){return '<div><label for="'+id+'">'+t(l)+'</label><input id="'+id+'" value="'+esc(v)+'" autocomplete="off" autocapitalize="off"'+(x||"")+'></div>';};
  var p=function(id,l,has){return '<div><label for="'+id+'">'+t(l)+'</label><input id="'+id+'" type="password" placeholder="'+pw(has)+'" autocomplete="new-password"></div>';};
  var s=function(l,c){return '<div class="section"><h2>'+t(l)+'</h2><div class="card"><div class="fields">'+c+'</div></div></div>';};
  $("nbody").innerHTML=s("wlan1",f("ssid1","ssid",n.ssid1)+p("pass1","passwort",n.hasPass1)+wlanSuche("ssid1","pass1"))+s("wlan2",f("ssid2","ssid",n.ssid2)+p("pass2","passwort",n.hasPass2)+wlanSuche("ssid2","pass2"))+
    s("mqtt",f("host","host",n.host)+f("port","port",n.port,' type="number" min="1" max="65535"')+f("user","benutzer",n.user)+p("mpass","mqttPass",n.hasMqttPass));
}
function saveNetz(){
  $("saveN").disabled=true;
  api("POST","/api/network",{ssid1:$("ssid1").value,pass1:$("pass1").value,ssid2:$("ssid2").value,pass2:$("pass2").value,
    host:$("host").value,port:+$("port").value||1883,user:$("user").value,mqttPass:$("mpass").value})
    .then(function(){restarting(t("neustart"));}).catch(function(){bad();$("saveN").disabled=false;});
}
function setPw(pw,msg){
  api("POST","/api/password",{pw:pw}).then(function(){$("newPw").value="";toast(t(msg));}).catch(bad);
}
document.addEventListener("click",function(e){
  var id=e.target.id;
  if(id==="saveK")save("saveK",{name:D.name,groom:D.groom,g:D.g,btn:D.btn,link:D.link,hold:D.hold,longRelease:D.longRelease});
  else if(id==="saveG")save("saveG",{pon:D.pon,led:D.led,maxp:D.maxp});
  else if(id==="saveB")save("saveB",{bt:D.bt});
  else if(id==="saveN")saveNetz();
  else if(id==="pwSet"){if($("newPw").value.length<8)toast(t("pwKurz"));else setPw($("newPw").value,"pwset");}
  else if(id==="pwClr")setPw("","pwclr");
  else if(id==="cdGo"){var m=Math.min(1440,Math.max(1,Math.round(+$("cdMin").value||0)));api("POST","/api/countdown?s="+m*60).catch(bad);}
  else if(id==="cdNo")api("POST","/api/countdown?s=0").catch(bad);
  else if(id==="werk"){if(window.confirm(t("werkWarn")))api("POST","/api/factory?ok=ja").then(function(){restarting(t("neustart"));}).catch(bad);}
});
)HTML";

static const XhUiPart UI_PARTS[] = XH_UI_PARTS_INIT(XH_P_TITLE, XH_P_HEADEXTRA, XH_P_LOGO, XH_P_DEVJS);
static const size_t UI_PARTS_N = sizeof(UI_PARTS) / sizeof(UI_PARTS[0]);
