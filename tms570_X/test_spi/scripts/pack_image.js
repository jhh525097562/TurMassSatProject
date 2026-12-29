'use strict';

const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const bootPath = process.argv[2];
const appPath = process.argv[3];
if (!bootPath || !appPath || !process.argv[4] || !process.argv[5]) {
    throw new Error('Usage: node pack_image.js <TurMass.out> <app.out> <output-directory> <build.json>');
}
const outDir = path.resolve(process.argv[4]);
const build = JSON.parse(fs.readFileSync(process.argv[5], 'utf8').replace(/^\uFEFF/, ''));
const hex = n => '0x' + n.toString(16).toUpperCase().padStart(8, '0');
const sha256 = data => crypto.createHash('sha256').update(data).digest('hex');

function loadElf(file, first, last) {
    const data = fs.readFileSync(file);
    if (data.length < 52 || data.readUInt32BE(0) !== 0x7F454C46 ||
        data[4] !== 1 || data[5] !== 2 || data.readUInt16BE(16) !== 2 ||
        data.readUInt16BE(18) !== 40 || (data.readUInt32BE(36) & 0x00800000)) {
        throw new Error('Expected an executable ARM ELF32 BE32 image: ' + file);
    }
    const table = data.readUInt32BE(28), stride = data.readUInt16BE(42);
    const count = data.readUInt16BE(44), bytes = new Map(), segments = [];
    if (stride !== 32 || table + count * stride > data.length) throw new Error('Invalid ELF headers');
    for (let i = 0; i < count; i++) {
        const h = table + i * stride;
        if (data.readUInt32BE(h) !== 1) continue;
        const offset = data.readUInt32BE(h + 4), address = data.readUInt32BE(h + 12);
        const size = data.readUInt32BE(h + 16), memorySize = data.readUInt32BE(h + 20);
        if (!size) continue;
        if (size > memorySize || offset + size > data.length || address < first || address + size - 1 > last) {
            throw new Error('Invalid/out-of-range load segment: ' + file + ' ' + hex(address));
        }
        segments.push({ address: hex(address), size: hex(size) });
        // Keil scatterload initializers are inside PT_LOAD's file-backed bytes,
        // even when the corresponding section's run address is in RAM.
        for (let j = 0; j < size; j++) {
            const a = address + j, b = data[offset + j];
            if (bytes.has(a) && bytes.get(a) !== b) throw new Error('Conflicting ELF load bytes');
            bytes.set(a, b);
        }
    }
    if (!bytes.has(first)) throw new Error('Missing image start: ' + file);
    const addresses = Array.from(bytes.keys()).sort((a, b) => a - b);
    const image = Buffer.alloc(addresses[addresses.length - 1] - first + 1, 0xFF);
    for (const [a, b] of bytes) image[a - first] = b;
    return { file: path.resolve(file), sha256: sha256(data), image, segments, bytes };
}

function crc32(data) {
    let crc = 0xFFFFFFFF;
    for (const b of data) {
        crc ^= b;
        for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    }
    return (crc ^ 0xFFFFFFFF) >>> 0;
}

function record(type, address, bytes) {
    const body = Buffer.from([bytes.length, address >>> 8, address & 255, type, ...bytes]);
    const sum = body.reduce((a, b) => a + b, 0);
    return ':' + body.toString('hex').toUpperCase() + ((-sum) & 255).toString(16).toUpperCase().padStart(2, '0');
}

const boot = loadElf(bootPath, 0, 0x1FFFF);
const app = loadElf(appPath, 0x180000, 0x2FFFFF);
if (boot.sha256 !== '2c98204f743e08816fc5de5d0a19a330c74142be1394912341009afb93d6075f') {
    throw new Error('The supplied original TurMass.out has changed');
}
if (boot.image.length < 0xB28 || boot.image.readUInt32BE(0xB20) !== 0xE3A00706 ||
    boot.image.readUInt32BE(0xB24) !== 0xE12FFF30 ||
    app.image.readUInt32BE(0) !== 0xF10C00C0 || app.image.readUInt32BE(4) !== 0xEA000005) {
    throw new Error('The inspected boot-to-APP entry contract has changed');
}
const expected = new Map(), lines = [];
let upper = -1;
for (const [base, image] of [[0, boot.image], [0x180000, app.image]]) {
    for (let offset = 0; offset < image.length;) {
        const address = base + offset, nextUpper = address >>> 16;
        if (nextUpper !== upper) {
            upper = nextUpper;
            lines.push(record(4, 0, [upper >>> 8, upper & 255]));
        }
        const size = Math.min(16, image.length - offset, 0x10000 - (address & 0xFFFF));
        const bytes = image.subarray(offset, offset + size);
        lines.push(record(0, address & 0xFFFF, bytes));
        for (let j = 0; j < size; j++) {
            if (expected.has(address + j)) throw new Error('Boot/APP overlap');
            expected.set(address + j, bytes[j]);
        }
        offset += size;
    }
}
lines.push(':00000001FF');
fs.mkdirSync(outDir, { recursive: true });
const imagePath = path.join(outDir, 'turmass_boot_app_flash.hex');
fs.writeFileSync(imagePath, lines.join('\n') + '\n', 'ascii');

// Reparse the actual output and compare all programmed bytes before flashing.
let base = 0, checked = 0;
for (const line of fs.readFileSync(imagePath, 'ascii').trim().split(/\r?\n/)) {
    const b = Buffer.from(line.slice(1), 'hex'), size = b[0], type = b[3];
    if (b.length !== size + 5 || (b.reduce((a, v) => a + v, 0) & 255)) throw new Error('Invalid HEX record');
    if (type === 4) base = b.readUInt16BE(4) * 0x10000;
    else if (type === 0) {
        const address = base + b.readUInt16BE(1);
        for (let j = 0; j < size; j++) {
            if (expected.get(address + j) !== b[4 + j]) throw new Error('HEX roundtrip mismatch');
            expected.delete(address + j); checked++;
        }
    } else if (type !== 1) throw new Error('Unexpected HEX record type');
}
if (expected.size) throw new Error('Missing HEX data');
fs.writeFileSync(path.join(outDir, 'boot.bin'), boot.image);
fs.writeFileSync(path.join(outDir, 'app.bin'), app.image);
fs.copyFileSync(appPath, path.join(outDir, 'app.out'));
const manifest = {
    created: new Date().toISOString(), appBuild: build,
    boot: { file: boot.file, elfSha256: boot.sha256, loadSegments: boot.segments,
        base: hex(0), size: hex(boot.image.length), crc32: hex(crc32(boot.image)) },
    app: { file: app.file, elfSha256: app.sha256, loadSegments: app.segments,
        base: hex(0x180000), size: hex(app.image.length), crc32: hex(crc32(app.image)) },
    image: imagePath, imageSha256: sha256(fs.readFileSync(imagePath)), verifiedBytes: checked,
    packaging: 'ELF PT_LOAD file bytes, gaps FF, no RAM/BSS/ECC/Bank7 records; programmer generates ECC'
};
fs.writeFileSync(path.join(outDir, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n');
console.log(JSON.stringify({variant: build.variant, app: manifest.app, imageSha256: manifest.imageSha256,
    verifiedBytes: checked}, null, 2));
