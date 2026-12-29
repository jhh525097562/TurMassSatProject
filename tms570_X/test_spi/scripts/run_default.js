importPackage(Packages.com.ti.debug.engine.scripting);
importPackage(Packages.com.ti.ccstudio.scripting.environment);
var root = String(arguments[0]).replace(/\\/g, '/');
var env = ScriptingEnvironment.instance();
env.setScriptTimeout(15000);
var server = env.getServer('DebugServer.1');
server.setConfig(root + '/target/TMS570LS3137.ccxml');
var session = server.openSession('*', 'CortexR4');
var connected = false;
try {
    session.target.connect(); connected = true;
    session.target.halt();
    session.symbol.load(root + '/images/default/app.out');
    var reset = null;
    for (var i = 0; i < session.target.getNumResetTypes(); i++) {
        var candidate = session.target.getResetType(i);
        if (String(candidate.getName()) === 'System Reset') reset = candidate;
    }
    if (reset === null || !reset.isAllowed()) throw 'System Reset unavailable';
    reset.issueReset(); session.target.halt(); session.target.runAsynch();
    print('TEST_SPI_DEFAULT_RUNNING: SPI1=SLAVE SPI2=MASTER UART=LIN_UART');
} finally {
    try { if (connected) session.target.runAsynch(); } catch (ignored) {}
    try { session.target.disconnect(); } catch (ignored) {}
    try { server.stop(); } catch (ignored) {}
}
