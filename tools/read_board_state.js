/* TI DSS: read-only snapshot. Pass ccxml, current App ELF, output directory. */
importPackage(Packages.com.ti.debug.engine.scripting);
importPackage(Packages.com.ti.ccstudio.scripting.environment);
var env=ScriptingEnvironment.instance(),server=env.getServer('DebugServer.1'),s=null;
env.setScriptTimeout(60000);
function save(address,path,count) {
    s.memory.saveRaw(Memory.Page.PROGRAM,address,path,count/4,8,false);
    var f=new java.io.File(path);
    for(var i=0;i<50 && Number(f.length())!==count;i++) java.lang.Thread.sleep(100);
    if(Number(f.length())!==count) throw new Error('Snapshot size '+path);
}
try {
    server.setConfig(arguments[0]); s=server.openSession('.*CortexR4'); s.target.connect(); s.target.halt();
    var dir=new java.io.File(arguments[2]); dir.mkdirs();
    save(0xF0200000,new java.io.File(dir,'bank7.bin').getAbsolutePath(),65536);
    var reader=new java.io.BufferedReader(new java.io.FileReader(String(arguments[1]).replace(/\.out$/,'.map')));
    var line,addr=0,canSize=0;
    while((line=reader.readLine())!=null) {
        var m=/([0-9a-fA-F]{8})\s+([0-9a-fA-F]{8})\s+sys_main\.obj \(\.bss:g_miaoyueCanLink\)/.exec(String(line));
        if(m) { addr=parseInt(m[1],16); canSize=parseInt(m[2],16); break; }
    }
    reader.close(); if(!addr) throw new Error('CAN context missing from matching map');
    save(addr,new java.io.File(dir,'can_link.bin').getAbsolutePath(),canSize);
    print('CAN_CONTEXT_ADDRESS='+addr.toString(16));
    print('BOARD_SNAPSHOT_COMPLETE');
} finally {
    if(s!=null) { s.target.runAsynch(); s.target.disconnect(); } server.stop();
}
