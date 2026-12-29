'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const assert = require('assert/strict');
const root = path.resolve(__dirname, '..');
const batch = process.argv[2] || '';
const beforeLabel = process.argv[3] || 'baseline';
const afterLabel = process.argv[4] || 'final_verify';
for (const value of [batch, beforeLabel, afterLabel]) assert(/^[a-z0-9_]*$/.test(value), 'Invalid batch/board label');
const logsRoot = path.join(root, 'logs', batch);
const sha = b => crypto.createHash('sha256').update(b).digest('hex');
const json = p => JSON.parse(fs.readFileSync(p, 'utf8').replace(/^\uFEFF/, ''));
const results = [];
const scans = [];
const expectedLengths = [1,2,3,7,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1023,1024,1025,2047,2048,2049,4095,4096];
const lengths = new Set(), chunks = new Set();
for (const parent of ['hardware', 'gui_hardware']) {
    const parentPath = path.join(logsRoot, parent);
    if (!fs.existsSync(parentPath)) continue;
    for (const name of fs.readdirSync(parentPath).sort()) {
        if (!name.startsWith('run_')) continue;
        const dir = path.join(parentPath, name), meta = json(path.join(dir, 'metadata.json'));
        assert.equal(meta.transport, 'JTOOL32'); assert.equal(meta.uart_enabled, true);
        assert.equal(meta.vcc_calls, 0); assert.equal(meta.speed_code, 0);
        const summary = json(path.join(dir, 'summary.json'));
        assert.equal(summary.exit_code, 0, dir);
        if (summary.cases === 0) {
            const session = fs.readFileSync(path.join(dir, 'session.log'), 'utf8');
            assert(session.includes('DevicesScan(dev_spi=2): count=2'), 'Unexpected empty job');
            assert(session.includes(meta.spi1_serial) && session.includes(meta.spi2_serial));
            assert.equal(summary.scan_calls, 1); assert.equal(summary.write_calls, 0); assert.equal(summary.read_calls, 0);
            assert.equal(fs.readFileSync(path.join(dir, 'status.jsonl')).length, 0);
            scans.push(path.relative(root, dir).replace(/\\/g, '/')); continue;
        }
        assert.equal(summary.cases, summary.planned_cases);
        const cases = fs.readFileSync(path.join(dir, 'status.jsonl'), 'utf8').trim().split(/\r?\n/).map(JSON.parse);
        assert.equal(cases.length, summary.cases);
        let readCalls = 0;
        const payloads = [], files = [];
        for (const c of cases) {
            assert(c.pass && c.uart_ok && !c.cancelled && !c.sdk_error && !c.mismatch_count, dir);
            assert.equal(c.mismatch_offset, -1); assert.equal(c.length, c.received);
            const stem = 'case_' + String(c.case).padStart(6, '0');
            const tx = fs.readFileSync(path.join(dir, stem + '_tx.bin'));
            const rx = fs.readFileSync(path.join(dir, stem + '_rx.bin'));
            assert.equal(tx.length, c.length); assert(tx.equals(rx), dir + '/' + stem);
            payloads.push(tx); lengths.add(tx.length); chunks.add(meta.read_chunk);
            readCalls += meta.read_chunk ? Math.ceil(tx.length / meta.read_chunk) : 1;
            files.push({case:c.case, length:tx.length, txSha256:sha(tx), rxSha256:sha(rx)});
        }
        assert.equal(summary.write_calls, cases.length); assert.equal(summary.read_calls, readCalls);
        const expected = Buffer.concat(payloads), raw = fs.readFileSync(path.join(dir, 'uart.raw.log'));
        const cursor = {RX1:0, TX2:0}, logs = {RX1:[], TX2:[]};
        let start = null, statCount = 0, cumulative = 0, lastStat;
        for (const line of raw.toString('ascii').trim().split(/\r?\n/)) {
            if (/^APP version=\d+\.\d+\.\d+ build=[A-Z][a-z]{2} {1,2}\d{1,2} \d{4} \d{2}:\d{2}:\d{2}$/.test(line)) continue;
            const data = /^(RX1|TX2) ([0-9A-F]{8}):((?: [0-9A-F]{2}){1,32})$/.exec(line);
            if (data) {
                assert(start !== null, 'Missing initial STATUS');
                const direction = data[1], bytes = Buffer.from(data[3].replace(/ /g, ''), 'hex');
                assert.equal(parseInt(data[2],16), start + cursor[direction], dir + ' UART offset');
                cursor[direction] += bytes.length; logs[direction].push(bytes);
                continue;
            }
            // LEGACY_SCILIN is the historical label for the same LIN UART block.
            const stat = /^STAT rx=(\d+) tx=(\d+) queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=SLAVE uart=(LIN_UART|LEGACY_SCILIN)$/.exec(line);
            if (stat) {
                assert.equal(stat[1], stat[2]);
                if (start === null) start = Number(stat[1]);
                else { assert(statCount <= cases.length); cumulative += cases[statCount-1].length; }
                assert.equal(Number(stat[1]), start + cumulative, dir + ' STATUS byte delta');
                assert.equal(cursor.RX1, cumulative); assert.equal(cursor.TX2, cumulative);
                lastStat = Number(stat[1]); ++statCount;
                continue;
            }
            assert(/^TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=(LEGACY_SCILIN|LIN_UART) baud=115200 max=4096$/.test(line), 'Unexpected UART line: ' + line);
        }
        assert.equal(statCount, cases.length + 1);
        assert(Buffer.concat(logs.RX1).equals(expected), dir + ' RX1 log bytes');
        assert(Buffer.concat(logs.TX2).equals(expected), dir + ' TX2 log bytes');
        results.push({run:path.relative(root, dir).replace(/\\/g, '/'), cases:cases.length, bytes:expected.length,
            readChunk:meta.read_chunk, spiReadCalls:readCalls, startCounter:start, endCounter:lastStat,
            uartSha256:sha(raw), uartRxBytes:cursor.RX1, uartTxBytes:cursor.TX2, files});
    }
}
assert(results.length, 'No hardware evidence');
for (const n of expectedLengths) assert(lengths.has(n), 'Missing length ' + n);
for (const n of [0,1,7,17]) assert(chunks.has(n), 'Missing chunk ' + n);
const baseline = fs.readFileSync(path.join(root, 'logs/board', beforeLabel, 'bank7.bin'));
const final = fs.readFileSync(path.join(root, 'logs/board', afterLabel, 'bank7.bin'));
assert.equal(baseline.length, 65536); assert(baseline.equals(final), 'Bank7 changed');
const finalJtag = fs.readFileSync(path.join(root, 'logs/board', afterLabel, 'jtag.log'), 'utf8');
assert(finalJtag.includes('TARGET_PASS=verify') && finalJtag.includes('TEST_SPI_SLAVE_READY_VERIFIED'));
for (const name of ['echoOverflow','logOverflow','spi1Errors','spi2Errors','underrun','startupErrors']) {
    assert(new RegExp('^STATS\\.' + name + '=0$', 'm').test(finalJtag), name);
}
const report = {pass:true, created:new Date().toISOString(), batch, scans, runs:results.length,
    cases:results.reduce((n,r)=>n+r.cases,0), bytes:results.reduce((n,r)=>n+r.bytes,0),
    lengths:Array.from(lengths).sort((a,b)=>a-b), readChunks:Array.from(chunks).sort((a,b)=>a-b),
    bank7:{unchanged:true,bytes:baseline.length,sha256:sha(final)},
    benchApp:json(path.join(root,'images/bench/manifest.json')).app,
    guiExeSha256:sha(fs.readFileSync(path.join(root,'gui/bin/spi_bench.exe'))), results};
const reportPath = path.join(logsRoot, 'hardware_verification_' + new Date().toISOString().replace(/[:.]/g, '-') + '_' + process.pid + '.json');
fs.writeFileSync(reportPath,JSON.stringify(report,null,2)+'\n',{flag:'wx'});
console.log(JSON.stringify({pass:true,runs:report.runs,cases:report.cases,bytes:report.bytes,
    uartBytesVerified:2*report.bytes,lengths:report.lengths,readChunks:report.readChunks,bank7:report.bank7},null,2));
console.log('Evidence: ' + reportPath);
