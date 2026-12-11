// Cavern wand foley: shaped noise, impulses and reflections, no pitched synth notes.
// Render deterministic mono WAVs: node synthesize_wands.cjs
const fs = require('fs');
const path = require('path');
const rate = 48000;
const names = ['flux','ice','fire'];
const duration = [.34,.30,.39];
const targets = [.43,.42,.45];
const a = hz => 1-Math.exp(-2*Math.PI*hz/rate);
const E = (t,d) => t < 0 ? 0 : Math.exp(-t/d);
const h = (t, rise, fall) => t < 0 ? 0 : (1-Math.exp(-t/rise))*Math.exp(-t/fall);
for (const [index,name] of names.entries()) {
    let seed=0x95aa539d+index*0x532, low=0,mid=0,high=0,edge=0,burstAir=0;
    const noise=()=>{seed=(Math.imul(seed,1664525)+1013904223)>>>0; return seed/2147483648-1;};
    const f=new Float32Array(Math.round(rate*duration[index]));
    const jitter=Array.from({length:16},(_,k)=>({t:.013+.012*k+.007*(1+noise()),gain:.40+.34*noise()}));
    const fractures=[{t:0,g:1},{t:.009,g:.56},{t:.022,g:.52},{t:.039,g:.30},{t:.082,g:.17},{t:.123,g:.09}];
    for(let i=0;i<f.length;i++){
        const t=i/rate,n=noise();
        low+=a(280)*(n-low);mid+=a(1250)*(n-mid);high+=a(4450)*(n-high);edge+=a(8150)*(n-edge);
        burstAir+=a(370)*(noise()-burstAir);
        const knock=(.92*low+.35*burstAir)*h(t,.0017,.040);
        const scrape=high-mid, hiss=edge-high, midAir=mid-low;
        let s=0;
        if(name==='flux'){
            // Soft vacuum sip then a dense, low pop and angled dry rush.
            const suction=(.25*midAir+.48*low)*h(t,.011,.046);
            const displacement=(1.39*low+.54*midAir)*h(t-.018,.0010,.041);
            const roll=(.86*midAir+.11*scrape)*h(t-.028,.006,.063);
            s=.68*knock+suction+displacement+roll;
        } else if(name==='ice'){
            let brittle=0;
            for(const {t:at,g} of fractures)
                brittle+=g*h(t-at,.00047,.0038+(.002*g));
            // Dry layered glass flakes, not a bell. The low thud keeps it grounded.
            const chip=(.67*scrape+.38*hiss+.46*midAir)*brittle;
            const shardAir=(.49*scrape+.15*hiss)*h(t-.006,.0025,.048);
            s=1.55*chip+.56*knock+shardAir;
        } else {
            let grains=0;
            for(const {t:at,gain} of jitter)grains+=gain*h(t-at,.001,.0084);
            // Pressure and dry fire crackle, with grains that die off instead of ringing.
            const ignite=(1.22*low+.66*midAir)*h(t-.011,.003,.085);
            const brush=(.43*scrape+.18*hiss)*h(t,.009,.078);
            const grit=(.64*midAir+.68*scrape+.18*hiss)*grains*(1-t/duration[index]);
            s=1.17*knock+ignite+brush+grit;
        }
        f[i]=s*Math.min(1,t/.0018)*Math.min(1,(duration[index]-t)/.045);
    }
    // Quiet reflections put the sound in a space without a metallic reverb tail.
    const taps=[[.012,.15],[.027,.09],[.052,.06]].map(([t,g])=>[Math.floor(rate*t),g]);
    const y=f.map((v,i)=>v+taps.reduce((s,[n,g])=>s+(i<n?0:f[i-n]*g),0));
    let peak=0,sum=0;
    for(const s of y){peak=Math.max(peak,Math.abs(s));sum+=s*s;}
    const pcm=Buffer.alloc(44+y.length*2);
    pcm.write('RIFF');pcm.writeUInt32LE(pcm.length-8,4);pcm.write('WAVEfmt ',8);pcm.writeUInt32LE(16,16);
    pcm.writeUInt16LE(1,20);pcm.writeUInt16LE(1,22);pcm.writeUInt32LE(rate,24);
    pcm.writeUInt32LE(rate*2,28);pcm.writeUInt16LE(2,32);pcm.writeUInt16LE(16,34);pcm.write('data',36);
    pcm.writeUInt32LE(y.length*2,40);
    y.forEach((value,i)=>pcm.writeInt16LE(Math.round(32767*targets[index]*value/peak),44+i*2));
    fs.writeFileSync(path.join(__dirname,'wand-'+name+'.wav'),pcm);
    console.log(name+' '+duration[index]+' s, '+(20*Math.log10(targets[index])).toFixed(1)+' dBFS peak, '+
       (10*Math.log10(sum/y.length)+20*Math.log10(targets[index]/peak)).toFixed(1)+' dBFS RMS');
}