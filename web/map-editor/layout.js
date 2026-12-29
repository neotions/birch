"use strict";
const uid = () => crypto.randomUUID();
const fresh = () => ({version:1,title:"Untitled",background:"none",image:null,objects:[],comments:[]});
const currentOlympus=()=>({...fresh(),title:"Olympus",background:"station",objects:station.drawing()});
function rock(name,p){
  return {id:uid(),kind:"rock",type:"polygon",name,p,color:"#bd5426",size:10};
}
function railYard(){
  // Follow the hillside across the push. Local u is along the rails, v uphill.
  const x=93.5,z=-385;
  const point=(u,v)=>[x+1.6*(.92*u-.39*v),z+1.6*(.39*u+.92*v)].map(n=>Math.round(n*100)/100);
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
  add("zone","Rail Yard","ellipse",[[x-34,z-26],[x+34,z+26]],"#874eae");
  return parts;
}
function pumpCut(){
  const shapes=[];
  function add(name,x,z,w,d,kind){
    shapes.push({id:uid(),site:"02",kind,type:"rectangle",name,size:10,
      p:[[x-w/2,z-d/2],[x+w/2,z+d/2]],color:kind==="span"?"#167462":"#205f8c"});
  }
  add("Haul cut",110,-610,28,154,"cut");
  add("West pump gallery",47,-619,40,82,"gallery");
  add("East manifold",166,-602,34,66,"gallery");
  add("Pipe crossing",108,-623,84,9,"span");
  add("Ridge crossing",110,-583,78,7,"span");
  return shapes;
}
function accessClimb(){
  const road=Array.from({length:17},(_,i)=>{
    const t=i/16;
    return [100+12*t+25*Math.sin(t*6.28),-305+410*t];
  }).concat([[112,141]]);
  return road.slice(1).map((p,i)=>({id:uid(),site:"02/03",type:"line",kind:"road",
    size:10,name:"Breach road",color:"#927359",p:[road[i],p]}));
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
  part("zone","Lower lift",[[88,172],[136,218]],"#874eae","rectangle").floor=940;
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
  upper("zone","Upper lift",[[88,172],[136,218]],"#874eae","rectangle").floor=1100;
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
// Each push has its own active footprint and two reinforcement areas.
function forwardPositions(){
  const positions=[
    ["01","a","Wind scoop",-8,-1058,26,23,[-16,-1190],[56,-946]],
    ["02","a","Red saddle",69,-819,32,24,[17,-929],[60,-723]],
    ["02","b","Pipe crossing",110,-623,36,28,[55,-717],[142,-512]],
    ["03","a","Haul cutting",125,-193,34,29,[88,-290],[159,-88]],
    ["03","b","Battery overlook",92,8,33,28,[77,-109],[134,94]],
    ["03","c","Transfer gallery",112,185,31,18,[112,78],[165,270]],
    ["04","a","Canyon span",112,453,18,33,[127,330],[101,575]],
    ["04","b","Receiving apron",130,603,28,19,[113,512],[183,674]],
    ["05","a","Tank farm",109,748,42,22,[191,666],[114,849]],
    ["05","b","Command bridge",114,826,19,23,[95,722],[146,930]]
  ];
  return positions.flatMap(([site,step,name,x,z,w,d,earth,mars])=>[
    {id:uid(),site,step,kind:"front",type:"ellipse",name,p:[[x-w,z-d],[x+w,z+d]],size:10,color:"#874eae"},
    ...[earth,mars].map(([a,b],i)=>{
      const team=i?"Resistance":"Earth";
      return {id:uid(),site,step,kind:"spawn",team,type:"rectangle",name:spawnCode({site,step,team})+" · "+name,
        p:[[a-8,b-5],[a+8,b+5]],color:i?"#bd5426":"#205f8c",size:10};
    })
  ]);
}
function spawnCode({site,team,step=""}){
  const number={"01":1,"02":2,"03":3,"03B":4,"04":5,"05":6}[site];
  return (team==="Earth"?"E":"M")+(number??"")+step;
}
function spawnAreas(){
  // Coordinates are centres. Spawn pads are editable, 16 x 10 metres.
  const pads=[
    ["01","Earth",38,-1101,"Drop basin"],
    ["01","Resistance",65,-886,"Rear ridge"],
    ["02","Earth",102,-492,"Lower approach"],
    ["02","Resistance",139,-279,"Haul road"],
    ["03","Earth",112,132,"Breach staging"],
    ["03","Resistance",184,229+station.portalShift,"Ready room"],
    ["03B","Earth",56,146+station.portalShift,"Winch bay"],
    ["03B","Resistance",175,242+station.portalShift,"Rear staging bay"],
    ["04","Earth",125,606,"Bridge apron"],
    ["04","Resistance",312,675,"Dock shelter"],
    ["05","Earth",114,794,"Oxygen approach"],
    ["05","Resistance",132,987,"Crew access"]
  ];
  return pads.map(([site,team,x,z,name])=>({
    id:uid(),site,team,kind:"spawn",type:"rectangle",size:10,
    name:spawnCode({site,team})+" · "+team+" spawn · "+name,p:[[x-8,z-5],[x+8,z+5]],color:team==="Earth"?"#205f8c":"#bd5426"
  }));
}
const assaultOlympus=()=>({...fresh(),southUp:true,expanded:"summit",title:"Olympus Assault",background:"station",objects:[
  // The basalt rim hides the gun line from the drop. The two gullies
  // diverge before the first crest and rejoin at a survey beacon.
  ...[
    ["Drop rim",-10,-1127,46,18],["West horn",-57,-1146,19,24],["Fall line",48,-1151,25,17],
    ["Wind scoop",16,-1083,26,14],["Red spur",86,-1067,21,35],["Basalt shelf",-42,-1040,38,19],
    ["Dry cut",38,-1032,15,11],["North bluff",-23,-978,23,17],["Beacon shelf",63,-992,21,13],
    ["Anvil",87,-949,36,17],["Shelf break",20,-933,23,14],["Highland rim",154,-1007,30,60],
    ["Upper saddle",4,-866,34,19],["Ore seam",113,-847,25,32],["Wash",68,-808,22,15],
    ["Needle saddle",42,-798,33,20],["Pumice",115,-737,32,54],["Switch bluff",9,-719,27,54],
    ["Cable trench",86,-695,20,18],["South fork",186,-651,43,30],["Leeward bank",-11,-607,44,38],
    ["Fault",55,-538,24,15],["Tanker wash",193,-541,38,30],["Spillway",36,-506,32,21],
    ["Foundry spur",136,-476,32,23],["Rim",243,-359,27,46],["Embankment",204,-282,68,17],
    ["Cutting",60,-263,33,34],["Overburden",177,-205,34,56],["Upper scree",83,-166,41,22],
    ["Retaining spur",54,-72,24,42],["Headwall",174,-45,35,54],["West cut",38,29,36,60],
    ["Twin stacks",149,59,26,27],["Portal ledge",53,97,34,24]
  ].map(([name,x,z,w,d])=>({...rock(name,[[x-w*.5,z-d*.28],[x-w*.28,z-d*.5],[x+w*.33,z-d*.47],
    [x+w*.5,z+d*.16],[x+w*.25,z+d*.5],[x-w*.36,z+d*.4]]),site:z< -301?"01":"02/03"})),
  {id:uid(),site:"01",kind:"zone",name:"Foothills",type:"ellipse",p:[[-17,-1019],[47,-961]],color:"#874eae",size:10},
  ...pumpCut(),...railYard(),...accessClimb(),...freightElevator(),...canyonBridge(),...summit(),...spawnAreas(),...forwardPositions(),...environment.olympus()
]});
