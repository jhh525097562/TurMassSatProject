/* Bench-only RAM injection, no firmware backdoor. Matching AppB map required.
 * Arguments: ccxml, AppB .map, repository root. Always restore the saved word. */
importPackage(Packages.com.ti.debug.engine.scripting);
importPackage(Packages.com.ti.ccstudio.scripting.environment);
var env=ScriptingEnvironment.instance(),server=env.getServer('DebugServer.1'),s=null;
var addr=0,original=0,saved=false;
env.setScriptTimeout(240000);
function verify(value) {
    var hex='0x'+('00000000'+value.toString(16).toUpperCase()).slice(-8);
    var cmd=new java.util.ArrayList();
    cmd.add('powershell.exe');cmd.add('-NoProfile');cmd.add('-File');
    cmd.add(String(new java.io.File(argumentsRoot,'tools/check_phase1_fault_bitmap.ps1').getAbsolutePath()));
    cmd.add('-Expected');cmd.add(hex);
    var builder=new java.lang.ProcessBuilder(cmd);
    builder.directory(new java.io.File(argumentsRoot));builder.redirectErrorStream(true);
    var p=builder.start(),reader=new java.io.BufferedReader(new java.io.InputStreamReader(p.getInputStream()));
    var line,ok=false;
    while((line=reader.readLine())!=null){print(line);if(String(line).indexOf('FAULT_REPORT_PASS')>=0)ok=true;}
    reader.close(); if(p.waitFor()!=0 || !ok)throw new Error('Fault report failed '+hex);
}
var argumentsRoot=String(arguments[2]);
try {
    var reader=new java.io.BufferedReader(new java.io.FileReader(arguments[1])),line;
    while((line=reader.readLine())!=null) {
        var m=/([0-9a-fA-F]{8})\s+00000004\s+app_faults.obj \(\.bss\)/.exec(String(line));
        if(m){if(addr)throw new Error('Ambiguous bitmap section');addr=parseInt(m[1],16);}
    }
    reader.close();if(addr<0x08002500 || addr>0x0803FFFC)throw new Error('Invalid bitmap RAM address');
    server.setConfig(arguments[0]);s=server.openSession('.*CortexR4');s.target.connect();s.target.halt();
    original=Number(s.memory.readData(Memory.Page.PROGRAM,addr,32,false));saved=true;
    print('FAULT_RAM_BACKUP address='+addr.toString(16)+' original='+original.toString(16));
    var patterns=[0];for(var i=0;i<14;i++)patterns.push(Math.pow(2,i));patterns.push(0x3FFF);
    for(var i=0;i<patterns.length;i++) {
        s.target.halt();s.memory.writeData(Memory.Page.PROGRAM,addr,patterns[i],32);
        if(Number(s.memory.readData(Memory.Page.PROGRAM,addr,32,false))!=patterns[i])throw new Error('RAM write failed');
        s.target.runAsynch();verify(patterns[i]);
    }
    print('FAULT_BITMAP_BOARD_PASS zero,14_individual_bits,all14,AT_and_CAN');
} finally {
    if(s!=null) {
        if(saved) {
            s.target.halt();s.memory.writeData(Memory.Page.PROGRAM,addr,original,32);
            if(Number(s.memory.readData(Memory.Page.PROGRAM,addr,32,false))!=original)throw new Error('Restore failed');
            print('FAULT_BITMAP_RAM_RESTORED');
        }
        s.target.runAsynch();s.target.disconnect();
    }
    server.stop();
}
