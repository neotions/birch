"use strict";
// The editor uses Birch's X,Z plane. Elevation Y is separate from the
// drawing plane, especially where three floors share the same hoist landing.
const station = (() => {
  const {x,z,heights}=stationData;
  const floats=new DataView(Uint8Array.from(atob(heights),ch=>ch.charCodeAt(0)).buffer);
  const h=(i,j)=>floats.getFloat32(4*(j*(x.length-1)+i),true);
  const area={x:-30,y:-195,w:260,h:620};
  function locate(axis,n){
    let lo=0,hi=axis.length-1;
    while(hi-lo>1){
      const mid=(lo+hi)>>1;
      if(axis[mid]<=n)lo=mid;else hi=mid;
    }
    return lo;
  }
  // Reserve 60 extra metres for the opening push and 64 for the upper station.
  // Remap cell edges, retaining the original heights at both objectives.
  const expanded={x:-33,y:-195,w:286,h:744};
  function expandZ(v){
    if(v<=-110)return v;
    if(v<=-55)return v+(v+110)*60/55;
    return v+60+(v+55)*64/480;
  }
  const wideX=x.map(v=>v*1.1),longZ=z.map(expandZ);
  // Keep the first two fights fixed. Stretch the flanks, the approach to the
  // portal and the unused upper slopes. The underground hall moves as a unit.
  const portalShift=45;
  const extended={x:-85,y:-195,w:390,h:1000};
  const flankX=wideX.map(v=>v<0?v*85/33:v>180?v+(v-180)*52/73:v);
  const summitZ=longZ.map(v=>{
    const approach=Math.min(1,Math.max(0,(v-45)/31));
    const summit=Math.max(0,(v-240)/(549-240));
    return v+portalShift*approach+(extended.h-expanded.h-portalShift)*summit;
  });
  // Only the bridge draft cuts into the imported terrain. Refine the coarse
  // uphill samples so the two cliff faces have independent, uneven rims.
  const cuts=summitZ.flatMap((v,i)=>{
    if(v<290||v>600)return [v];
    const step=summitZ[i+1]-v,count=Math.ceil(step/2);
    return Array.from({length:count},(_,n)=>v+n*step/count);
  });
  const gorge=cuts.slice(1).map((end,j)=>{
    const b=(cuts[j]+end)/2,row=locate(summitZ,b);
    return Float32Array.from(flankX.slice(1),(right,i)=>{
      const a=(flankX[i]+right)/2-112,base=h(i,row);
      if(b<305||b>585)return base;
      const centre=446+15*Math.sin(a/53)+6*Math.sin(a/18);
      const side=b<centre?-1:1;
      const rim=87+8*Math.sin(a/14+side)+4*Math.sin(a/6-side)+3*Math.sin(a/3);
      const distance=Math.abs(b-centre);
      const t=Math.max(0,Math.min(1,(rim-distance)/(rim-16)));
      const floor=760+13*Math.sin(a/41)+distance*.35;
      return base+(floor-base)*t*t*(3-2*t);
    });
  });
  const gorgeHeight=(i,j)=>gorge[j][i];
  // Lengthen only the unbuilt summit, beyond the far bridge abutment.
  const canyonArea={...extended,h:extended.h+200};
  const summitStart=590;
  const oldEnd=extended.y+extended.h,newEnd=canyonArea.y+canyonArea.h;
  const canyonZ=cuts.map(v=>v<=summitStart?v:
    summitStart+(v-summitStart)*(newEnd-summitStart)/(oldEnd-summitStart));
  const plantZ=canyonZ.flatMap((v,i)=>{
    if(v<735||v>860)return [v];
    const step=canyonZ[i+1]-v,n=Math.ceil(step/2);
    return Array.from({length:n},(_,j)=>v+j*step/n);
  });
  const plantRows=plantZ.slice(1).map((v,j)=>{
    const b=(v+plantZ[j])/2,row=gorge[locate(canyonZ,b)];
    // South-up plan. Increasing X is the left-hand cliff above the canyon.
    if(b>=515&&b<770)return row.map((y,i)=>{
      const x=(flankX[i]+flankX[i+1])/2;
      const rim=187+7*Math.sin(b/19)+4*Math.sin(b/7)+Math.max(0,b-676);
      const t=Math.max(0,Math.min(1,(x-rim)/62));
      const blend=Math.max(0,Math.min(1,(b-515)/49,(770-b)/75));
      return y-(y-740)*t*t*(3-2*t)*blend;
    });
    if(b<770||b>855)return row;
    return row.map((y,i)=>{
      const a=(flankX[i]+flankX[i+1])/2-114;
      const d=Math.abs(b-811-5*Math.sin(a/36)-2*Math.sin(a/9));
      const t=Math.min(1,Math.max(0,(22-d)/18));
      return y-95*t*t*(3-2*t);
    });
  });
  // Widen the left edge only above the bridge. Clip both the raster and
  // the pointer's height lookup to the same sloping boundary.
  const summitArea={...canyonArea,y:-1255,h:2260,w:510};
  // A covered drop basin, broken red highlands, a flat freight shelf and a
  // final cut through rock. The native builder samples this same profile.
  const apronZ=[...Array.from({length:281},(_,i)=>-1255+i*5),...plantZ.filter(v=>v>145)];
  function approachHeight(a,b){
    const clamp=t=>Math.min(1,Math.max(0,t));
    const hill=(x,z,w,d)=>Math.exp(-(((x-a)/w)**2+((z-b)/d)**2));
    const bank=clamp((Math.abs(a-96)-112)/72);
    const edge=bank*bank*(44+17*Math.sin(b/31)+9*Math.cos(a/12+b/17));
    if(b>=-305){
      const t=clamp((b+305)/410);
      const centre=100+12*t+25*Math.sin(t*6.28);
      const cut=clamp((Math.abs(a-centre)-16)/40);
      const rib=7+13*Math.sin(t*10.5+a/25)**2+3*Math.cos(a/10+b/7);
      return 860+80*t+(Math.sin(Math.PI*t)**1.5)*(2.4*Math.sin(b/14)+cut*rib)+edge;
    }
    if(b>=-455)return 860+edge;
    // The basin floor rises gently under the pipe rack. Cross ridges split
    // the fire lanes before the line bends back toward the rail cuts.
    if(b>-800){
      const t=(b+800)/345;
      const spine=clamp((Math.abs(a-118)-75)/67);
      const lo=approachHeight(a,-800);
      const apron=clamp(Math.abs(b+610)/85);
      const cut=clamp(Math.abs(a-112)/57);
      const wild=lo+(860+edge-lo)*t+Math.sin(t*Math.PI)*(
        21*spine+apron*(5*Math.sin(b/22+a/26)+7*Math.cos(a/21-b/37))+
        14*hill(42,-729,42,21)+16*hill(201,-574,39,46)+10*cut*hill(77,-516,69,24)
      );
      // Cut a haul trench between the pump galleries. The flat benches
      // and the channel are physically separate routes under the pipe rack.
      const shelf=clamp((104-Math.abs(b+610))/42)*clamp((127-Math.abs(a-110))/32);
      const wash=clamp((34-Math.abs(a-110))/20);
      return wild+(850-13*wash-wild)*shelf;
    }
    // Preserve the original formation and the drop-zone rim.
    b+=500;
    const f=clamp((-275-b)/63);
    const rolls=3.5*Math.sin(a/23+b/26)+2.1*Math.cos(a/14-b/19)+1.2*Math.cos(a/6+b/17);
    const ridges=15*hill(-2,-624,54,28)+10*hill(86,-570,27,38)+
      12*hill(-49,-532,35,27)+10*hill(80,-450,32,22)+
      14*hill(5,-365,34,29)+9*hill(155,-353,46,32);
    const cut=clamp(Math.hypot(a-15,b+490)/45);
    return 860+Math.max(-460,b+275)*.226+f*((rolls+ridges)*cut+
      21*hill(183,-493,39,135)+13*hill(-60,-423,19,125))+edge;
  }
  const leftEdge=b=>305+120*Math.min(1,Math.max(0,(b-551)/64));
  const plantX=flankX.filter(v=>v<305).concat(Array.from({length:31},(_,i)=>305+4*i));
  function plantHeight(i,j){
    const a=(plantX[i]+plantX[i+1])/2;
    const base=plantRows[j][locate(flankX,a)];
    if(a<=305)return base;
    const b=plantZ[j],t=(a-305)/120;
    return base-t*(85+18*Math.sin(b/21)+10*Math.cos((a+b)/13));
  }
  function apronHeight(i,j){
    const b=(apronZ[j]+apronZ[j+1])/2;
    if(b<145)return approachHeight((plantX[i]+plantX[i+1])/2,b);
    return plantHeight(i,locate(plantZ,b));
  }
  function ground([a,b],wide=false){
    if(wide==="summit"&&b<=145)
      return a< -85||a>305||b< -1255?null:approachHeight(a,b);
    if(wide==="canyon"||wide==="summit"){
      if(a<canyonArea.x||a>(wide==="summit"?leftEdge(b):305)||b<canyonArea.y||b>newEnd)return null;
      if(wide==="summit")return plantHeight(locate(plantX,a),locate(plantZ,b));
      return gorgeHeight(locate(flankX,a),locate(canyonZ,b));
    }
    const r=wide==="extended"?extended:wide?expanded:area;
    if(a<r.x||a>r.x+r.w||b<r.y||b>r.y+r.h)return null;
    if(r===extended)return h(locate(flankX,a),locate(summitZ,b));
    return h(locate(wide?wideX:x,a),locate(wide?longZ:z,b));
  }
  // Render once. Contours interpolate between cell centres only for display.
  // The pointer reads the exact native cell, including its stepped edges.
  function terrain(southUp=false,wide=false){
    return render(southUp,wide?expanded:area,wide?wideX:x,wide?longZ:z);
  }
  function render(southUp,area,x,z,height=h){
    if(typeof document==="undefined")return null;
    const bitmap=document.createElement("canvas"),k=area===summitArea?3:5;
    bitmap.width=area.w*k;bitmap.height=area.h*k;
    const ctx=bitmap.getContext("2d");
    ctx.scale(k,k);ctx.translate(-area.x,-area.y);
    if(area===summitArea){
      ctx.beginPath();ctx.moveTo(area.x,area.y);ctx.lineTo(leftEdge(551),area.y);
      ctx.lineTo(leftEdge(551),551);ctx.lineTo(leftEdge(615),615);
      ctx.lineTo(leftEdge(newEnd),newEnd);ctx.lineTo(area.x,newEnd);ctx.closePath();ctx.clip();
    }
    const centres=axis=>axis.slice(1).map((v,i)=>(axis[i]+v)/2);
    const xs=centres(x),zs=centres(z);
    const marks=[];
    for(let j=0;j<zs.length;j++)for(let i=0;i<xs.length;i++){
      const t=height(i,j)/1200;
      ctx.fillStyle="rgb("+[203+44*t,213+36*t,220+27*t].join(",")+")";
      ctx.fillRect(x[i]-.15,z[j]-.15,x[i+1]-x[i]+.3,z[j+1]-z[j]+.3);
    }
    for(let j=1;j<zs.length;j++)for(let i=1;i<xs.length;i++){
      const cell=[[xs[i-1],zs[j-1],height(i-1,j-1)],[xs[i],zs[j-1],height(i,j-1)],
        [xs[i],zs[j],height(i,j)],[xs[i-1],zs[j],height(i-1,j)]];
      const levels=cell.map(p=>p[2]);
      const top=Math.max(...levels);
      for(let y=Math.ceil(Math.min(...levels)/25)*25;y<top;y+=25){
        const hits=[];
        for(let m=0;m<4;m++){
          const a=cell[m],b=cell[(m+1)%4];
          if((a[2]>y)===(b[2]>y))continue;
          const t=(y-a[2])/(b[2]-a[2]);
          hits.push([a[0]+t*(b[0]-a[0]),a[1]+t*(b[1]-a[1])]);
        }
        if(hits.length===4 && (levels.reduce((a,b)=>a+b)/4>y)!==(levels[0]>y))hits.push(hits.shift());
        ctx.beginPath();ctx.lineCap="round";
        ctx.lineWidth=y%100===0?.55:.28;
        ctx.strokeStyle=y%100===0?"#89999f":"#a8b7ba";
        for(let n=0;n<hits.length;n+=2){ctx.moveTo(...hits[n]);ctx.lineTo(...hits[n+1])}
        ctx.stroke();
        if(y%100===0&&hits.length){
          const [a,b]=hits[0];
          if((a<area.x+39||a>area.x+area.w-28)&&a>area.x+13&&a<area.x+area.w-13&&b>area.y+10&&b<area.y+area.h-10&&
              marks.every(([u,v])=>Math.abs(u-a)>37||Math.abs(v-b)>29))marks.push([a,b,y]);
        }
      }
    }
    ctx.font="7px monospace";
    ctx.textAlign="center";ctx.textBaseline="middle";
    ctx.strokeStyle="#f4f7f7";ctx.lineWidth=2;ctx.fillStyle="#52656c";
    for(const [a,b,y] of marks){
      ctx.save();ctx.translate(a,b);
      if(southUp)ctx.rotate(Math.PI);
      ctx.strokeText(y,0,0);ctx.fillText(y,0,0);ctx.restore();
    }
    return bitmap.toDataURL();
  }
  // Current depot plan from games/bittitan/olympus_*.inc. Use centre,
  // width and depth in metres as in Port::deck. Equipment is simplified.
  const sites=[
    ["C","Railhead",104,-145,560,44,172,-143],
    ["E","Brake House",96,-60,804,50,156,-69],
    ["B","Launch Cradle",101,-24,1050,54,170,-17],
    ["R","Dispatch",96,55,1110.25],
    ["A","Tank Farm",96,208,1134.25,50,142,207],
    ["D","Cold Plant",96,368,1165.25,48,144,368]
  ];
  function drawing(){
    const objects=[];
    function pad(site,name,a,b,w,d,kind="deck",type="rectangle"){
      const color={deck:"#37454e",plant:"#205f8c",supply:"#167462",lift:"#bd5426",zone:"#205f8c"}[kind];
      objects.push({id:"station-"+objects.length,type,p:[[a-w/2,b-d/2],[a+w/2,b+d/2]],
        name,color,size:10,site,kind});
    }
    pad("C","Railhead",108,-149,128,32);
    pad("C","Track bed",108,-167,128,4);
    pad("C","Receiving apron",132,-116.5,28,33);
    pad("C","Lift link",149,-116.5,6,33);
    for(const a of [60,82.5,105,130])pad("C",a===130?"Locomotive":"Rail car",a,-156,a===130?26:21,8,"plant");
    pad("E","Brake House",103,-60,106,24);
    pad("E","Loading platform",129,-80,46,16);
    pad("E","West catwalk",115,-97,18,18);
    pad("E","East catwalk",146,-97,12,18);
    pad("E","Crosswalk",129,-110,46,8);
    for(const a of [62,81])pad("E","Winding drum",a,-58,13,10,"plant");
    pad("E","Carrier gantry",128,-57,25,12,"supply");
    pad("B","Launch deck",112,-22,116,52);
    pad("B","Hoist bridge",162,-72,16,48);
    pad("B","Pressure shed",67,-26,18,14,"plant");
    pad("B","Second Shift",87,-65,21.4,21.4,"lift","ellipse");
    for(const a of [69,105])pad("B","Launch tower",a,-56,10,10,"lift");
    for(const a of [160,176])pad("CEB","Hoist shaft",a,-124,15,16,"lift");
    pad("CEB","Shared lift landing",168,-106,32,20);
    for(let i=0;i<4;i++){
      pad("BR","Switchback "+(i+1),138,-3+i*6,36,6);
      if(i<3)pad("BR","Landing",i===1?117:159,i*6,6,12);
    }
    pad("R","Rim road",60,16,120,12);
    pad("R","Rim turn",114,5,12,10);
    pad("R","South approach",96,32,14,20);
    pad("R","Dispatch apron",96,55,42,26);
    for(const a of [82,110])pad("R","Control booth",a,55,14,24,"plant");
    pad("R","Inland approach",96,83,14,30);
    pad("RA","Tank Farm incline",96,138,14,80);
    pad("A","Storage terrace",96,208,92,60);
    for(const b of [193,222])pad("A","Oxygen tank",68,b,23,23,"plant","ellipse");
    for(const a of [116,132])pad("A","Methane tank",a,208,12,42,"supply");
    pad("AD","Cold Plant incline",96,288,14,100);
    pad("D","Compressor yard",96,368,96,60);
    pad("D","Central hall",96,368,28,34,"plant");
    for(const a of [65,127])for(const b of [352,384])pad("D","Condenser bank",a,b,20,20,"supply");
    for(const [id,name,a,b,y,west,east,lane] of sites){
      if(id!=="R"){
        for(const edge of [west-12,east+12])pad(id,name+" berth",edge,lane,24,18);
        pad(id,name+" capture",a,b,24,24,"zone","ellipse");
      }
    }
    return objects;
  }
  let previous,uncut,bridge;
  return {ground,sites,drawing,portalShift,base:{...area,src:terrain()},uphill:{...area,src:terrain(true)},
    get assault(){return previous??={...expanded,src:terrain(true,true)}},
    get extended(){return uncut??={...extended,src:render(true,extended,flankX,summitZ)}},
    get canyon(){return bridge??={...canyonArea,src:render(true,canyonArea,flankX,canyonZ,gorgeHeight)}},
    summit:{...summitArea,src:render(true,summitArea,plantX,apronZ,apronHeight)}};
})();
