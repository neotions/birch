// Optional art export only. Run with Node and sharp 0.35.5. The game embeds the finished ICO.
// node games/bittitan/art/export-ares.cjs [directory for transparent PNGs]
const fs = require('node:fs');
const path = require('node:path');
const sharp = require('sharp');

// Ares fills the left square of the SVG. At the two smallest sizes, draw on the pixel
// grid so the three lights and six barrel ends don't average into the surrounding steel.
const palette = {
    '.': '00000000', k: '101726ff', g: '465d74ff', s: '95aab7ff', w: 'edf9f7ff',
    r: 'f3431dff', d: '962129ff', o: 'ff7c39ff', a: 'ffb11cff', y: 'fff78cff',
};
const pixels = {
    16: [
        '...kkkk..kkkk...',
        '.kkwwookkwwwgkk.',
        'kwwkoooowwwggdk.',
        'ksrrrrrrssgdddk.',
        'krrkkkkkrrddddk.',
        'kykyyyyyrrddook.',
        'kdkkkkkkyyooordk',
        '.kgsgggkggkaardk',
        '.kkskkkssddkrddk',
        'krkkkswkgkdkrddk',
        'kkrrskksgdkkdkk.',
        '.kdkkswkkrrkk...',
        '.kgskkkkdkggk...',
        'korrrdk.kkssokk.',
        'kddkkk..korrrdk.',
        '.kk.....kkkkkkk.',
    ],
    24: [
        '....kkkkkk.....kkkk.....',
        '..kkwwwwookkkkkwwwskkk..',
        '.kwwwwwooooookwwwwwggkk.',
        'kwwwwooorrrookwwwgggddk.',
        'ksssooooorrrsssgggddddk.',
        'krrkrrrrrrrrrrrdddddddk.',
        'krrkkkkkkkkkrrrdddddddk.',
        'kaakyyyyyyykrrrrdddddkk.',
        'kyykaaaaaaakayykddooorkk',
        'kddkgggggggkayykookkrddk',
        '.kkkkkkkkkkkkggkkaakrrdk',
        '.kgksgkrkkgsssgdkaakrrdk',
        '.kskggkkgsssggddkggkrddk',
        'krdkskkgkgkkgggdkggkdddk',
        'kkkrrkkskwkkgggdkdkkddkk',
        '.krrrkwkkkskggdkrrdkkk..',
        '..kddkkskwkkddkrrrdk....',
        '..ksgkkkkkkkddkrrdk.....',
        '.kksssgkkkkkkkgsggkk....',
        '.korrrrdk....kgssggkk...',
        '.krrrddkk..kkoosssgddk..',
        '.kkkkkk....krrrroorddk..',
        '...........krrrddddkk...',
        '............kkkkkkk.....',
    ],
};

function icon(mark, size) {
    if (!pixels[size])
        return sharp(mark).resize(size).png().toBuffer();
    const rows = pixels[size];
    if (rows.length !== size || rows.some(row => row.length !== size))
        throw new Error('Invalid Ares pixel grid');
    const rgba = Buffer.from([...rows.join('')].map(key => palette[key]).join(''), 'hex');
    return sharp(rgba, {raw: {width: size, height: size, channels: 4}}).png().toBuffer();
}

async function exportAres() {
    const logo = await sharp(path.join(__dirname, 'bittitan-ares.svg')).png().toBuffer();
    const {height} = await sharp(logo).metadata();
    const mark = await sharp(logo).extract({left: 0, top: 0, width: height, height}).png().toBuffer();

    const sizes = [16, 24, 32, 48, 64, 128, 256];
    const images = await Promise.all(sizes.map(size => icon(mark, size)));
    // ICONDIR followed by one ICONDIRENTRY per PNG. A zero dimension encodes 256.
    const directory = Buffer.alloc(6 + images.length * 16);
    directory.writeUInt16LE(1, 2);
    directory.writeUInt16LE(images.length, 4);
    let offset = directory.length;
    images.forEach((image, i) => {
        const at = 6 + i * 16;
        directory[at] = directory[at + 1] = sizes[i] % 256;
        directory.writeUInt16LE(1, at + 4);
        directory.writeUInt16LE(32, at + 6);
        directory.writeUInt32LE(image.length, at + 8);
        directory.writeUInt32LE(offset, at + 12);
        offset += image.length;
    });
    fs.writeFileSync(path.join(__dirname, 'ares.ico'), Buffer.concat([directory, ...images]));
    const out = process.argv[2];
    if (out) {
        fs.mkdirSync(out, {recursive: true});
        fs.writeFileSync(path.join(out, 'bittitan-ares.png'), logo);
        fs.writeFileSync(path.join(out, 'ares.png'), mark);
    }
}

exportAres();
