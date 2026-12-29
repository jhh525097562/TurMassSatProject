importPackage(Packages.com.ti.debug.engine.scripting);
importPackage(Packages.com.ti.ccstudio.scripting.environment);
var root = String(arguments[0]).replace(/\\/g, '/');
var action = String(arguments[1]), dir = String(arguments[2]).replace(/\\/g, '/') + '/';
var image = root + (action === 'baseline' ? '/previous/' : '/images/bench/');
var env = ScriptingEnvironment.instance();
env.setScriptTimeout(15000);
var server = env.getServer('DebugServer.1');
server.setConfig(root + '/target/TMS570LS3137.ccxml');
var s = server.openSession('*', 'CortexR4'), resume = false, lines = [];
function log(text) { print(text); lines.push(text); }
function word(a) { return Number(s.memory.readWord(0, a, 1)[0]) >>> 0; }
function hex(v) { return '0x' + (Number(v) >>> 0).toString(16).toUpperCase(); }
function dump(name, address, size) {
    if (new java.io.File(dir + name).exists()) throw 'Refusing overwrite: ' + name;
    var data = s.memory.readData(0, address, 8, size);
    var output = new java.io.FileOutputStream(dir + name);
    try { for (var i = 0; i < data.length; i++) output.write(Number(data[i])); }
    finally { output.close(); }
    log('SAVED ' + name + ' bytes=' + data.length);
}
function verify(file, address) {
    var size = Number(new java.io.File(file).length());
    if (!size || size % 4) throw 'Invalid image size';
    var input = new java.io.FileInputStream(file);
    try {
        for (var off = 0; off < size; off += 0x4000) {
            var data = s.memory.readData(0, address + off, 32, Math.min(0x4000, size - off) / 4);
            for (var i = 0; i < data.length; i++) {
                var value = Number(data[i]) >>> 0;
                for (var shift = 24; shift >= 0; shift -= 8) {
                    if (input.read() !== ((value >>> shift) & 255)) throw 'Readback mismatch at ' + hex(address + off + i * 4);
                }
            }
        }
    } finally { input.close(); }
    log('VERIFIED ' + file + ' bytes=' + size);
}
function snapshot() {
    log('PC=' + hex(s.expression.evaluate('PC')) + ' CPSR=' + hex(s.expression.evaluate('CPSR')));
    var regs = [['SPI1_GCR1',0xFFF7F404], ['SPI1_INT0',0xFFF7F408], ['SPI1_FLG',0xFFF7F410],
        ['SPI1_PC0',0xFFF7F414], ['SPI1_PC1',0xFFF7F418], ['SPI1_PC2',0xFFF7F41C], ['SPI1_FMT0',0xFFF7F450],
        ['SPI1_MIBSPIE',0xFFF7F470], ['SPI2_GCR1',0xFFF7F604], ['SPI2_INT0',0xFFF7F608], ['SPI2_FLG',0xFFF7F610],
        ['SPI2_PC0',0xFFF7F614], ['SPI2_PC1',0xFFF7F618], ['SPI2_PC2',0xFFF7F61C], ['SPI2_FMT0',0xFFF7F650],
        ['LIN_GCR1',0xFFF7E404], ['LIN_BRS',0xFFF7E42C], ['LIN_FLR',0xFFF7E41C],
        ['ESM_SR1',0xFFFFF518], ['ESM_SR2',0xFFFFF51C], ['ESM_SR3',0xFFFFF520],
        ['PLLCTL1',0xFFFFFF70], ['GHVSRC',0xFFFFFF48]];
    for (var i = 0; i < regs.length; i++) log(regs[i][0] + '=' + hex(word(regs[i][1])));
    log('STARTUP_SKIPPED=' + word(s.symbol.getAddress('g_appStartupSkippedTests')));
    if (action === 'baseline') return;
    log('READY=' + word(s.symbol.getAddress('g_testSpiReady')));
    var fields = ['rxBytes','txBytes','echoOverflow','logOverflow','spi1Errors','spi2Errors','underrun',
        'echoHead','echoTail','echoReserved','logHead','logTail','stageHead','stageCount',
        'spi1ErrorFlags','spi2ErrorFlags','lastSpi1Cycle','lastSpi2Cycle','startupErrors'];
    var base = Number(s.symbol.getAddress('g_testSpiStats'));
    for (var j = 0; j < fields.length; j++) log('STATS.' + fields[j] + '=' + word(base + j * 4));
}
function check() {
    if ((word(0xFFF7F404) & 3) || (word(0xFFF7F604) & 3)) throw 'SPI master enabled';
    if ((word(0xFFF7F418) & 0xE01) !== 0x800 || (word(0xFFF7F618) & 0xE01) !== 0x800) throw 'Unexpected SPI direction';
    if (word(0xFFF7F450) !== 0x10008 || word(0xFFF7F650) !== 8) throw 'Unexpected SPI format';
    if (word(0xFFF7F470) & 1) throw 'SPI1 remains in buffered mode';
    if (word(0xFFF7E404) !== 0x030000A2 || word(0xFFF7E42C) !== 48 ||
        word(0xFFF7E428) !== 7 || (word(0xFFF7E43C) & 6) !== 6) throw 'Unexpected LIN UART configuration';
    if (word(s.symbol.getAddress('g_testSpiReady')) !== 1) throw 'Firmware not ready';
    if (word(0xFFFFF518) || word(0xFFFFF51C) || word(0xFFFFF520)) throw 'ESM error';
    log('TEST_SPI_SLAVE_READY_VERIFIED');
}
try {
    s.target.connect(); s.target.halt(); resume = true;
    s.symbol.load(image + 'app.out');
    if (action === 'reset') {
        var reset = null;
        for (var i = 0; i < s.target.getNumResetTypes(); i++) {
            var candidate = s.target.getResetType(i);
            if (String(candidate.getName()) === 'System Reset') reset = candidate;
        }
        if (reset === null || !reset.isAllowed()) throw 'System Reset unavailable';
        reset.issueReset(); s.target.halt(); s.target.runAsynch();
        java.lang.Thread.sleep(3000); s.target.halt();
    } else if (action === 'baseline' || action === 'verify') {
        verify(image + 'boot.bin', 0); verify(image + 'app.bin', 0x180000);
        dump('bank7.bin', 0xF0200000, 65536);
    } else if (action !== 'inspect') throw 'Unknown target action';
    snapshot();
    if (action !== 'baseline') check();
    log('TARGET_PASS=' + action);
} catch (error) {
    log('FAILURE=' + error);
    try { s.target.halt(); snapshot(); } catch (ignored) {}
    throw error;
} finally {
    try { if (resume) s.target.runAsynch(); } catch (ignored) {}
    try { s.target.disconnect(); } catch (ignored) {}
    try { server.stop(); } catch (ignored) {}
    var output = new java.io.PrintWriter(dir + 'jtag.log');
    try { for (var i = 0; i < lines.length; i++) output.println(lines[i]); } finally { output.close(); }
}
