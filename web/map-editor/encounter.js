"use strict";

// A local balance preview. Actors and damage never mutate the saved drawing.
const encounter=(()=>{
  const priority=.85;
  const live=u=>u.hp>0;
  function target(actor,units,roll){
    const enemies=units.filter(u=>live(u)&&u.team!==actor.team);
    const machines=enemies.filter(u=>!u.squad);
    if(actor.squad&&!machines.length)return null;
    const ground=enemies.find(u=>u.squad);
    if(!actor.squad&&ground&&(!machines.length||roll>=priority))return ground;
    // Focus the most damaged machine. Squads can help finish it off.
    return machines.reduce((best,u)=>!best||u.hp<best.hp?u:best,null);
  }
  function start(objects){
    const units=objects.filter(o=>o.encounter==="breach"&&environment.active(o)).map(o=>{
      const max=o.type==="gunship"?920:100;
      return {id:o.id,team:o.team,type:o.type,max,hp:max,p:o.p[0],path:o.p};
    });
    // Proxy squads fight on the approach, never at the spawn pads.
    for(const [team,p] of [["Earth",[83,103]],["Resistance",[116,139]]]){
      units.push({team,p,squad:true,hp:100,max:100,returnAt:0});
    }
    return {units,tick:0,shots:[]};
  }
  function step(state,support){
    state.tick++;
    state.shots=[];
    for(const u of state.units){
      if(!live(u)&&u.squad&&state.tick>=u.returnAt)u.hp=u.max;
      if(live(u)&&u.type==="gunship"){
        const t=(1-Math.cos(state.tick*Math.PI/12))/2;
        u.p=u.path[0].map((a,i)=>a+(u.path[1][i]-a)*t);
      }
    }
    // Staggered, repeatable rolls allow side-by-side comparisons of support.
    // Resolve a volley together so array order cannot give either side priority.
    state.units.forEach((u,i)=>{
      if(!live(u)||(u.squad&&!support[u.team]))return;
      const enemy=target(u,state.units,((state.tick*37+i*23)%100)/100);
      if(!enemy)return;
      const damage=u.squad?27:u.type==="gunship"?38:8;
      state.shots.push({from:u,to:enemy,damage});
    });
    for(const shot of state.shots){
      const u=shot.to;
      u.hp=Math.max(0,u.hp-shot.damage);
      if(u.squad&&!live(u))u.returnAt=state.tick+5;
    }
  }
  function summary(state){
    const alive=state.units.filter(live);
    const battery=alive.filter(u=>u.type==="turret").length;
    const ship=alive.find(u=>u.type==="gunship");
    const health=ship?Math.ceil(100*ship.hp/ship.max):0;
    const status=battery&&ship?"Machines primarily target each other.":battery?"Battery targets Earth troops.":ship?"Gunship targets Resistance troops.":"Both forces lost their machines.";
    return {battery,health,status};
  }
  return {start,step,summary,priority};
})();
