// Original Dangerous Cavern nocturnes. Render at the mixer's native score format.
// Town answers D E F# E / C# B A. Woods leaves the D E A call hanging.
const fs = require('fs');
const rate = 24000, tau=2*Math.PI;
for(const town of [true,false]){
    const bar = town?3.75:6, samples=rate*bar*32;
    const L=new Float32Array(samples),R=new Float32Array(samples);
    function play(note,time,dur,amp,pan,voice){
        const start=Math.round(time*rate), f=tau*440*2**((note-69)/12);
        for(let i=0;i<dur*rate;i++){
            const t=i/rate, p=f*t+.024*Math.sin(tau*4.6*t), u=t/dur;
            let v;
            if(voice===0) v=(Math.sin(p)+.28*Math.sin(2.005*p)*Math.exp(-4*t)+.12*Math.sin(3.01*p))*
                Math.exp(-5*u)*Math.min(1,t*95);
            else if(voice===1) v=(Math.sin(p)+.42*Math.sin(p*1.002)+.16*Math.sin(p*2.001))*
                Math.sin(Math.PI*u)**1.6;
            else v=(Math.sin(p)+.13*Math.sin(3*p)+.07*Math.sin(p*2))*Math.sin(Math.PI*u)**.6;
            const j=(i+start)%samples;
            v*=amp*Math.min(1,(dur-t)*14);
            L[j]+=v*(1-pan); R[j]+=v*(1+pan);
        }
    }
    const chords=town?[[38,57,62,66],[45,57,61,64],[47,54,62,66],[43,55,59,62],
                        [42,57,61,66],[43,59,62,69],[40,55,59,64],[45,55,61,64]]:
                       [[38,50,57,64],[43,55,59,62],[47,54,57,62],[45,52,59,62],
                        [40,52,59,66],[43,55,62,69],[35,54,59,64],[38,50,57,62]];
    const melody=town?[[74,76,78,76],[73,0,71,69],[66,69,73,74],[71,69,66,0],
                       [69,73,76,78],[79,0,78,74],[71,76,78,76],[73,71,69,0]]:
                      [[62,64,0,69],[74,0,76,0],[66,0,0,62],[59,0,64,0],
                       [0,71,78,0],[74,0,69,0],[66,64,0,59],[62,0,0,0]];
    for(let i=0;i<32;i++){
        const part=i>>3, k=i%8, chord=chords[k], t=i*bar;
        play(chord[0],t-.15+samples/rate,bar*1.35,.112,0,1);
        for(let j=1;j<=3;j++)play(chord[j],t+j*.087,bar*1.42,.039,j*.26-.52,1);
        if(town)for(let j=0;j<6;j++)play(chord[[1,2,3,1,3,2][j]],t+j*bar/6+.03,1.95,.063-j*.004,-.32,0);
        else play(chord[2]+12,t+bar*.67,3.2,.057,.52,0);
        melody[k].forEach((n,j)=>{
            if(!n||(part===3 && j%2))return;
            const at=t+bar*[0,.31,.5,.74][j];
            if(part===1 && j===2)n=chord[3]+12;
            play(n-(part===1?12:0),at,bar*(town?.41:.55),.106,.09,part===0&&town?0:2);
            if(part===2||part===3)play(chord[1+j%3]+12,at+.31,2.5,.052,-.46,0);
        });
    }
    const wav=Buffer.alloc(44+samples*4);
    wav.write('RIFF');wav.writeUInt32LE(wav.length-8,4);wav.write('WAVEfmt ',8);
    wav.writeUInt32LE(16,16);wav.writeUInt16LE(1,20);wav.writeUInt16LE(2,22);
    wav.writeUInt32LE(rate,24);wav.writeUInt32LE(rate*4,28);wav.writeUInt16LE(4,32);
    wav.writeUInt16LE(16,34);wav.write('data',36);wav.writeUInt32LE(samples*4,40);
    for(let i=0;i<samples;i++)for(const c of [0,1]){
        let v=0;
        for(let j=0;j<7;j++)v+=(c^(j%2)?L:R)[(i+samples-j*(town?8333:12893))%samples]*(town?.35:.48)**j;
        wav.writeInt16LE(Math.round(31600*Math.tanh(v*1.19)),44+i*4+c*2);
    }
    fs.writeFileSync('games/dangerous_cavern/audio/music-'+(town?'town':'woods')+'-night.wav',wav);
}
