"use strict";
const $ = id => document.getElementById(id);
const canvas = $("canvas");
const tools = {
  select: ["V", "M4 3L20 11L12 13L8 21Z", "Select or drag an object. Space + drag pans."],
  pan: ["H", "M12 2V22M2 12H22M9 5L12 2L15 5M9 19L12 22L15 19M5 9L2 12L5 15M19 9L22 12L19 15", "Drag to pan. Scroll to zoom."],
  rectangle: ["R","M3 5H21V19H3Z","Drag to draw a rectangle."],
  ellipse: ["O","M21 12A9 9 0 1 0 3 12A9 9 0 1 0 21 12","Drag to draw an ellipse. Hold Shift for a circle."],
  line: ["L","M4 20L20 4M3 19L5 21M19 3L21 5","Drag between two points."],
  polygon: ["P","M12 2L22 10L18 21H6L2 10Z","Click vertices. Click the first point or press Enter to finish. Esc cancels."],
  turret: ["U","M5 12L9 8H15L19 12V18L15 22H9L5 18ZM12 15V2M9 3H15","Drag from the turret base to aim and set the sector length."],
  shutter: ["B","M3 6H21V18H3ZM6 12L10 8M6 16L14 8M10 16L18 8M14 16L18 12","Drag across a lane to place a retractable blast shutter."],
  vent: ["G","M4 18H20V21H4ZM7 14C12 9 3 9 8 4M12 14C17 9 8 9 13 3M17 14C22 9 13 9 18 4","Drag from the vent to set the vapor radius."],
  text: ["T","M4 7V4H20V7M12 4V20M8 20H16","Click to place text."],
  comment: ["C","M3 4H21V17H10L4 21V17H3ZM8 9H16M8 12H13","Click the map to pin a note, or click an object to attach it."]
};
const colors = ["#205f8c","#167462","#874eae","#bd5426","#a97f18","#37454e"];
const uid = () => crypto.randomUUID();
const olympus = {src:"data:image/svg+xml;charset=utf-8,"+encodeURIComponent(olympusSVG), x:-400,y:-400,w:700,h:1000};
const fresh = () => ({version:1,title:"Untitled",background:"none",image:null,objects:[],comments:[]});
const currentOlympus=()=>({...fresh(),title:"Olympus",background:"station",objects:station.drawing()});
function rock(name,p){
  return {id:uid(),kind:"rock",type:"polygon",name,p,color:"#bd5426",size:10};
}
function railYard(){
  // Follow the hillside across the push. Local u is along the rails, v uphill.
  const x=93.5,z=5;
  const point=(u,v)=>[x+.92*u-.39*v,z+.39*u+.92*v].map(n=>Math.round(n*100)/100);
  const parts=[];
  function add(kind,name,type,p,color="#37454e"){
    parts.push({id:uid(),site:"02",kind,name,type,p,color,size:10});
  }
  function block(kind,name,u,v,w,h,color){
    add(kind,name,"polygon",[[0,0],[w,0],[w,h],[0,h]].map(([a,b])=>point(u+a,v+b)),color);
  }
  block("deck","Freight trestle",-72,-20,144,40);
  block("deck","Maintenance walk",-65,-27,100,7,"#167462");
  for(const [v,name] of [[-13,"Arrival track"],[12,"Tank siding"]]){
    add("rail",name,"line",[point(-74,v),point(78,v)]);
  }
  for(const u of [-59,-43,-20,15,31,51]){
    block("wagon","Open freight wagon",u,-16,14,6);
  }
  for(const u of [-45,-29,22,38]){
    block("wagon","Insulated tank car",u,9,14,6,"#205f8c");
  }
  block("plant","Switch house",-68,-6,15,12,"#205f8c");
  block("plant","Incline loading shed",3,17,17,10,"#205f8c");
  block("supply","Pallets",-37,-5,8,4,"#167462");
  block("supply","Pallets",29,1,9,4,"#167462");
  add("zone","Rail Yard","ellipse",[[x-12,z-12],[x+12,z+12]],"#874eae");
  return parts;
}
function accessClimb(){
  // Proposed stair elevations, distinct from the ungraded mountain surface.
  const turns=[[85,23,719],[24,22,750],[180,72,830],[32,94,900],[112,91+station.portalShift,940]];
  const parts=[];
  for(let i=1;i<turns.length;i++){
    const [x,z,y]=turns[i-1],[a,b,h]=turns[i];
    parts.push({id:uid(),site:"02/03",type:"line",kind:"steps",size:10,color:"#37454e",
      name:"Access stairs · "+y+"–"+h+" m",p:[[x,z],[a,b]]});
  }
  for(const [x,z,y] of turns.slice(1,-1)){
    parts.push({id:uid(),site:"02/03",type:"rectangle",kind:"landing",size:10,color:"#167462",
      name:"Landing · "+y+" m",floor:y,p:[[x-9,z-7],[x+9,z+7]]});
  }
  return parts;
}
function freightElevator(){
  const parts=[];
  function part(kind,name,p,color="#37454e",type="rectangle"){
    const o={id:uid(),site:"03",kind,name,type,p,color,size:10};
    parts.push(o);return o;
  }
  const box=(kind,name,x,z,w,d,color)=>part(kind,name,[[x,z],[x+w,z+d]],color);
  // A horizontal adit beneath the summit. Only the portal opens to daylight.
  part("mass","Mountain cutaway",[[22,114],[44,99],[74,105],[92,100],[132,100],[159,93],[182,104],[201,100],[207,172],[192,231],[130,240],[48,232],[27,185]],"#bd5426","polygon");
  part("floor","Excavated freight hall",[[96,100],[96,125],[66,125],[66,178],[85,178],[85,212],[139,212],[139,183],[158,183],[158,129],[128,129],[128,100]],"#37454e","polygon");
  box("deck","Breach apron",91,76,42,24);
  box("deck","Earth staging spur",119,59,20,17);
  part("floor","Resistance ready room",[[139,204],[145,204],[145,199],[165,199],[165,217],[145,217],[145,212],[139,212]],"#37454e","polygon");
  for(const x of [78,137]){
    box("plant","Blast baffle",x,81,9,10);
    box("supply","Door override",x<100?89:130,94,5,5,"#167462");
  }
  box("gate","West leaf",96,100,16,5,"#bd5426").side=-1;
  box("gate","East leaf",112,100,16,5,"#bd5426").side=1;
  box("plant","West pump bank",80,134,12,24,"#205f8c");
  box("plant","East pump bank",131,143,12,18,"#205f8c");
  box("supply","Transfer crates",119,134,6,7,"#167462");
  box("supply","Transfer crates",98,151,7,6,"#167462");
  for(const x of [99,118])box("plant","Portal pier",x,119,7,6);
  part("rail","Tank shuttle track",[[70,169],[153,169]],"#37454e","line");
  box("shuttle","Tank shuttle",100,164,24,10,"#a97f18");
  box("plant","Lift drive",86,184,8,21,"#205f8c");
  box("plant","Lift drive",130,184,8,17,"#205f8c");
  box("deck","Elevator platform",96,180,32,30);
  part("zone","Lower lift",[[100,183],[124,207]],"#874eae","ellipse").floor=940;
  // Coordinates before the portal offset. Both decks share the same shaft.
  function upper(kind,name,p,color="#37454e",type="rectangle"){
    const o=part(kind,name,p,color,type);
    o.site="03B";return o;
  }
  upper("floor","Headworks",[[52,137],[97,137],[97,155],[132,155],[132,141],[169,141],[169,218],[143,218],[143,238],[75,238],[75,213],[52,213]],"#37454e","polygon");
  upper("deck","Upper landing",[[96,180],[128,210]]);
  upper("plant","Winch room",[[65,156],[86,176]],"#205f8c");
  upper("plant","Heat exchangers",[[141,157],[157,184]],"#205f8c");
  upper("plant","Brake motor",[[89,193],[95,207]],"#205f8c");
  upper("plant","Brake motor",[[129,185],[135,201]],"#205f8c");
  upper("deck","Rear staging bay",[[75,238],[102,256]]);
  upper("supply","Transfer pallets",[[114,165],[127,172]],"#167462");
  upper("supply","Empty racks",[[82,219],[95,228]],"#167462");
  upper("supply","Empty racks",[[129,209],[139,218]],"#167462");
  upper("zone","Upper lift",[[100,183],[124,207]],"#874eae","ellipse").floor=1100;
  for(const [key,name,color,lower,top] of liftRoutes){
    for(const [site,path] of [["03",lower],["03B",top]]){
      const o=part("passage",name,path,color,"passage");
      o.site=site;o.route=key;
    }
  }
  for(const o of parts)o.p=o.p.map(([x,z])=>[x,z+station.portalShift]);
  return parts;
}
// Last vertex is the vertical link on both plans. The first is the walk-in opening.
const liftRoutes=[
  ["A","Counterweight cage","#205f8c",[[89,176],[77,186],[64,186],[64,201]],[[81,189],[71,189],[71,201],[64,201]]],
  ["B","Pipe chase","#167462",[[73,144],[58,144],[58,133],[44,133],[44,155]],[[70,148],[60,148],[60,155],[44,155]]],
  ["C","Empty tank return","#bd5426",[[153,169],[174,169],[174,189],[160,189]],[[148,207],[148,195],[160,195],[160,189]]],
  ["D","Fan shaft","#874eae",[[122,114],[143,114],[143,124],[165,124]],[[151,148],[151,134],[165,134],[165,124]]],
  ["E","Cable crawl","#a97f18",[[122,209],[122,220],[106,220],[106,230]],[[128,228],[128,234],[106,234],[106,230]]]
];
function canyonBridge(){
  const parts=[];
  function add(kind,name,p,color="#37454e",type="polygon"){
    parts.push({id:uid(),site:"sky",kind,name,p,type,color,size:10});
  }
  function rect(kind,name,x,z,w,d,color){
    add(kind,name,[[x,z],[x+w,z+d]],color,"rectangle");
  }
  // Continue straight through the uphill wall on the shaft centreline.
  const x=112,z=238+station.portalShift;
  rect("plant","Enclosed transfer gallery",x-10,z,20,30,"#205f8c");
  add("deck","Open apron · 1120 m",[[x-10,z+30],[x+10,z+30],[x+25,z+40],[x+25,z+58],[x-25,z+58],[x-25,z+40]]);
  const start=z+58;
  rect("span","Canyon bridge · 1120–1150 m",x-20,start,40,210);
  rect("deck","Upper terrace · 1150 m",x-34,start+210,68,32);
  // Maintenance walks rejoin the deck at different points.
  for(const [sign,from,to,name] of [[-1,16,118,"Pipe walk"],[1,89,194,"Service walk"]]){
    const edge=x+20*sign,outer=x+36*sign,inner=x+29*sign;
    add("span",name,[[edge,start+from],[outer,start+from+14],[outer,start+to-14],[edge,start+to],
      [edge,start+to-10],[inner,start+to-18],[inner,start+from+18],[edge,start+from+10]],"#167462");
  }
  for(const offset of [33,78,155,198]){
    for(const side of [-20,15])rect("plant","Truss footing",x+side,start+offset,5,8);
  }
  for(const [dx,d] of [[-12,18],[3,57],[-10,106],[4,144],[-11,177]]){
    rect("plant","Stopped tank hauler",x+dx,start+d,7,16,"#205f8c");
  }
  rect("supply","Coupling shelter",x-19,start+66,8,7,"#167462");
  rect("supply","Coupling shelter",x+11,start+123,8,7,"#167462");
  rect("plant","Upper windbreak",x+17,start+218,12,5,"#205f8c");
  return parts;
}
function summit(){
  const parts=[];
  let site="04";
  function area(name,x,z,w,d,kind="plant",type="rectangle"){
    const color={span:"#37454e",deck:"#37454e",plant:"#205f8c",supply:"#167462",lift:"#bd5426",zone:"#874eae"}[kind];
    const o={id:uid(),site,name,type,kind,color,size:10,p:[[x-w/2,z-d/2],[x+w/2,z+d/2]]};
    parts.push(o);return o;
  }
  // The bridge lands on an open apron. Keep the middle clear for walkers.
  area("Receiving apron",133,640,118,114,"deck");
  area("Loading bay",234,644,120,96,"span");
  area("Freight berth",323,644,86,86,"deck","ellipse").caption=true;
  area("Docking collar",323,644,36,36,"lift","ellipse");
  area("Transfer arm",289,644,32,8,"lift");
  area("Loading shed",160,618,48,24).caption=true;
  area("Service lane",228,586,104,8,"span");
  for(const x of [180,276])area("Service stairs",x,593,8,8,"span");
  area("Inspection pit",181,649,8,28,"supply").kind="pit";
  area("Cargo tug",224,613,12,22);
  area("Collar racks",206,674,25,10,"supply");
  for(const x of [211,259])for(const z of [630,661])area("Gantry leg",x,z,7,8);
  area("Loading Station",235,644,34,34,"zone","ellipse").floor=1155;
  site="04/05";
  area("Transfer ramp",196,695,22,10,"span");
  area("Tank farm",114,741,186,88,"deck");
  for(const x of [54,174]){
    for(const z of [722,763])area(x===54?"Oxygen":"Methane",x,z,34,34,"supply","ellipse").caption=true;
    area("Feed line",x,823,5,86,"lift");
  }
  area("Valve house",103,742,30,18).caption=true;
  area("Hauler",140,767,10,27);
  area("Pipe rack",85,777,20,8,"supply");
  area("Command bridge",114,811,24,52,"span").caption=true;
  area("Pipe access",77,811,7,52,"span");
  area("Bridge baffle",106,799,8,5);
  area("Bridge baffle",122,825,8,5);
  site="05";
  area("Cold Plant",114,868,202,134,"deck");
  for(const x of [54,174]){
    area("Compressors",x,845,46,28).caption=true;
    area("Condenser",x,903,36,43,"supply").caption=true;
  }
  // Twin side entries plus a 32 m front opening into the command hall.
  area("Command hall",114,875,72,92,"deck");
  for(const x of [88,140]){
    area("Blast wall",x,835,20,12);
    area("Operations bay",x,891,14,18);
  }
  area("Flight Dispatch",114,910,64,20).caption=true;
  area("Control core",114,891,16,8,"lift").caption=true;
  area("Command Center",114,865,36,36,"zone","ellipse").floor=1175;
  area("Crew access",114,951,72,32,"deck");
  area("Backup power",90,951,18,20,"supply");
  for(const o of parts)if(o.site==="05")o.p=o.p.map(([x,z])=>[x,z+36]);
  return parts;
}
function spawnCode({site,team}){
  const number={"01":1,"02":2,"03":3,"03B":4,"04":5,"05":6}[site];
  return (team==="Earth"?"E":"M")+(number??"");
}
function spawnAreas(){
  // Coordinates are centres. Spawn pads are editable, 16 x 10 metres.
  const pads=[
    ["01","Earth",-52,-145,"West shoulder"],
    ["01","Resistance",30,-92,"Rear ridge"],
    ["02","Earth",84,-58,"Lower approach"],
    ["02","Resistance",92,60,"Switchback shelf"],
    ["03","Earth",129,66+station.portalShift,"Breach staging"],
    ["03","Resistance",155,208+station.portalShift,"Ready room"],
    ["03B","Earth",87,146+station.portalShift,"Winch bay"],
    ["03B","Resistance",87,247+station.portalShift,"Rear staging bay"],
    ["04","Earth",127,330,"Bridge apron"],
    ["04","Resistance",142,715,"Methane approach"],
    ["05","Earth",85,712,"Oxygen approach"],
    ["05","Resistance",132,987,"Crew access"]
  ];
  return pads.map(([site,team,x,z,name])=>({
    id:uid(),site,team,kind:"spawn",type:"rectangle",size:10,
    name:spawnCode({site,team})+" · "+team+" spawn · "+name,p:[[x-8,z-5],[x+8,z+5]],color:team==="Earth"?"#205f8c":"#bd5426"
  }));
}
const assaultOlympus=()=>({...fresh(),southUp:true,expanded:"summit",title:"Olympus Assault",background:"station",objects:[
  rock("West shoulder",[[-29,-161],[-25,-166],[-21,-160],[-22,-151],[-26,-144],[-29,-146]]),
  rock("Approach ridge",[[0,-171],[8,-169],[16,-164],[15,-159],[7,-158],[-3,-161],[-6,-166]]),
  rock("Split spur",[[14,-148],[18,-154],[24,-151],[28,-142],[24,-134],[18,-136]]),
  rock("Upper shelf",[[-26,-118],[-19,-125],[-12,-123],[-7,-117],[5,-113],[3,-107],[-12,-108],[-24,-112]]),
  rock("Saddle",[[35,-120],[32,-129],[39,-135],[45,-132],[51,-120],[49,-111],[43,-113]]),
  rock("East outcrop",[[53,-155],[65,-163],[74,-161],[71,-155],[60,-149],[52,-150]]),
  rock("Highland rim",[[92,-140],[96,-152],[104,-154],[110,-145],[102,-130],[101,-121],[95,-124]]),
  {id:uid(),site:"01",kind:"zone",name:"Foothills",type:"ellipse",p:[[-12,-152],[12,-128]],color:"#874eae",size:10},
  ...railYard(),...accessClimb(),...freightElevator(),...canyonBridge(),...summit(),...spawnAreas(),...environment.olympus()
]});
let doc=assaultOlympus(),level="";
let tool="select", color=colors[0], selected=null, drag=null, poly=[], hover=null, space=false;
let view={x:0,y:0,k:1}, dirty=false;
const past=[], future=[];
const object = id => doc.objects.find(o=>o.id===id);
const expanded = () => doc.southUp===true && (["extended","canyon","summit"].includes(doc.expanded)?doc.expanded:doc.expanded===true);
const hasBridge = () => ["canyon","summit"].includes(expanded());
const stationMap = () => hasBridge()?station[expanded()]:expanded()==="extended"?station.extended:expanded()?station.assault:doc.southUp===true?station.uphill:station.base;
const bg = () => doc.background==="station"?stationMap():doc.background==="olympus"?olympus:doc.background==="image"?doc.image:null;
const round = n => Math.round(n*100)/100;
const scaleXZ = () => doc.southUp===true ? -view.k : view.k;
const screen = ([x,y]) => [view.x+x*scaleXZ(), view.y+y*scaleXZ()];
const world = ([x,y]) => [(x-view.x)/scaleXZ(),(y-view.y)/scaleXZ()];
const local = e => {
  const rect=canvas.getBoundingClientRect();
  return [e.clientX-rect.left,e.clientY-rect.top];
};
const snap = p => p.map(v=>$("snap").checked ? Math.round(v / +$("step").value)*+$("step").value : round(v));
const dist = (a,b) => Math.hypot(a[0]-b[0],a[1]-b[1]);
const clone = data => structuredClone(data);
function bounds(p) {
  const x=p.map(q=>q[0]), y=p.map(q=>q[1]);
  const a=Math.min(...x), b=Math.min(...y);
  return [a,b,Math.max(...x)-a,Math.max(...y)-b];
}
// Attached comments use fractions of the object's box. Zero-width axes use offsets.
function noteLocation(n) {
  const o=object(n.owner);
  if(!o) return n.p;
  const [x,y,w,h]=bounds(o.p);
  return [x+n.p[0]*(w||1),y+n.p[1]*(h||1)];
}
function createNote(p,owner,message) {
  const o=object(owner);
  if(o){
    const [x,y,w,h]=bounds(o.p);
    p=[(p[0]-x)/(w||1),(p[1]-y)/(h||1)];
  }
  return {id:uid(),p,owner,message,site:liftLayer()};
}
function liftLayer(){return level.startsWith("03")?level:undefined}
function record(before) {
  // Keep the shaft end aligned when a designer edits either passage.
  for(const o of doc.objects){
    if(o.type!=="passage")continue;
    const old=before.objects.find(b=>b.id===o.id);
    if(!old||!dist(old.p.at(-1),o.p.at(-1)))continue;
    const mate=doc.objects.find(b=>b.type==="passage"&&b.site!==o.site&&b.route===o.route);
    if(mate)mate.p[mate.p.length-1]=[...o.p.at(-1)];
  }
  past.push(before);
  if(past.length>80) past.shift();
  future.length=0;
  changed();
}
function changed(){
  clearBattle();
  dirty=true;
  $("status").textContent="Unsaved changes";
  refresh();
}
function edit(fn){const before=clone(doc);fn();record(before)}
function undo(from,to) {
  if(!from.length||drag)return;
  to.push(doc);doc=from.pop();selected=null;poly=[];changed();
}
function focusOn(p) {
  view.x=canvas.clientWidth/2-p[0]*scaleXZ();
  view.y=canvas.clientHeight/2-p[1]*scaleXZ();
}
function fit() {
  level="";
  if(object(selected)?.site==="03B")selected=null;
  const img=bg(), points=doc.objects.flatMap(o=>o.p).concat(doc.comments.map(noteLocation));
  if(img)points.push([img.x,img.y],[img.x+img.w,img.y+img.h]);
  const [x,y,w,h]=points.length?bounds(points):[-250,-200,500,400];
  view.k=Math.max(.001,Math.min(6,(canvas.clientWidth-140)/Math.max(w,1),(canvas.clientHeight-62)/Math.max(h,1)));
  focusOn([x+w/2,y+h/2]);refresh();
}
function zoom(factor,p=[canvas.clientWidth/2,canvas.clientHeight/2]){
  const [x,y]=world(p);
  view.k=Math.max(.001,Math.min(80,view.k*factor));
  view.x=p[0]-x*scaleXZ();view.y=p[1]-y*scaleXZ();paint();
}
function svg(parent,tag,attrs,text){
  const el=document.createElementNS("http://www.w3.org/2000/svg",tag);
  for(const [k,v] of Object.entries(attrs))el.setAttribute(k,v);
  if(text!==undefined)el.textContent=text;
  parent.append(el);return el;
}
let battle=null,battleTimer=null;
function pauseBattle(){
  clearInterval(battleTimer);battleTimer=null;
  $("runBattle").textContent=battle?.tick?"Resume":"Start";
  $("stepBattle").disabled=false;
}
function clearBattle(){
  battle=null;
  pauseBattle();
}
function advanceBattle(){
  if(!battle)return;
  encounter.step(battle,{Earth:$("earthFire").checked,Resistance:$("marsFire").checked});
  paint();
}
$("runBattle").onclick=()=>{
  if(battleTimer!==null){pauseBattle();return}
  $("runBattle").textContent="Pause";
  $("stepBattle").disabled=true;
  battleTimer=setInterval(advanceBattle,850);
  advanceBattle();
};
$("stepBattle").onclick=advanceBattle;
$("resetBattle").onclick=()=>{clearBattle();paint()};
function gunshipIcon(g){
  svg(g,"path",{d:"M15 0L8 -4L4 -4L0 -14H-6L-4 -5L-10 -3L-13 -7H-16L-14 0L-16 7H-13L-10 3L-4 5L-6 14H0L4 4L8 4Z",
    fill:"#205f8c",stroke:"white","stroke-width":1.4,"stroke-linejoin":"round"});
  svg(g,"path",{d:"M4 -2L11 0L4 2Z",fill:"#ace4ff"});
}
function paintBattle(){
  const layer=$("combat");layer.replaceChildren();
  $("battle").hidden=!battle;
  if(!battle)return;
  const {battery,health,status}=encounter.summary(battle);
  $("volley").textContent="Volley "+battle.tick;
  $("shipHP").textContent="Gunship · "+health+"%";
  $("gunsUp").textContent="Turrets · "+battery;
  $("battleStatus").textContent=battery&&health?Math.round(encounter.priority*100)+"% machine priority. Diamonds are squads. Toggle either team to add supporting fire.":status;
  if(!health&&!battery)pauseBattle();
  if(!battle.tick)return;
  for(const {from,to} of battle.shots){
    const [x1,y1]=screen(from.p),[x2,y2]=screen(to.p);
    const ray=svg(layer,"line",{x1,y1,x2,y2,stroke:from.team==="Earth"?"#126cac":"#bd5426",
      "stroke-width":from.squad?2.5:1.35,"stroke-dasharray":from.squad?"5 3":"none"});
    if(battleTimer!==null)svg(ray,"animate",{attributeName:"opacity",values:"1;.75;.12",dur:".7s",fill:"freeze",begin:canvas.getCurrentTime()+"s"});
  }
  for(const u of battle.units){
    if(u.squad&&!u.hp)continue;
    const [x,y]=screen(u.p),color=u.team==="Earth"?"#205f8c":"#bd5426";
    const g=svg(layer,"g",{transform:"translate("+x+" "+y+")"});
    if(!u.hp){
      svg(g,"path",{d:"M-4 -4L4 4M-4 4L4 -4",stroke:"#697782","stroke-width":2.5});
      continue;
    }
    const shot=battle.shots.find(s=>s.from===u);
    const [tx,ty]=shot?screen(shot.to.p):[x,y-1];
    const facing=svg(g,"g",{transform:"rotate("+Math.atan2(ty-y,tx-x)*180/Math.PI+")"});
    if(u.squad)svg(g,"path",{d:"M0 -8L8 0L0 8L-8 0Z",fill:color,stroke:"white","stroke-width":1.5});
    else if(u.type==="gunship")gunshipIcon(facing);
    else{
      svg(facing,"circle",{r:6,fill:color,stroke:"white","stroke-width":1.5});
      svg(facing,"path",{d:"M0 0H11",stroke:color,"stroke-width":4});
    }
    const bar=u.type==="gunship"?36:18,top=u.type==="gunship"?-22:-13;
    svg(g,"rect",{x:-bar/2,y:top,width:bar,height:3,fill:"#c1cbd1"});
    svg(g,"rect",{x:-bar/2,y:top,width:bar*u.hp/u.max,height:3,fill:color});
  }
}
function drawDevice(o,[[x,y],[a,b]]){
  const on=environment.active(o),length=Math.hypot(a-x,b-y),angle=Math.atan2(b-y,a-x)*180/Math.PI;
  const g=svg($("art"),"g",{"data-shape":o.id,transform:`translate(${x} ${y}) rotate(${angle})`});
  svg(g,"title",{},o.name);
  if(o.type==="gunship"){
    svg(g,"path",{d:"M0 0H"+length,stroke:o.color,"stroke-dasharray":"5 4","stroke-width":1.5});
    svg(g,"circle",{cx:length,r:4,fill:"white",stroke:o.color});
    gunshipIcon(g);
    return;
  }
  if(o.type==="shutter"){
    const d="M0 0H"+length;
    svg(g,"path",{d,stroke:"white","stroke-width":8});
    svg(g,"path",{d,stroke:o.color,"stroke-width":on?7:3,"stroke-dasharray":on?"none":"4 3"});
    for(const cx of [0,length])svg(g,"circle",{cx,r:4,fill:o.color,stroke:"white"});
    return;
  }
  if(o.type==="vent"){
    if(on||selected===o.id)svg(g,"circle",{r:length,stroke:o.color,"stroke-dasharray":"4 3",fill:o.color,
      "fill-opacity":on?.24:.04,"pointer-events":"stroke"});
    svg(g,"circle",{r:8,fill:on?o.color:"white",stroke:o.color,"stroke-width":2});
    svg(g,"path",{d:"M-4 -3H4M-4 0H4M-4 3H4",stroke:on?"white":o.color,"stroke-width":1.6});
    return;
  }
  const r=Math.max(5,view.k*2.5);
  svg(g,"circle",{r,fill:on?o.color:"#86929a",stroke:"white","stroke-width":1.5});
  svg(g,"path",{d:on?"M0 0H"+r*1.8:"M-3 -3L3 3M-3 3L3 -3",stroke:on?o.color:"white","stroke-width":r*.48,"stroke-linecap":"round"});
  if(on)svg(g,"circle",{r:r*.32,fill:"white"});
}
function draw(o,preview=false){
  const p=o.p.map(screen),[x,y,width,height]=bounds(p);
  const style={stroke:o.color,"stroke-width":2,fill:o.color,"fill-opacity":.18,"data-shape":o.id,"stroke-linejoin":"round"};
  if(o.site){
    style["stroke-width"]=selected===o.id?2.5:1.15;
    style["fill-opacity"]=o.kind==="zone"?.09:o.kind==="deck"?.14:.35;
    if(o.kind==="zone")style["stroke-dasharray"]="4 3";
  }
  if(preview)style["stroke-dasharray"]="5 4";
  if(o.kind==="mass")Object.assign(style,{fill:"#dcc7b6","fill-opacity":.92,stroke:"#926b50"});
  if(o.kind==="span")Object.assign(style,{fill:o.color==="#167462"?"#dbede9":"#f1f4f6","fill-opacity":1,"stroke-width":1.8});
  if(o.kind==="vista")Object.assign(style,{"stroke-dasharray":"5 5","fill-opacity":.06});
  if(o.kind==="floor")Object.assign(style,{fill:"#f7f9fa","fill-opacity":1,"stroke-width":3});
  if(["gate","shuttle"].includes(o.kind))style["fill-opacity"]=.78;
  if(o.kind==="spawn"){
    const locked=o.site==="03B"&&o.team==="Earth"&&!$("topHeld").checked;
    style["fill-opacity"]=locked?.22:.92;
    style["stroke-width"]=1.8;
    if(locked)style["stroke-dasharray"]="4 2";
    if($("names").checked){
      const cx=x+width/2,cy=y+height/2;
      if(width<22||height<14)svg($("labels"),"rect",{x:cx-11,y:cy-7,width:22,height:14,rx:2,fill:locked?"white":o.color,stroke:o.color});
      svg($("labels"),"text",{x:cx,y:cy,"text-anchor":"middle","dominant-baseline":"central",
        fill:locked?o.color:"white","font-size":11,"font-weight":700},spawnCode(o));
    }
  }
  if(environment.isDevice(o))drawDevice(o,p);
  if(o.kind==="rock")Object.assign(style,{"fill-opacity":.29,"stroke-width":1.4});
  if(o.type==="rectangle")svg($("art"),"rect",{...style,x,y,width,height});
  if(o.type==="ellipse")svg($("art"),"ellipse",{...style,cx:x+width/2,cy:y+height/2,rx:width/2,ry:height/2});
  if(o.type==="text")svg($("art"),"text",{"data-shape":o.id,x,y,fill:o.color,"font-size":o.size*view.k,"font-weight":600,"dominant-baseline":"hanging"},o.name);
  if(o.type==="passage"){
    const k=view.k,attrs={points:p.join(" "),fill:"none","stroke-linejoin":"round","stroke-linecap":"round","data-shape":o.id};
    const width=(o.route==="A"?8:o.route==="E"?3:5)*k;
    svg($("art"),"polyline",{...attrs,stroke:o.color,"stroke-width":width+2});
    svg($("art"),"polyline",{...attrs,stroke:"#fff","stroke-width":width});
    svg($("art"),"polyline",{...attrs,stroke:o.color,"stroke-width":1.5,"stroke-dasharray":"4 4"});
    if($("names").checked&&level){
      const [cx,cy]=p.at(-1);
      const offset=o.id===selected?19:0;
      svg($("labels"),"circle",{cx,cy:cy-offset,r:10,fill:o.color,stroke:"white"});
      svg($("labels"),"text",{x:cx,y:cy-offset,fill:"white","text-anchor":"middle","dominant-baseline":"central","font-weight":600,"font-size":12},o.route);
    }
  }else if(o.kind==="steps"&&o.type==="line"){
    const k=view.k,attrs={points:p.join(" "),"data-shape":o.id,stroke:o.color};
    svg($("art"),"polyline",{...attrs,"stroke-width":10*k});
    svg($("art"),"polyline",{...attrs,"stroke-width":9*k,stroke:"#f5f6f3"});
    svg($("art"),"polyline",{...attrs,"stroke-width":8*k,"stroke-dasharray":.4*k+" "+2.6*k});
  }else if(o.kind==="rail"&&o.type==="line"){
    const style={points:p.join(" "),stroke:o.color,"data-shape":o.id,fill:"none"};
    const k=view.k;
    svg($("art"),"polyline",{...style,"stroke-width":4*k,"stroke-dasharray":k+" "+2*k,opacity:.5});
    svg($("art"),"polyline",{...style,"stroke-width":2.7*k});
    svg($("art"),"polyline",{...style,"stroke-width":1.9*k,stroke:"#d2dadc"});
  }else if(o.type==="line"||o.type==="polygon"){
    const tag=o.type==="line"?"polyline":"polygon";
    if(tag==="polyline")style.fill="none";
    svg($("art"),tag,{...style,points:p.join(" ")});
    svg($("art"),tag,{...style,points:p.join(" "),stroke:"transparent","stroke-width":10,fill:"none"});
  }
  if(o.id===selected&&!preview){
    const overlay=$("overlay");
    if(o.type==="text"){
      const b=$("art").lastChild.getBBox();
      svg(overlay,"rect",{x:b.x-3,y:b.y-3,width:b.width+6,height:b.height+6,fill:"none",stroke:o.color,"stroke-dasharray":"4 3","pointer-events":"none"});
      return;
    }
    const box=["rectangle","ellipse"].includes(o.type);
    const handles=box?[[x,y],[x+width,y],[x+width,y+height],[x,y+height]]:p;
    if(box)svg(overlay,"rect",{x,y,width,height,fill:"none",stroke:o.color,"stroke-dasharray":"4 3","pointer-events":"none"});
    handles.forEach(([cx,cy],i)=>svg(overlay,"circle",{cx,cy,r:5,fill:"white",stroke:o.color,"stroke-width":1.7,"data-handle":box&&scaleXZ()<0?(i+2)%4:i,cursor:"crosshair"}));
  }
}
function visibleObject(o){
  if(o.kind==="spawn"&&!$("spawns").checked)return false;
  if(o.site==="04"&&level==="sky"&&o.kind==="spawn"&&o.team==="Earth")return $("decks").checked;
  if(o.site==="sky")return $("decks").checked&&(!level||level==="sky"||level==="03B"||level==="04");
  if(o.site==="03B")return $("decks").checked&&(level==="03B"||level==="sky");
  return !o.site || ($("decks").checked && (!level||o.site.includes(level)));
}
function mapSites(){
  if(!doc.southUp)return station.sites;
  const sites=[];
  for(const o of doc.objects){
    if(!o.site||o.kind!=="zone"||sites.some(([id])=>id===o.site))continue;
    const [a,b,w,h]=bounds(o.p);
    const x=a+w/2,z=b+h/2,y=Number.isFinite(o.floor)?o.floor:station.ground([x,z],expanded());
    sites.push([o.site,o.name,x,z,y===null?null:round(y),x]);
  }
  return sites;
}
function stationLabels(){
  const labels=$("labels");
  const rows=[];
  if(!$("names").checked||!$("decks").checked||$("layers").hidden)return;
  for(const [id,name,x,z,y,west] of mapSites()){
    if(level?(level==="sky"?"03B":level)!==id:id==="03B")continue;
    const zone=doc.objects.find(o=>o.site===id&&(id==="R"?o.name==="Dispatch apron":o.kind==="zone"));
    if(!zone)continue;
    const [a,b,w,h]=bounds(zone.p);
    const [cx,cy]=screen([a+w/2,b+h/2]);
    const end=id==="04"?cx-138*view.k:id==="05"?cx-110*view.k:id.startsWith("03")?cx-75*view.k:id==="02"?cx-75*view.k:id==="01"?cx-32:screen([(west??75)-30,z])[0];
    const edge=id==="03B"?cx+72*view.k:screen([stationMap().x,z])[0];
    const right=(id==="01"||id==="03B")&&edge+150<canvas.clientWidth;
    const tx=right?edge+140:Math.max(202,Math.min(cx-25,end-8));
    if(cx<0||cy<0||cx>canvas.clientWidth||cy>canvas.clientHeight)continue;
    let ty=Math.max(17,Math.min(canvas.clientHeight-17,cy));
    while(rows.some(row=>Math.abs(ty-row)<35))ty+=35;
    rows.push(ty);
    const g=svg(labels,"g",{transform:"translate("+tx+" "+ty+")"});
    if(right||cx>tx+10)svg(g,"path",{d:"M"+(right?-126:0)+" 0L"+(cx-tx)+" "+(cy-ty),stroke:"#3f596a","stroke-width":1,"stroke-dasharray":"3 2"});
    svg(g,"rect",{x:-126,y:-16,width:126,height:32,rx:3,fill:"#fff","fill-opacity":.95,stroke:"#bdcbd1"});
    const label=id==="03"&&pairedLift()?(level?"03A   "+name:"03   Twin lift"):(id==="R"?"":id+"   ")+name;
    svg(g,"text",{x:-118,y:-2,fill:"#23455b","font-size":12,"font-weight":600},label);
    svg(g,"text",{x:-118,y:11,fill:"#516875","font-size":10.5},y===null?"Outside map":y+" m"+(id==="03"?" · underground":""));
    svg(labels,"circle",{cx,cy,r:3.5,fill:"#185981",stroke:"white"});
  }
}
const pairedLift=()=>doc.objects.some(o=>o.site==="03B"&&o.kind==="zone");
function isolate(id,x,z){
  if(level===id){fit();return}
  level=id;selected=null;$("decks").checked=true;
  choose("select");
  for(const btn of $("levels").children)btn.classList.toggle("active",btn.dataset.level===id);
  const first=id==="01";
  view.k=Math.max(.2,Math.min((canvas.clientWidth-150)/(first?195:255),(canvas.clientHeight-80)/(first?132:185)));
  if(id==="03"&&doc.objects.some(o=>o.encounter==="breach")){
    view.k=Math.min((canvas.clientWidth-120)/260,(canvas.clientHeight-80)/240);
    focusOn([112,157]);
  }else if(id==="04"||id==="05"){
    view.k=Math.min((canvas.clientWidth-90)/(id==="04"?530:385),(canvas.clientHeight-80)/(id==="04"?275:336));
    focusOn(id==="04"?[195,664]:[114,845]);
  }else if(id==="sky"){
    view.k=Math.min((canvas.clientWidth-100)/300,(canvas.clientHeight-90)/(hasBridge()?390:320));
    focusOn([112,hasBridge()?410:274+station.portalShift]);
  }else focusOn(first?[x+38,z]:id==="02"?[x+10,z]:id==="03"?[x,z-40]:id==="03B"?[x,z-7]:[x-17,z]);
  paint();
}
function paint(){
  $("machinery").hidden=level!=="03";
  $("levelHelp").hidden=level.startsWith("03");
  $("liftPanel").hidden=!level.startsWith("03")||!pairedLift();
  $("gate").textContent=doc.gateOpen?"Close door":"Open door";
  const img=bg(),base=$("base");
  base.style.display=img&&$("visible").checked?"":"none";
  if(img){
    if(base.getAttribute("href")!==img.src)base.setAttribute("href",img.src);
    const [x,y]=screen([img.x,img.y]);
    base.setAttribute("transform",scaleXZ()<0?"rotate(180 "+x+" "+y+")":"");
    for(const [k,v] of Object.entries({x,y,width:img.w*view.k,height:img.h*view.k}))base.setAttribute(k,v);
  }
  let unit=+$("step").value;
  while(unit*view.k<10)unit*=5;
  const grid=$("grid"),px=unit*view.k;
  grid.setAttribute("width",px);grid.setAttribute("height",px);
  grid.setAttribute("x",view.x%px);grid.setAttribute("y",view.y%px);
  $("gridline").setAttribute("d","M0 "+px+"V0H"+px);
  $("mesh").style.display=$("showgrid").checked?"":"none";
  const scale=10**Math.floor(Math.log10(110/view.k));
  const m=[5,2,1].find(v=>v*scale*view.k<=111)*scale;
  $("scale").style.width=m*view.k+"px";$("scale").textContent=m+" m";
  $("fit").textContent=Math.round(100*view.k)+"%";
  for(const id of ["art","overlay","pins","labels"])$(id).replaceChildren();
  const visible=doc.objects.filter(visibleObject);
  if(level==="03"&&visible.some(o=>o.encounter==="breach"))battle??=encounter.start(visible);
  else if(battle)clearBattle();
  const devices=visible.filter(environment.isDevice);
  for(const o of visible)if(!environment.isDevice(o))draw(o);
  const cover=environment.prepare(visible);
  for(const o of devices)if(o.type==="turret"&&environment.active(o)&&(!o.encounter||(!battle?.tick&&selected===o.id))){
    svg($("art"),"polygon",{points:environment.sector(o,cover).map(screen).join(" "),stroke:o.color,
      fill:o.color,"fill-opacity":.15,"stroke-dasharray":"4 3","pointer-events":"stroke","data-shape":o.id});
  }
  for(const o of devices)if(!o.encounter||!battle?.tick)draw(o);
  paintBattle();
  stationLabels();
  if(["04","05"].includes(level)&&$("names").checked){
    for(const o of doc.objects){
      if(!o.caption||!visibleObject(o))continue;
      const [a,b,w,h]=bounds(o.p),[x,y]=screen([a+w/2,b+h/2]);
      const labelX=o.kind==="span"?x+w*view.k/2+9:x;
      svg($("labels"),"text",{transform:"translate("+labelX+" "+y+") rotate("+(h>w*1.6?-90:0)+")",
        fill:"#23455b",stroke:"white","stroke-width":3,"paint-order":"stroke","text-anchor":"middle",
        "dominant-baseline":"middle","font-size":11,"font-weight":600},o.name);
    }
  }
  if(level==="sky"&&$("names").checked){
    for(const o of doc.objects){
      if(o.site!=="sky"||!visibleObject(o)||!["vista","deck","span"].includes(o.kind)||o.name.startsWith("Canyon bridge")||o.name.startsWith("Open apron"))continue;
      const [a,b,w,h]=bounds(o.p),[x,y]=screen([a+w/2,b+h/2]);
      const vertical=h>1.5*w;
      const label=o.kind==="vista"?o.name:o.name.split(" · ")[0];
      svg($("labels"),"text",{transform:`translate(${x} ${y}) rotate(${vertical?-90:0})`,
        fill:o.color,stroke:"white","stroke-width":3,"paint-order":"stroke","text-anchor":"middle",
        "dominant-baseline":"middle","font-size":11,"font-weight":600},label);
    }
  }
  if($("names").checked&&view.k>=1.2){
    for(const o of doc.objects){
      if(o.kind!=="landing"||!visibleObject(o))continue;
      const [a,b,w,h]=bounds(o.p),[x,y]=screen([a+w/2,b+h/2]);
      svg($("labels"),"rect",{x:x-19,y:y-8,width:38,height:16,rx:2,fill:o.color});
      svg($("labels"),"text",{x,y,fill:"white","font-size":10,"text-anchor":"middle","dominant-baseline":"central"},o.floor+" m");
    }
  }
  if(level==="03"&&$("names").checked&&view.k>=2){
    for(const o of doc.objects){
      if(o.site!=="03"||!["shuttle","gate","plant"].includes(o.kind))continue;
      const [a,b,w,h]=bounds(o.p);
      const [x,y]=screen([a+w/2,b+h/2]);
      const text=o.kind==="gate"?"DOOR":o.kind==="shuttle"?"TANK SHUTTLE":o.name.includes("pump")?"PUMPS":"";
      if(text&&w*view.k>text.length*5)svg($("labels"),"text",{x,y,"text-anchor":"middle","dominant-baseline":"central","font-size":10,"font-weight":600,fill:o.kind==="plant"?"#23455b":"white"},text);
    }
  }
  if(poly.length){
    draw({id:"",type:"polygon",color,p:hover?[...poly,hover]:poly},true);
    for(const p of poly){const [cx,cy]=screen(p);svg($("overlay"),"circle",{cx,cy,r:4,fill:"white",stroke:color});}
  }
  doc.comments.forEach((n,i)=>{
    if(!visibleObject(object(n.owner)||n))return;
    const [x,y]=screen(noteLocation(n));
    const g=svg($("pins"),"g",{"data-note":n.id,transform:"translate("+x+" "+y+")",cursor:"pointer"});
    svg(g,"path",{d:"M0 0L-9 -11A12 12 0 1 1 9 -11Z",fill:n.owner?"#185981":"#964222",stroke:"white","stroke-width":1.6});
    svg(g,"text",{y:-15,fill:"white","font-size":11,"text-anchor":"middle"},i+1);
    svg(g,"title",{},n.message);
  });
  canvas.style.cursor=space||tool==="pan"?"grab":tool==="select"?"default":"crosshair";
}

function previewDevices(){
  const devices=doc.objects.filter(o=>environment.isDevice(o)&&!o.encounter&&visibleObject(o)&&
    (!o.site||o.site===level||o.id===selected));
  // Standalone drawings have no Olympus layers but can still use devices.
  if($("layers").hidden)$("stationPanel").append($("devices"));
  else $("battle").after($("devices"));
  $("devices").hidden=!devices.length;
  $("deviceList").replaceChildren();
  const states={turret:["Offline","Online"],shutter:["Lowered","Raised"],vent:["Sealed","Venting"]};
  for(const o of devices){
    const row=document.createElement("div"),name=document.createElement("button"),state=document.createElement("button");
    name.textContent=o.name;
    name.style.setProperty("--ink",o.color);
    name.classList.toggle("active",selected===o.id);
    name.onclick=()=>{selected=o.id;choose("select")};
    state.textContent=states[o.type][Number(environment.active(o))];
    state.setAttribute("aria-pressed",String(environment.active(o)));
    state.title="Toggle "+o.name;
    state.setAttribute("aria-label",o.name+" · "+state.textContent);
    state.onclick=()=>edit(()=>{o.active=!environment.active(o)});
    row.append(name,state);$("deviceList").append(row);
  }
  $("resetDevices").disabled=!devices.some(o=>o.active!==undefined);
  $("resetDevices").onclick=()=>edit(()=>{for(const o of devices)delete o.active});
  $("deviceHint").textContent=devices.some(o=>o.type==="turret")
    ?"Toggle a state to preview coverage. Sectors use flat cover footprints."
    :"Vapor obscures sight. Raised shutters block fire.";
}
function refresh(){
  $("title").value=doc.title;
  $("undo").disabled=!past.length;$("redo").disabled=!future.length;
  const bgSelect=$("background");
  bgSelect.querySelector('[value="image"]')?.remove();
  if(doc.image)bgSelect.add(new Option("Imported image","image"));
  bgSelect.value=doc.background;
  $("layers").hidden=!doc.objects.some(o=>o.site);
  refreshLevels();
  $("datum").textContent=doc.background==="station"?(expanded()==="summit"?"390–510":stationMap().w)+" × "+stationMap().h+" m · 25 m contours · "+(doc.southUp===true?"south up (+Z).":"north up (−Z). Y reads ground beneath decks."):doc.background==="olympus"?"Earlier terrain before excavation.":doc.background==="image"?"Image scale · 1 pixel per metre":"Local metres · +X right, +Z down";
  const o=object(selected);
  $("props").hidden=!o;
  $("selection").textContent=o?o.type[0].toUpperCase()+o.type.slice(1):"Drawing";
  for(const el of $("colors").children)el.classList.toggle("chosen",el.dataset.color===(o?.color||color));
  if(o){
    $("name").value=o.name;
    const [x,y,w,h]=bounds(o.p);
    $("fields").replaceChildren();
    const props=environment.isDevice(o)?{X:o.p[0][0],Z:o.p[0][1],Metres:dist(...o.p),
      ...(o.type==="turret"?{"Arc °":environment.degrees(o)}:{})}:o.type==="text"?{X:x,Z:y,Size:o.size}:{X:x,Z:y,W:w,H:h};
    for(const [key,val] of Object.entries(props)){
      const l=document.createElement("label"),input=document.createElement("input");
      l.textContent=key;input.type="number";input.step="any";input.value=round(val);
      input.disabled=(key==="W"||key==="H")&&!val;
      input.onchange=()=>{
        const v=input.valueAsNumber;
        if(!Number.isFinite(v)||Math.abs(v)>1e6||(["Size","W","H","Metres"].includes(key)&&v<=0)
          ||(key==="Arc °"&&(v<1||v>180))){refresh();return}
        edit(()=>{
          if(key==="Size")o.size=Math.min(2000,v);
          else if(key==="Arc °")o.arc=v;
          else if(key==="Metres"){
            const [[a,b],[u,w]]=o.p,theta=Math.atan2(w-b,u-a);
            o.p[1]=[a+Math.cos(theta)*v,b+Math.sin(theta)*v];
          }
          else o.p=o.p.map(([a,b])=>[
            key==="X"?a+v-props.X:key==="W"?x+(a-x)*v/w:a,
            key==="Z"?b+v-props.Z:key==="H"?y+(b-y)*v/h:b]);
        });
      };
      l.append(input);$("fields").append(l);
    }
  }
  $("count").textContent=doc.comments.length||"";
  $("notes").replaceChildren();
  if(!doc.comments.length){
    const empty=document.createElement("small");
    empty.textContent="Pin a note on the map or attach it to a shape.";
    $("notes").append(empty);
  }
  doc.comments.forEach((n,i)=>{
    const btn=document.createElement("button"),tag=document.createElement("small");
    tag.textContent=(i+1)+"  ·  "+(object(n.owner)?.name||"Map pin");
    btn.append(tag,document.createTextNode(n.message));
    btn.onclick=()=>{
      const target=object(n.owner)||n;
      if(!visibleObject(target)){
        $("decks").checked=true;
        if(target.kind==="spawn")$("spawns").checked=true;
        const site=mapSites().find(s=>s[0]===target.site);
        if(site&&level!==site[0])isolate(site[0],site[2],site[3]);else fit();
      }
      focusOn(noteLocation(n));paint();note(n);
    };
    $("notes").append(btn);
  });
  paint();
}
function choose(t){
  if(drag)return;
  tool=t;poly=[];hover=null;
  if(t!=="select")selected=null;
  for(const btn of $("tools").children)btn.classList.toggle("active",btn.dataset.tool===t);
  $("hint").textContent=tools[t][2];refresh();
}
function remove(){
  if(!object(selected))return;
  edit(()=>{
    // Retain feedback when deleting its object.
    for(const n of doc.comments)if(n.owner===selected){n.p=noteLocation(n);n.owner=null}
    doc.objects=doc.objects.filter(o=>o.id!==selected);selected=null;
  });
}
function duplicate(){
  const o=object(selected);if(!o)return;
  edit(()=>{
    const copy=clone(o);copy.id=uid();copy.p=copy.p.map(([x,y])=>[x+10,y+10]);
    doc.objects.push(copy);selected=copy.id;
  });
}
function dialog(title,initial,submit,owner=null,existing=null){
  $("prompt").textContent=title;
  $("message").value=initial;
  $("message").maxLength=title==="Text"?300:2000;
  $("anchor").hidden=!owner;$("attach").checked=!!owner;
  $("deleteNote").hidden=!existing;
  $("deleteNote").onclick=()=>{
    edit(()=>doc.comments=doc.comments.filter(n=>n!==existing));$("editor").close();
  };
  $("form").onsubmit=e=>{
    e.preventDefault();
    const val=$("message").value.trim();if(!val)return;
    submit(val,$("attach").checked?owner:null);$("editor").close();choose("select");
  };
  $("editor").showModal();$("message").focus();
}
function note(n){
  dialog("Edit comment",n.message,(msg,id)=>edit(()=>{
    if(!id){n.p=noteLocation(n);n.owner=null}
    n.message=msg;
  }),n.owner,n);
}
function make(type,p,name=type[0].toUpperCase()+type.slice(1)){
  return {type,id:uid(),p,name,color,size:round(16/view.k),site:liftLayer()};
}
function finishPolygon(){
  if(poly.length<3)return;
  const o=make("polygon",poly);poly=[];
  edit(()=>{doc.objects.push(o);selected=o.id});choose("select");
}
canvas.addEventListener("pointerdown",e=>{
  if(drag||e.button===2)return;
  const p=local(e),raw=world(p),q=snap(raw),target=e.target.closest("[data-note],[data-shape],[data-handle]")?.dataset||{};
  const pan=space||tool==="pan"||e.button===1;
  if(!pan&&target.note){note(doc.comments.find(n=>n.id===target.note));return}
  if(!pan&&tool==="comment"){
    dialog("New comment","",(s,id)=>edit(()=>doc.comments.push(createNote(raw,id,s))),target.shape||null);return;
  }
  if(!pan&&tool==="text"){
    dialog("Text","",s=>edit(()=>{const o=make("text",[q],s.replace(/\s+/g," "));doc.objects.push(o);selected=o.id}));return;
  }
  if(!pan&&tool==="polygon"){
    if(poly.length>=3&&(dist(p,screen(poly[0]))<9||e.detail>1)){finishPolygon();return}
    if(!poly.length||dist(poly.at(-1),q)>0)poly.push(q);
    hover=q;paint();return;
  }
  canvas.setPointerCapture(e.pointerId);
  if(pan){drag={mode:"pan",p,view:{...view}};return}
  const before=clone(doc);
  if(tool!=="select"){
    const o=environment.types.includes(tool)?environment.create(tool,tool[0].toUpperCase()+tool.slice(1),level||undefined,q,q):make(tool,[q,q]);
    doc.objects.push(o);selected=o.id;
    drag={mode:"draw",start:q,before};
  }else{
    if(target.handle===undefined)selected=target.shape||null;
    const o=object(selected);
    if(o){
      if(o.type==="passage"){
        $("liftRoute").value=o.route;
        $("routeHelp").textContent=routeNotes[o.route]||o.name;
      }
      color=o.color;
      drag={mode:"move",start:raw,p:clone(o.p),before};
      if(target.handle!==undefined){
        const i=+target.handle, [x,y,w,h]=bounds(o.p);
        drag.mode="handle";drag.index=i;
        drag.fixed=[[x+w,y+h],[x,y+h],[x,y],[x+w,y]][i];
      }
    }
  }
  refresh();
});
canvas.addEventListener("pointermove",e=>{
  const p=local(e),raw=world(p),q=snap(raw);
  const ground=doc.background==="station"?station.ground(raw,expanded()):null;
  $("coords").textContent="X "+round(raw[0])+"   Z "+round(raw[1])+"   "+(ground===null?"":(level==="03"?"Surface Y ":"Y ")+round(ground))+" m";
  if(poly.length){hover=q;paint()}
  if(!drag)return;
  const o=object(selected);
  if(drag.mode==="pan"){
    view.x=drag.view.x+p[0]-drag.p[0];view.y=drag.view.y+p[1]-drag.p[1];
  }else if(drag.mode==="move"){
    const delta=snap(raw.map((v,i)=>v-drag.start[i]));
    o.p=drag.p.map(([x,y])=>[x+delta[0],y+delta[1]]);
  }else if(drag.mode==="draw"){
    const [x,y]=drag.start;
    if(e.shiftKey&&["rectangle","ellipse"].includes(o.type)){
      const n=Math.max(Math.abs(q[0]-x),Math.abs(q[1]-y));
      o.p=[drag.start,[x+(q[0]<x?-n:n),y+(q[1]<y?-n:n)]];
    }else o.p=[drag.start,q];
  }else if(["rectangle","ellipse"].includes(o.type))o.p=[drag.fixed,q];
  else o.p[drag.index]=q;
  paint();
});
function end(cancel){
  if(!drag)return;
  const d=drag;drag=null;
  if(d.mode==="pan")return;
  const o=object(selected), [,,w,h]=bounds(o.p);
  const empty=(["ellipse","rectangle"].includes(o.type)&&(!w||!h))||((o.type==="line"||environment.isDevice(o))&&!w&&!h);
  if(cancel||empty){
    doc=d.before;if(d.mode==="draw")selected=null;refresh();return;
  }
  if(JSON.stringify(o.p)!==JSON.stringify(d.p))record(d.before);
  if(d.mode==="draw")choose("select");else refresh();
}
canvas.onpointerup=()=>end(false);
canvas.onpointercancel=()=>end(true);
canvas.onlostpointercapture=()=>end(true);
canvas.onwheel=e=>{e.preventDefault();if(!drag)zoom(Math.exp(-e.deltaY*.0015),local(e))};

function save(){
  if(drag)return;
  if(poly.length){
    $("hint").textContent="Finish the polygon with Enter or cancel it with Esc before saving.";
    return;
  }
  const url=URL.createObjectURL(new Blob([JSON.stringify(doc,null,2)],{type:"application/json"}));
  const a=document.createElement("a");a.href=url;
  a.download=(doc.title.replace(/[^a-z0-9 _.-]/gi,"_")||"map")+".birch.json";
  a.click();setTimeout(()=>URL.revokeObjectURL(url),30000);
  dirty=false;$("status").textContent="Download requested";
}
function validate(d){
  const check=ok=>{if(!ok)throw Error("Invalid map or unsupported file version.")};
  const finite=n=>Number.isFinite(n)&&Math.abs(n)<1e9;
  const point=p=>Array.isArray(p)&&p.length===2&&p.every(finite);
  const ids=new Set();
  function id(s){check(typeof s==="string"&&s.length>0&&!ids.has(s));ids.add(s)}
  check(d.version===1&&typeof d.title==="string"&&Array.isArray(d.objects)&&Array.isArray(d.comments));
  check(d.shuttleStop===undefined||[0,1,2,3].includes(d.shuttleStop));
  check(["none","image","olympus","station"].includes(d.background));
  if(d.image||d.background==="image"){
    check(d.image&&/^data:image\/(png|jpeg|webp);base64,/.test(d.image.src));
    const {x,y,w,h}=d.image;check([x,y,w,h].every(finite)&&w>0&&h>0);
  }
  for(const o of d.objects){
    id(o.id);
    check(o.site===undefined||typeof o.site==="string");
    check(["rectangle","ellipse","polygon","line","text","passage",...environment.types].includes(o.type)&&colors.includes(o.color));
    check(o.active===undefined||typeof o.active==="boolean");
    if(o.encounter!==undefined)check(o.encounter==="breach"&&
      ((o.type==="turret"&&o.team==="Resistance")||(o.type==="gunship"&&o.team==="Earth")));
    if(o.type==="gunship")check(o.encounter==="breach");
    check(o.arc===undefined||(finite(o.arc)&&o.arc>=1&&o.arc<=180));
    check(typeof o.name==="string"&&finite(o.size)&&o.size>0&&Array.isArray(o.p)&&o.p.length<20000&&o.p.every(point));
    check(o.type==="polygon"||o.type==="passage"?o.p.length>=3:o.p.length===(o.type==="text"?1:2));
  }
  const owners=new Set(ids);
  for(const n of d.comments){
    check(n.site===undefined||typeof n.site==="string");
    id(n.id);check(point(n.p)&&typeof n.message==="string"&&(n.owner===null||owners.has(n.owner)));
  }
  return d;
}
function replace(next){
  if(dirty&&!confirm("Discard unsaved changes to this drawing?"))return;
  clearBattle();$("earthFire").checked=$("marsFire").checked=false;
  doc=next;dirty=false;past.length=future.length=0;selected=null;
  $("bottomHeld").checked=$("topHeld").checked=false;updateLift();
  $("decks").checked=$("names").checked=$("spawns").checked=true;
  $("visible").checked=true;$("status").textContent="Local drawing";choose("select");fit();
}
$("load").onchange=async e=>{
  const file=e.target.files[0];e.target.value="";if(!file)return;
  try{replace(validate(JSON.parse(await file.text())))}
  catch{alert("Could not open this drawing. Choose a valid Birch JSON file.")}
};
$("pick").onchange=async e=>{
  const file=e.target.files[0];e.target.value="";if(!file)return;
  if(!["image/jpeg","image/png","image/webp"].includes(file.type)){alert("Choose a PNG, JPEG or WebP image.");return}
  const reader=new FileReader();
  reader.onerror=()=>alert("Could not read that image.");
  reader.onload=async()=>{
    const img=new Image();img.src=reader.result;
    try{await img.decode()}catch{alert("Could not decode that image.");return}
    const w=img.naturalWidth,h=img.naturalHeight;
    $("visible").checked=true;
    edit(()=>{doc.image={src:img.src,x:-w/2,y:-h/2,w,h};doc.background="image"});fit();
  };
  reader.readAsDataURL(file);
};
$("background").onchange=e=>{
  $("visible").checked=true;
  edit(()=>doc.background=e.target.value);fit();
};
$("title").onchange=e=>edit(()=>doc.title=e.target.value.trim()||"Untitled");
$("name").onchange=e=>{const o=object(selected);if(o)edit(()=>o.name=e.target.value.trim()||o.name)};
$("new").onclick=()=>replace(fresh());
$("save").onclick=save;
$("open").onclick=()=>$("load").click();
$("image").onclick=()=>$("pick").click();
$("cancel").onclick=()=>$("editor").close();
$("undo").onclick=()=>undo(past,future);
$("redo").onclick=()=>undo(future,past);
$("duplicate").onclick=duplicate;
$("remove").onclick=remove;
$("addNote").onclick=()=>choose("comment");
$("in").onclick=()=>zoom(1.3);
$("out").onclick=()=>zoom(1/1.3);
$("fit").onclick=fit;
$("resetSite").onclick=()=>replace(currentOlympus());
$("assault").onclick=()=>replace(assaultOlympus());
// Local rules preview. Occupation can change until the pair locks together.
function updateLift(){
  const count=Number($("bottomHeld").checked)+Number($("topHeld").checked);
  $("bottomHeld").disabled=$("topHeld").disabled=count===2;
  $("spawnStatus").textContent=$("topHeld").checked?"Earth’s upper spawn is active.":"Earth’s upper spawn opens when Earth holds the upper lift.";
  $("liftState").textContent=["0/2 held · Both floors contested","1/2 held · Defend it and take the other floor","2/2 secured · Advance unlocked"][count];
}
$("bottomHeld").onchange=$("topHeld").onchange=()=>{updateLift();paint()};
$("resetLift").onclick=()=>{$("bottomHeld").checked=$("topHeld").checked=false;updateLift();paint()};
updateLift();
const routeNotes={
  A:"Ride the exposed service cage beside the main lift. Exit behind the upper winch room.",
  B:"Slip behind the pumps and climb the pipe brackets. A low hatch opens under the winch platform.",
  C:"Duck into the empty return cradle at the end of the shuttle rail. Ride it up behind the heat exchangers.",
  D:"Enter just past the door. Time the fan cycle to catch an updraft and emerge on the far balcony.",
  E:"Crawl behind the lower platform and hook onto a moving cable. Drop through the rear bridge hatch."
};
for(const [key,name] of liftRoutes)$("liftRoute").add(new Option(key+" · "+name,key));
function traceRoute(cross){
  const route=$("liftRoute").value;
  const site=cross?(level==="03"?"03B":"03"):level;
  const path=doc.objects.find(o=>o.site===site&&o.route===route);
  const zone=mapSites().find(s=>s[0]===site);
  if(!path||!zone){$("routeHelp").textContent="Passage missing on this floor.";return}
  if(cross)isolate(site,zone[2],zone[3]);
  selected=path.id;choose("select");
  $("routeHelp").textContent=routeNotes[route];
}
$("liftRoute").onchange=()=>traceRoute(false);
$("crossLift").onclick=()=>traceRoute(true);
$("routeHelp").textContent=routeNotes.A;
function shiftPart(o,dx){
  o.p=o.p.map(([x,z])=>[x+dx,z]);
}
$("gate").onclick=()=>edit(()=>{
  doc.gateOpen=!doc.gateOpen;
  for(const o of doc.objects.filter(o=>o.site==="03"&&o.kind==="gate")){
    shiftPart(o,(o.side===-1?-1:1)*(doc.gateOpen?16:-16));
  }
});
$("shuttle").onclick=()=>edit(()=>{
  const stops=[0,27,0,-27],from=doc.shuttleStop||0;
  doc.shuttleStop=(from+1)%stops.length;
  for(const o of doc.objects.filter(o=>o.site==="03"&&o.kind==="shuttle")){
    shiftPart(o,stops[doc.shuttleStop]-stops[from]);
  }
});
$("decks").onchange=()=>{choose("select");fit()};
$("names").onchange=paint;
$("spawns").onchange=()=>{if(object(selected)?.kind==="spawn")selected=null;refresh()};
function refreshLevels(){
  previewDevices();
  $("spawnKey").hidden=!doc.objects.some(o=>o.kind==="spawn");
  $("levels").replaceChildren();
  const sites=mapSites();
  $("featureType").textContent=sites===station.sites?"Structures":"Objectives";
  $("levelHelp").textContent=level==="04"?"Turn left off the bridge. Take the loading bay above the cliff or flank via the service lane. Y reads rock beneath the deck.":level==="05"?"Cross the 52 m bridge or the pipe access walk. Capture Command Center in the Cold Plant, then destroy the control core beside Flight Dispatch.":level==="sky"&&hasBridge()?"210 × 40 m · 30 m rise. Two side walks bypass different sections. Y reads the canyon floor beneath the bridge.":level==="sky"?"Climb straight from the lift to the open apron at 1,120 m. Dashed fans mark views to keep open. The rim climbs 30 m over 100 m, with a sheltered pipe walk on the inside.":sites===station.sites?"Choose a level to isolate it. F shows the whole station.":"Select an objective to zoom in. Orange outlines mark red rock. Dashed fans show proposed turret coverage. F fits the map.";
  for(const [id,name,x,z,y] of sites){
    const button=document.createElement("button");
    button.dataset.level=id;
    button.classList.toggle("active",level===id);
    const key=document.createElement("b"),height=document.createElement("span");
    key.textContent=id==="R"?"·":id==="03"&&pairedLift()?"03A":id;height.textContent=y===null?"—":y+" m";
    button.append(key,document.createTextNode(name),height);
    button.onclick=()=>isolate(id,x,z);
    $("levels").append(button);
  }
  if(doc.objects.some(o=>o.site==="sky")){
    const btn=document.createElement("button");
    btn.dataset.level="sky";btn.classList.toggle("active",level==="sky");
    btn.innerHTML=hasBridge()?"<b>↗</b>Canyon bridge<span>210 m</span>":"<b>↗</b>Skyline walk<span>+30 m</span>";
    btn.onclick=()=>isolate("sky");
    $("levels").insertBefore(btn,$("levels").querySelector('[data-level="04"]'));
  }
}
for(const id of ["step","visible","showgrid"])$(id).onchange=paint;
for(const [key,[hotkey,path]] of Object.entries(tools)){
  const btn=document.createElement("button");
  const name=key[0].toUpperCase()+key.slice(1);
  btn.dataset.tool=key;btn.title=name+" ("+hotkey+")";btn.setAttribute("aria-label",name);
  const icon=svg(btn,"svg",{viewBox:"0 0 24 24",fill:"none",stroke:"currentColor","stroke-width":1.7,"stroke-linejoin":"round","stroke-linecap":"round"});
  svg(icon,"path",{d:path});btn.onclick=()=>choose(key);
  $("tools").append(btn);
}
colors.forEach((c,i)=>{
  const btn=document.createElement("button");
  btn.title=["Blue","Green","Violet","Orange","Ochre","Slate"][i];
  btn.dataset.color=c;btn.style.backgroundColor=c;
  btn.onclick=()=>{color=c;const o=object(selected);if(o)edit(()=>o.color=c);else refresh()};
  $("colors").append(btn);
});
window.addEventListener("keydown",e=>{
  if($("editor").open)return;
  if((e.ctrlKey||e.metaKey)&&e.key.toLowerCase()==="s"){
    e.preventDefault();
    e.target.blur();
    save();
    return;
  }
  if(/INPUT|TEXTAREA|SELECT/.test(e.target.tagName))return;
  const k=e.key.toLowerCase();
  if(k==="escape"){end(true);selected=null;choose("select");return}
  if(drag)return;
  if(e.ctrlKey||e.metaKey){
    const action={o:"open",d:"duplicate",z:e.shiftKey?"redo":"undo",y:"redo"}[k];
    if(action){e.preventDefault();$(action).click()}return;
  }
  if(e.altKey)return;
  if(k===" "){e.preventDefault();space=true;paint()}
  if(k==="enter"&&poly.length){e.preventDefault();finishPolygon()}
  if(k==="f")fit();
  if(k==="delete"||k==="backspace")remove();
  for(const [name,[hotkey]] of Object.entries(tools))if(hotkey===k.toUpperCase())choose(name);
});
window.onkeyup=e=>{if(e.key===" "){space=false;paint()}};
window.onblur=()=>{space=false;end(true)};
window.onbeforeunload=e=>{if(dirty){e.preventDefault();e.returnValue=""}};
window.onresize=paint;
choose("select");fit();
