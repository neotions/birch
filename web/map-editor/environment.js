"use strict";

// Top-down preview only. Treat solid footprints as full-height cover and
// vent plumes as opaque to targeting. The range handle remains unobstructed.
const environment=(()=>{
  const types=["turret","gunship","shutter","vent"];
  const isDevice=o=>types.includes(o?.type);
  const active=o=>o.active??(o.type==="turret"||o.type==="gunship");
  const degrees=o=>o.arc??44;
  const create=(type,name,site,start,end,arc)=>({
    id:crypto.randomUUID(),name,type,site,p:[start,end],size:10,
    color:{turret:"#bd5426",gunship:"#205f8c",shutter:"#205f8c",vent:"#167462"}[type],
    ...(type==="turret"?{arc:arc??44}:{})
  });
  function olympus(){
    // Fixed ground sectors leave Earth staging clear. Air fire tracks the ship.
    const battery=[[25,95,19],[42,82,19],[65,101,19],[78,110,19],
      [146,110,0],[165,98,-19],[184,85,-19],[201,101,-19]];
    return [
      create("turret","Central turret","01",[52,-943],[13,-1022]),
      create("turret","East turret","01",[118,-976],[80,-1034]),
      create("turret","Siding turret","02",[168,-354],[98,-383],30),
      create("shutter","Rail shutter","02",[128,-379],[122,-364]),
      ...battery.map(([x,z,dx],i)=>({
        ...create("turret","Cliff battery "+(i+1),"03",[x,z],[x+dx,z-24],32),
        encounter:"breach",team:"Resistance"
      })),
      {...create("gunship","Earth gunship","03",[51,63],[170,76]),encounter:"breach",team:"Earth"},
      create("vent","Pump purge","03",[112,198],[122,198]),
      create("turret","Span turret","sky",[121,530],[109,470],28),
      create("shutter","Deck shutter","sky",[102,494],[115,494]),
      create("turret","Gantry turret","04",[200,664],[165,639],38),
      create("vent","Coupling purge","04",[190,654],[199,654]),
      create("turret","Entry turret","05",[114,852],[114,805],26),
      create("vent","Intake purge","05",[114,835],[124,835])
    ];
  }

  const solid=new Set(["plant","wagon","rock","supply","shuttle","gate"]);
  const prepare=objects=>{
    const segments=[],clouds=[];
    for(const o of objects){
      if(o.type==="vent"&&active(o)){
        const [[x,y],[a,b]]=o.p;
        clouds.push([x,y,Math.hypot(x-a,y-b)]);
      }else if(o.type==="shutter"&&active(o)){
        segments.push(o.p);
      }else if(solid.has(o.kind)){
        let points=o.p;
        if(o.type==="rectangle"||o.type==="ellipse"){
          const [[x,y],[a,b]]=o.p;
          points=o.type==="rectangle"?[[x,y],[a,y],[a,b],[x,b]]:
            Array.from({length:24},(_,i)=>[(x+a+(a-x)*Math.cos(i*Math.PI/12))/2,
              (y+b+(b-y)*Math.sin(i*Math.PI/12))/2]);
        }
        for(let i=0;i<points.length;i++)segments.push([points[i],points[(i+1)%points.length]]);
      }
    }
    return {segments,clouds};
  };

  function sector(o,{segments,clouds}){
    if(!active(o))return [];
    const [[x,y],[a,b]]=o.p;
    const range=Math.hypot(a-x,b-y),aim=Math.atan2(b-y,a-x);
    const steps=Math.ceil(degrees(o)*2);
    const points=[[x,y]];
    for(let i=0;i<=steps;i++){
      const angle=aim+(i/steps-.5)*degrees(o)*Math.PI/180;
      const dx=Math.cos(angle),dy=Math.sin(angle);
      let reach=range;
      for(const [[u,v],[r,s]] of segments){
        const ex=r-u,ey=s-v,det=dx*ey-dy*ex;
        if(Math.abs(det)<1e-8)continue;
        const t=((u-x)*ey-(v-y)*ex)/det;
        const f=((u-x)*dy-(v-y)*dx)/det;
        if(f>=0&&f<=1&&t>=0&&t<reach)reach=t;
      }
      for(const [cx,cy,r] of clouds){
        const along=(cx-x)*dx+(cy-y)*dy,across=(cx-x)*dy-(cy-y)*dx;
        if(Math.abs(across)>r)continue;
        const half=Math.sqrt(r*r-across*across);
        if(along+half>=0)reach=Math.min(reach,Math.max(0,along-half));
      }
      points.push([x+dx*reach,y+dy*reach]);
    }
    return points;
  }
  return {types,isDevice,create,olympus,active,degrees,prepare,sector};
})();
