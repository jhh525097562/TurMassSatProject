'use strict';

// One-time import from the parent project. Normal builds use only test_spi.
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const root = path.resolve(__dirname, '..');
const parent = path.dirname(root);
const sha = b => crypto.createHash('sha256').update(b).digest('hex');
const sources = [
    'sys_intvecs.asm', 'sys_core.asm', 'sys_mpu.asm', 'sys_pmu.asm', 'dabort.asm',
    'sys_startup.c', 'system.c', 'sys_selftest.c', 'errata_SSWF021_45.c',
    'emif.c', 'pinmux.c', 'sys_vim.c', 'sys_phantom.c', 'esm.c'
];
const records = [];
function copy(from, to) {
    const src = path.join(parent, from), dst = path.join(root, to);
    const bytes = fs.readFileSync(src);
    fs.mkdirSync(path.dirname(dst), {recursive: true});
    if (fs.existsSync(dst) && sha(fs.readFileSync(dst)) !== sha(bytes)) {
        throw new Error('Refusing to replace a changed imported file: ' + dst);
    }
    fs.copyFileSync(src, dst);
    records.push({source: from.replace(/\\/g, '/'), file: to, bytes: bytes.length, sha256: sha(bytes)});
}
for (const name of sources) copy('source/' + name, 'firmware/hal/source/' + name);
copy('source/sys_link.cmd', 'firmware/hal/sys_link.cmd');
for (const name of fs.readdirSync(path.join(parent, 'include')).sort()) {
    if (name.endsWith('.h')) copy('include/' + name, 'firmware/hal/include/' + name);
}
copy('targetConfigs/TMS570LS3137.ccxml', 'target/TMS570LS3137.ccxml');
copy('tools/fpga_jtool_tester/jtool.dll', 'vendor/jtool/jtool.dll');
copy('tools/fpga_jtool_tester/jtool.h', 'vendor/jtool/jtool.h');
copy('\u53c2\u8003\u4ee3\u7801/ti_bootloader_ls31_boot_at_0x180000/ti_bootloader_ls31_boot_at_0x180000/ti_bootloader_ls31/\u5176\u4ed6\u5de5\u7a0b/boot/TurMass.out', 'boot/TurMass.out');
copy('scripts/build-turmass-test-image.js', 'scripts/pack_image.js');
for (const name of ['app.out', 'app.bin', 'boot.bin', 'manifest.json', 'turmass_boot_app_flash.hex']) {
    copy('combined/spi_usb_bench_20261014/fixed/' + name, 'previous/' + name);
}
fs.writeFileSync(path.join(root, 'vendor/imports.json'), JSON.stringify({
    created: new Date().toISOString(), description: 'Original source hashes at import, before local test_spi adaptations',
    sources, files: records
}, null, 2) + '\n');
console.log('Imported ' + records.length + ' files into ' + root);
