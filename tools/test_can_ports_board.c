/* Reuses the maintained JTool transport and telemetry decoder. */
#define main GuiTesterMain
#include "gui_tester/gui_tester.c"
#undef main
static DevOpenFn nativeOpen;
static char *selectedSerial;
static int checkFaults;
static uint32_t expectedFaults;
static void *SelectedOpen(int type,char *sn,int id)
{ (void)sn; (void)id; return nativeOpen(type,selectedSerial,0); }
static int Broadcast(MiaoyueGuiCanAdapter *a,uint8_t bus,uint8_t kind,unsigned n,int bad)
{
    uint8_t data[38],sum; unsigned i,off=6,remaining=n-6;
    MiaoyueGuiCanFrame f={0};
    for(i=0;i<n;i++) data[i]=(uint8_t)(i+(bad?0x80:0x20));
    data[0]=kind; data[1]=0x11; sum=(uint8_t)n;
    for(i=0;i<n;i++) sum+=data[i];
    f.id=MiaoyueGuiCanBuildId(1,1,0,bus,1); f.dlc=8;
    f.data[0]=(uint8_t)n; f.data[1]=0; memcpy(f.data+2,data,6);
    if(MiaoyueGuiCanAdapterSend(a,&f)) return 1;
    Sleep(20);
    while(remaining>7) {
        f.id=MiaoyueGuiCanBuildId(1,1,0,bus,2); memcpy(f.data,data+off,8);
        if(MiaoyueGuiCanAdapterSend(a,&f)) return 1;
        off+=8; remaining-=8; Sleep(20);
    }
    f.id=MiaoyueGuiCanBuildId(1,1,0,bus,3); f.dlc=(uint8_t)(remaining+1);
    memcpy(f.data,data+off,remaining); f.data[remaining]=sum^(bad?1:0);
    if(MiaoyueGuiCanAdapterSend(a,&f)) return 1;
    Sleep(50);
    printf("BROADCAST_SENT bus=%c kind=%02X bytes=%u badChecksum=%d\n",bus?'B':'A',kind,n,bad);
    return 0;
}
static int PollMany(MiaoyueGuiCanAdapter *a,uint8_t bus,unsigned rounds)
{
    unsigned i,start,maxMs=0; uint32_t length; uint8_t tm[200];
    MiaoyueGuiCanFrame poll={0},f; CanTelemetryAssembler assembler;
    poll.id=MiaoyueGuiCanBuildId(1,3,MIAOYUE_GUI_CAN_NODE_ADDRESS,bus,0);
    poll.dlc=2; poll.data[0]=0x22; poll.data[1]=1;
    for(i=0;i<rounds;i++) {
        ReportDrainCanTelemetryQueue(a); CanTelemetryAssemblerReset(&assembler);
        if(MiaoyueGuiCanAdapterSend(a,&poll)) return 1;
        start=TickMs(); length=0;
        while(TickMs()-start<10000) {
            if(!MiaoyueGuiCanAdapterReceive(a,&f) &&
               CanTelemetryAssemblerAccept(&assembler,&f,tm,sizeof(tm),&length)==1 &&
               length==200 && !ValidateTelemetry(tm)) break;
            Sleep(5);
        }
        if(length!=200 || TickMs()-start>=10000) { printf("POLL_FAIL round=%u\n",i+1); return 1; }
        if(checkFaults) {
            uint32_t actual=(uint32_t)tm[49]|((uint32_t)tm[50]<<8)|
                            ((uint32_t)tm[51]<<16)|((uint32_t)tm[52]<<24);
            printf("FAULT_TELEMETRY expected=%08lX actual=%08lX\n",
                   (unsigned long)expectedFaults,(unsigned long)actual);
            if(actual!=expectedFaults) return 1;
        }
        if(TickMs()-start>maxMs) maxMs=TickMs()-start;
        if((i+1)%10==0) printf("POLL_PROGRESS bus=%c rounds=%u maxLatencyMs=%u\n",bus?'B':'A',i+1,maxMs);
    }
    printf("POLL_PASS bus=%c rounds=%u bytes=200 maxLatencyMs=%u\n",bus?'B':'A',rounds,maxMs);
    return 0;
}
int main(int argc,char **argv)
{
    MiaoyueGuiCanAdapter a; MiaoyueGuiCanFrame f; uint8_t bus; unsigned start,seconds; int rc=1;
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc<4 || (strcmp(argv[2],"A") && strcmp(argv[2],"B"))) {
        puts("usage: test_can_ports_board SN A|B smoke|broadcast|silence|poll|rate [seconds|rounds|rate]"); return 2;
    }
    if(LoadJtoolCanApi()) return 1;
    selectedSerial=argv[1]; nativeOpen=g_DevOpen; g_DevOpen=SelectedOpen; bus=(uint8_t)!strcmp(argv[2],"B");
    if(!strcmp(argv[3],"smoke")) return RunCanV04Smoke(bus);
    if(MiaoyueGuiCanAdapterOpen(&a) || a.state!=MIAOYUE_GUI_CAN_ADAPTER_READY) return 1;
    ReportDrainCanTelemetryQueue(&a);
    if(!strcmp(argv[3],"faults")) {
        if(argc!=5) { MiaoyueGuiCanAdapterClose(&a); return 2; }
        checkFaults=1; expectedFaults=(uint32_t)strtoul(argv[4],NULL,0);
        rc=PollMany(&a,bus,1);
        MiaoyueGuiCanAdapterClose(&a); return rc;
    }
    if(!strcmp(argv[3],"rate")) {
        unsigned count=0,ackMs=0,rate=argc>4?(unsigned)atoi(argv[4]):0;
        if(rate>2) { MiaoyueGuiCanAdapterClose(&a); return 2; }
        memset(&f,0,sizeof(f)); f.id=MiaoyueGuiCanBuildId(1,0,MIAOYUE_GUI_CAN_NODE_ADDRESS,bus,0);
        f.dlc=8; memset(f.data,0xAA,8); f.data[0]=0x76; f.data[1]=2; f.data[2]=(uint8_t)rate;
        if(!MiaoyueGuiCanAdapterSend(&a,&f)) {
            start=TickMs();
            while(TickMs()-start<4000) {
                if(!MiaoyueGuiCanAdapterReceive(&a,&f) &&
                   f.id==MiaoyueGuiCanBuildId(0,0,MIAOYUE_GUI_CAN_NODE_ADDRESS,bus,0) &&
                   f.dlc==8 && f.data[0]==0x76 && f.data[1]==0x0F && f.data[2]==2) {
                    if(!count) { ackMs=TickMs()-start; }
                    count++;
                }
                Sleep(1);
            }
            printf("RATE_ACK bus=%c rate=%u count=%u latencyMs=%u\n",bus?'B':'A',rate,count,ackMs);
            rc=count==1 && ackMs<1000?0:1;
        }
    } else if(!strcmp(argv[3],"broadcast")) {
        rc=Broadcast(&a,bus,0xBB,34,0) || Broadcast(&a,bus,0xCC,38,0) ||
           Broadcast(&a,bus,0xBB,34,1) || Broadcast(&a,bus,0xCC,38,1);
    } else if(!strcmp(argv[3],"poll")) {
        unsigned rounds=argc>4?(unsigned)atoi(argv[4]):100;
        rc=(rounds==0 || rounds>1000)?2:PollMany(&a,bus,rounds);
    } else if(!strcmp(argv[3],"silence")) {
        seconds=argc>4?(unsigned)atoi(argv[4]):65;
        if(seconds>120) { MiaoyueGuiCanAdapterClose(&a); return 2; }
        rc=0; start=TickMs();
        while(TickMs()-start<seconds*1000) {
            if(!MiaoyueGuiCanAdapterReceive(&a,&f)) { printf("UNEXPECTED_FRAME id=%03X\n",f.id); rc=1; break; }
            Sleep(10);
        }
        if(!rc) printf("SILENCE_PASS bus=%c seconds=%u\n",bus?'B':'A',seconds);
    }
    MiaoyueGuiCanAdapterClose(&a);
    return rc;
}
