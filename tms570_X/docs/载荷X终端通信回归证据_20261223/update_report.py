from pathlib import Path
import json,re,html,collections
p=Path(__file__).parent
report=p.parent/'载荷X软件回归测试报告_V1.0.7_20261223.html'
s=(p/'original-report.html').read_text('utf-8-sig')
def esc(t):return html.escape(str(t))
def link(path,text=None):return f'<a href="{esc(p.name+"/"+path)}">{esc(text or path)}</a>'
def replace_row(id,status,cls,body,links):
 global s
 pattern=rf'<tr><td>{re.escape(id)}</td><td>(.*?)</td><td>.*?</td><td>.*?</td><td>.*?</td></tr>'
 matches=list(re.finditer(pattern,s))
 assert matches,id
 m=matches[0]
 s=s[:m.start()]+f'<tr><td>{id}</td><td>{m[1]}</td><td><b class="{cls}">{esc(status)}</b></td><td>{body}</td><td>{links}</td></tr>'+s[m.end():]
ab=json.loads((p/'campaign_150229/results.json').read_text('utf8'))
ordered=json.loads((p/'ordered_151516/results.json').read_text('utf8'))
c=json.loads((p/'delayed_145937/result.json').read_text('utf8'))
rec=json.loads((p/'recovery_152405/result.json').read_text('utf8'))
cache=json.loads((p/'recovery_152405/cache-decoded.json').read_text('utf8'))
assert all(x['pass'] for x in ab[:2]) and ordered[0]['pass'] and c['ns_received'] and c['terminal_received'] and rec['ns_received'] and rec['terminal_received']
assert 'SUMMARY completed=3 passed=3 failed=0 RESULT=PASS' in (p/'capacity-uart.log').read_text('utf8')
a_l=link('campaign_150229/results.json','A/B 真实通信记录')
c_l=link('delayed_145937/result.json','模式C 速率6记录')+'；'+link('recovery_152405/result.json','恢复复测')
r7_l=link('ordered_151516/results.json','速率7通信记录')
r8_l=link('ordered_151516/results.json','首次有序复测')+'；'+link('terminal_last_151918/results.json','终端最后切换复测')+'；'+link('terminal_last_151918/terminal.log','入网日志')
cap_l=link('capacity-uart.log','16用户板上串口日志')+'；'+link('restore-flash.log','原固件恢复校验')
cache_l=link('recovery_152405/cache-decoded.json','真实缓存解码')+'；'+link('recovery_152405/570.log','570 接收日志')
replace_row('RF-06','通过','pass','V1.0.7补测：速率6分别运行工作模式A、B、C，实际终端经570卫星载荷、880地面站及NS双向传输。每种模式唯一上行载荷由指定网关上报，终端收到对应延时下行，TXSTATUS:7；A/B耗时5.38/5.47 s。',a_l+'；'+c_l)
replace_row('RF-07','通过','pass','模式C，协议速率0映射TK8710模式6，750 ms帧周期。真实终端/NS唯一载荷双向匹配，TXSTATUS:7。初次即时下行40 s未收到，后改为符合当前终端的延时下行成功；恢复复测亦成功。',c_l+'；'+link('preflight_145525/mqtt-filtered.log','初次试发原始记录'))
replace_row('RF-08','通过','pass','模式C，协议速率1映射TK8710模式7，400 ms帧周期。先570切换速率，等待20.02 s后更新指定地面站NS配置，实际上下行均核对成功，TXSTATUS:7；收发核对耗时3.53 s。',r7_l)
replace_row('RF-09','失败','fail','模式C，协议速率2映射TK8710模式8，225 ms帧周期。按先570、等待20 s、再地面站的顺序复测两轮，终端持续收到BCN；570收到Join并报告向地面站转发成功，但终端未进入NWKINFO:4，故未完成业务双向传输。恢复速率6后重新入网并验证双向成功。故障段仍需地面站和NS入网日志定位。',r8_l+'；'+link('recovery_152405/result.json','恢复结果'))
for i in range(3):
 replace_row(f'RF-{10+i}','通过（内部16用户）','pass',f'经用户确认采用等效内部测试方法。基于4388db8的独立测试固件，协议速率{i}→Driver模式{6+i}，16个逻辑用户每帧注入确定性接收数据并内部回环发送，连续20帧。320个RX有效用户、320个TX完成，CRC、缺失、重复、越界、载荷、Driver、SPI及超时错误均为0。真实16终端+NS空口并发不在本项已验证范围。',cap_l)
replace_row('RF-13','未测','skip','原方案要求模式C、速率2、16用户连续24小时。本轮内部20帧短测完成；未执行24小时连续稳定性测试。',link('capacity-uart.log','短测参考'))
replace_row('TM-03','部分通过','part','原台架字段检查保留。补测记录了真实单终端上行的RSSI、SNR、帧序号及频偏；缓存读取样本offset=17784，user=0x8100，rate=6，RSSI=-95、SNR=28、frequency=509788729 Hz，与570 RX日志一致。ADC及射频绝对精度未用标准信号源校准，ACM有效校准仍待验证。',cache_l+'；<a href="gui_RealHealth.log">原台架引用</a>')
replace_row('FL-07','部分通过','part','原星上UTC广播、AT生成已知时刻记录、SPI2逐字节导出证据保留。本轮用真实终端通信补充了570缓存只读回证据：4条完整96字节首用户记录，终端三条的时间字段588/591/592 s单调，与实际接收日志的用户、速率、RSSI、SNR、频率对应。当前UTC未同步；未将真实终端通信、连续星上UTC、Flash提交与SPI2实际传输联合执行，故继续部分通过。',cache_l+'；'+link('recovery_152405/cache-read.log','AT+DTPRINT原始数据'))
for id,body,l in [
 ('GR-06','补测A/B/C真实单终端+NS双向收发成功；当前为570串口、真实880、真实终端与NS台架，未执行整机FPGA/CAN验收。',a_l+'；'+c_l),
 ('GR-07','补测模式C速率6真实单终端双向成功，未执行整机遥控及全链路验收。',c_l),
 ('GR-08','补测模式C速率7真实单终端双向成功，未执行整机遥控及全链路验收。',r7_l),
 ('GR-09','台架速率8终端入网超时，两轮复测未完成双向传输，整机验收未执行。',r8_l),
 ('GR-10','16用户速率0内部等效连续20帧通过，真实整机、空口16并发与NS未验收。',cap_l),
 ('GR-11','16用户速率1内部等效连续20帧通过，真实整机、空口16并发与NS未验收。',cap_l),
 ('GR-12','16用户速率2内部等效连续20帧通过，真实整机、空口16并发与NS未验收。',cap_l)]:
 replace_row(id,'台架部分覆盖','part',body,l)
replace_row('GR-13','未测','skip','整机要求不少于72小时的16用户/速率2双向稳定性，本轮只有20帧内部短测。',link('capacity-uart.log','短测参考'))
# Recompute first-stage status totals from table classes.
stage=s.split('<h2>4. 第一阶段逐项结果</h2>',1)[1].split('</table>',1)[0]
counts=collections.Counter(re.findall(r'<b class="(pass|part|skip|fail)">',stage))
assert sum(counts.values())==73,counts
card='<div class="cards">'+''.join(f'<div class="card"><b>{counts[k]}</b><span>{label}</span></div>' for k,label in [('pass','通过'),('part','部分通过'),('skip','未测'),('fail','失败')])+'</div>'
s=re.sub(r'<div class="cards">.*?</div></div>',card,s,count=1)
s=s.replace('未配置实际 RF 信号源、频谱仪、NS/多终端及整机 FPGA，不判这些功能通过。','原测试未配置标准RF信号源和频谱仪、NS/多终端及整机FPGA。本轮已补测真实单终端/NS和内部16用户并发；未完成速率8单终端入网、24/72小时稳定性及整机验收。')
s=s.replace('</header>','<p>单终端通信/16用户内部回环补充验证：2026-12-23　测试基线：4388db8</p></header>',1)
supp='<h2>补充验证：单终端与16用户内部并发（2026-12-23）</h2><p>本轮连接真实570（COM22，V1.0.7，当前SRAM版，sram=1）、终端COM21（TK8620_AT_S_T_V3.0.10，DevEUI 0000000000000002）、880地面站0011223344550880和NS。与原报告SDRAM台架的硬件配置不同，本轮使用AT串口控制而非整机FPGA/CAN。570/地面站中心频率509.808 MHz，终端509.800 MHz，NS网关上下行业务长度30字节、GPS关闭，570空口S2/S3各52字节。NS切速率按用户确认顺序：先570确认新速率、等待20秒后配置指定地面站。测试使用唯一十六进制载荷；上行核对NS返回的DevEUI、网关ID和数据，终端下行核对+DI完整内容、TXSTATUS。延时下行delay_flag=1，下一次终端上行触发。</p>'
supp+='<table><tr><th>测试</th><th>PHY速率/工作模式</th><th>上行唯一数据（NS收到）</th><th>下行唯一数据（终端收到）</th><th>结果</th></tr>'
rows=[(ab[0],'A'),(ab[1],'B'),({'up':c['uplink'],'down':c['downlink'],'rate':6,'mode':3,'pass':True},'C'),(ordered[0],'C')]
for r,mode in rows:
 supp+=f'<tr><td>{esc(r.get("case","RF-07"))}</td><td>{r["rate"]}/{mode}</td><td><code>{esc(r["up"])}</code></td><td><code>{esc(r["down"])}</code></td><td class="pass">通过</td></tr>'
supp+='<tr><td>RF-09</td><td>8/C</td><td>终端Join，570转发至地面站</td><td>未达到NWKINFO:4</td><td class="fail">失败（两轮）</td></tr></table>'
supp+='<p>内部等效16用户：按用户允许的方法，用基于当前X源码的独立板测固件，实际570+TK8710 Driver内部回环及RX测试注入。每个速率20帧、每帧16用户，三个速率合计960个有效RX、960个TX完成，所有CRC/缺失/重复/范围/载荷/发送失败/超时/SPI错误均为0。依据此补充验收口径，RF-10～RF-12计为内部等效通过；并不等同真实16终端空口与NS并发。</p>'
supp+='<p>速率8两次有序复测：570接收终端Join并向已建立波束的地面站转发，终端仍反复上报NWKINFO:3/TXSTATUS:10。此时未采集880端和NS入网过程内部日志，不能确认是地面站解码、入网处理还是返回链路。恢复速率6后，终端重新入网NWKINFO:4，最终再发送'+esc(rec['uplink'])+'，NS收到，终端接收'+esc(rec['downlink'])+'。原正式固件的Flash区域已按烧录前备份恢复并回读校验通过，NS网关恢复原配置。</p>'
supp+='<p>证据：'+cap_l+'；'+link('terminal_last_151918/campaign.log','有序恢复记录')+'；'+cache_l+'；'+link('restore-uart.log','正式固件恢复版本')+'。原始台架报告快照：'+link('original-report.html')+'。</p>'
s=s.replace('<h2>4. 第一阶段逐项结果</h2>',supp+'<h2>4. 第一阶段逐项结果</h2>',1)
report.write_text(s,encoding='utf8')
print('new first-stage counts',dict(counts))
print('report',report.name,report.stat().st_size)
# Supplementary links must exist. Original report may have unresolved historical links.
links=re.findall(r'href="([^"]+)"',s)
new=[v for v in links if v.startswith(p.name+'/')]
assert new and all((report.parent/v).is_file() for v in new)
print('verified supplementary links',len(new))

