'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const assert = require('assert/strict');
const root = path.resolve(__dirname, '..');
const read = p => fs.readFileSync(path.join(root, p));
const json = p => JSON.parse(read(p).toString('utf8').replace(/^\uFEFF/, ''));
const sha = b => crypto.createHash('sha256').update(b).digest('hex');
const roles = {default:0, bench:1, slave_lin:1, master_legacy:0};
const selected = process.argv.length > 2 ? process.argv.slice(2) : ['default', 'bench'];
const variants = [];
for (const name of selected) {
    assert(Object.hasOwn(roles, name), 'Unknown variant: ' + name);
    const slave = roles[name];
    const dir = 'images/' + name + '/', m = json(dir + 'manifest.json');
    assert.equal(m.appBuild.variant, name); assert.equal(m.appBuild.spi2Slave, slave);
    assert.equal(m.appBuild.uart, 'LIN_UART', name + ': rebuild required for LIN metadata');
    assert.equal(m.appBuild.uartPeripheral, 'scilinREG');
    assert.equal(m.appBuild.uartBaud, 115200); assert.equal(m.appBuild.uartFormat, '8N1');
    assert(!Object.hasOwn(m.appBuild, 'uartLegacy'), 'Historical UART metadata requires a rebuild');
    for (const flags of [m.appBuild.compileFlags, m.appBuild.linkFlags]) {
        assert(flags.includes('--define=TEST_SPI_SPI2_SLAVE=' + slave));
        assert(!flags.some(flag => flag.includes('TEST_SPI_UART_LEGACY')));
    }
    assert.deepEqual(json(dir + 'build.json'), m.appBuild);
    assert.equal(sha(read(dir + 'app.out')), m.app.elfSha256);
    assert.equal(sha(read(dir + 'turmass_boot_app_flash.hex')), m.imageSha256);
    for (const input of m.appBuild.inputs) assert.equal(sha(read(input.file)), input.sha256, input.file);
    const elf = read(dir + 'app.out');
    assert.equal(elf.readUInt32BE(0), 0x7F454C46); assert.equal(elf[4],1); assert.equal(elf[5],2);
    assert.equal(elf.readUInt32BE(36) & 0x00800000, 0);
    const app = read(dir + 'app.bin');
    assert.equal(app.readUInt32BE(0), 0xF10C00C0); assert.equal(app.readUInt32BE(4), 0xEA000005);
    assert.equal(app.length, Number(m.app.size));
    const map = read(dir + 'app.map').toString('ascii');
    const ram = /^\s+RAM\s+08001500\s+0003eb00\s+([0-9a-f]+)\s+([0-9a-f]+)/m.exec(map);
    assert(ram); assert.equal(parseInt(ram[1],16) + parseInt(ram[2],16), 0x3EB00);
    assert(parseInt(ram[2],16) >= 0xA000, 'Insufficient RAM margin');
    assert(/^\s+SDRAM_TK8710\s+80000000\s+007f0000\s+00000000/m.test(map));
    variants.push({name,spi2Slave:slave,uart:m.appBuild.uart,uartPeripheral:m.appBuild.uartPeripheral,
        uartBaud:m.appBuild.uartBaud,uartFormat:m.appBuild.uartFormat,appCrc32:m.app.crc32,
        appBytes:app.length,ramBytes:parseInt(ram[1],16),ramFree:parseInt(ram[2],16),imageSha256:m.imageSha256});
}
let imports = 0;
for (const file of json('vendor/imports.json').files) {
    if (file.file === 'scripts/pack_image.js') continue;
    assert.equal(sha(read(file.file)), file.sha256, file.file); ++imports;
}
assert.equal(sha(read('gui/bin/jtool.dll')),sha(read('vendor/jtool/jtool.dll')));
const report = {pass:true,created:new Date().toISOString(),variants,unchangedImportedFiles:imports,
    reservedStackBytes:0x1500,guiExeSha256:sha(read('gui/bin/spi_bench.exe'))};
const reportPath = path.join(root, 'logs', 'artifact_verification_' + new Date().toISOString().replace(/[:.]/g, '-') + '_' + process.pid + '.json');
fs.writeFileSync(reportPath,JSON.stringify(report,null,2)+'\n',{flag:'wx'});
console.log(JSON.stringify(report,null,2));
console.log('Evidence: ' + reportPath);
