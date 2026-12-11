// Original Dangerous Cavern wand releases, generated as 48 kHz mono PCM.
// Soft resonances, no noise, distortion, feedback, or repeated transients.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

const out = path.join(path.dirname(fileURLToPath(import.meta.url)), '../games/dangerous_cavern/audio');
const rate = 48000;
const tau = 2*Math.PI;
const smooth = x => { x = Math.max(0, Math.min(1, x)); return x*x*(3-2*x); };
const voice = (t, onset, attack, decay, start, stop, glide, phase = 0) => {
    const age = t-onset;
    if (age <= 0) return 0;
    const turns = stop*age + (start-stop)*glide*(-Math.expm1(-age/glide));
    return smooth(age/attack)*Math.exp(-age/decay)*Math.sin(tau*turns + phase);
};

const cues = [
    // One round pulse that bends down, with a soft resonant trail.
    {name:'flux', seconds:.55, peak:.36, modes:[
        [0,.028,.082,243,106,.068,.81,0],
        [.004,.053,.102,384,182,.076,.30,.55],
        [.030,.075,.121,482,333,.125,.21,1.4],
        [.051,.092,.112,648,487,.105,.09,.91],
    ]},
    // A rounded lower body and overlapping glass modes, without a crack.
    {name:'ice', seconds:.58, peak:.31, modes:[
        [0,.028,.073,335,192,.067,.51,0],
        [.008,.053,.131,511,479,.093,.46,.3],
        [.021,.078,.120,723,684,.134,.27,1.7],
        [.042,.097,.125,977,870,.119,.15,.8],
    ]},
    // A slower low bloom; several falling modes give it weight without hiss.
    {name:'fire', seconds:.57, peak:.38, modes:[
        [0,.041,.101,176,81,.063,.77,0],
        [.003,.057,.133,262,134,.085,.42,1.4],
        [.016,.085,.122,349,197,.105,.31,.9],
        [.040,.089,.095,531,286,.142,.15,1.9],
    ]},
];

for (const {name, seconds, peak, modes} of cues) {
    const frames = Math.round(seconds*rate);
    const samples = new Float64Array(frames);
    let max = 0;
    for (let i=0; i<frames; ++i) {
        const t = i/rate;
        let x = 0;
        for (const [onset, attack, decay, start, stop, glide, gain, phase] of modes)
            x += gain*voice(t,onset,attack,decay,start,stop,glide,phase);
        // Smoothly close an already quiet tail to exactly zero.
        samples[i] = x*smooth((frames-1-i)/(.13*rate));
        max = Math.max(max, Math.abs(samples[i]));
    }
    const bytes = frames*2, wav = Buffer.alloc(44+bytes);
    wav.write('RIFF',0); wav.writeUInt32LE(36+bytes,4); wav.write('WAVEfmt ',8);
    wav.writeUInt32LE(16,16); wav.writeUInt16LE(1,20); wav.writeUInt16LE(1,22);
    wav.writeUInt32LE(rate,24); wav.writeUInt32LE(rate*2,28);
    wav.writeUInt16LE(2,32); wav.writeUInt16LE(16,34); wav.write('data',36); wav.writeUInt32LE(bytes,40);
    for (let i=0; i<frames; ++i)
        wav.writeInt16LE(Math.round(samples[i]*peak/max*32767),44+i*2);
    fs.writeFileSync(path.join(out,`wand-${name}.wav`),wav);
}