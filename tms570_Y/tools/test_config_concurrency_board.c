/* AT-21: submit full AT settings and CAN frequency changes without a wait. */
#define main GuiTesterMain
#include "gui_tester/gui_tester.c"
#undef main

static int At(HANDLE s,const char *cmd,char *reply,unsigned cap)
{
    unsigned start,used=0;
    SerialDrain(s); reply[0]=0;
    if(SerialSendLine(s,cmd)) return 1;
    start=TickMs();
    while(TickMs()-start<30000 && used<cap-1) {
        int n=SerialReadAvailable(s,reply+used,cap-used,40);
        if(n<0) return 1;
        used+=(unsigned)n;
        if(strstr(reply,"SAT>")) return strstr(reply,"ERROR")!=NULL;
    }
    return 1;
}
static int Params(const char *s,unsigned p[14])
{
    const char *names[14]={"rate=","s0len=","s0gap=","s1len=","s1gap=",
        "s2len=","s2gap=","s3len=","s3gap=","freqHz=","rxGain=",
        "txGain=","antMask=","rfMask="};
    unsigned i;
    for(i=0;i<14;i++) {
        const char *v=strstr(s,names[i]);
        if(!v || sscanf(v+strlen(names[i]),"%u",p+i)!=1) return 1;
    }
    return 0;
}
static void Settings(char *s,const unsigned p[14])
{
    sprintf(s,"AT+SETPARAM=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",
        p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],p[8],p[9],p[10],p[11],p[12],p[13]);
}
int main(int argc,char **argv)
{
    HANDLE at=INVALID_HANDLE_VALUE;
    MiaoyueGuiCanAdapter adapter;
    MiaoyueGuiCanFrame f={0},rx;
    unsigned baseline[14],p[14],actual[14],after[14];
    unsigned i,j,start,used,acks,canFreq;
    char text[8192],cmd[256];
    int result=1,opened=0,haveBaseline=0;
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc!=2) { puts("usage: test_config_concurrency_board AT_COM (set MIAOYUE_CAN_SERIAL for CAN A)"); return 2; }
    at=SerialOpen(argv[1],921600);
    if(at==INVALID_HANDLE_VALUE) goto done;
    if(At(at,"AT+VER",text,sizeof(text))) goto done;
    printf("%s\n",text);
    if(At(at,"AT+STATE",text,sizeof(text)) || !strstr(text,"CONTROL_READY MODE=255")) goto done;
    if(At(at,"AT+MIAOYUETM",text,sizeof(text)) || Params(text,baseline)) goto done;
    haveBaseline=1;
    if(MiaoyueGuiCanAdapterOpen(&adapter) || adapter.state!=MIAOYUE_GUI_CAN_ADAPTER_READY) goto done;
    opened=1;
    for(i=0;i<20;i++) {
        memcpy(p,baseline,sizeof(p)); p[0]=7+i%2; p[9]=473200000+i;
        canFreq=492800000+i; Settings(cmd,p);
        f.id=MiaoyueGuiCanBuildId(1,0,MIAOYUE_GUI_CAN_NODE_ADDRESS,0,0); f.dlc=8;
        memset(f.data,0xAA,8); f.data[0]=0x76; f.data[1]=5;
        for(j=0;j<4;j++) f.data[2+j]=(uint8_t)(canFreq>>(8*j));
        SerialDrain(at); ReportDrainCanTelemetryQueue(&adapter);
        /* Alternate host submission order; target execution order may differ. */
        if(i%2) {
            if(MiaoyueGuiCanAdapterSend(&adapter,&f) || SerialSendLine(at,cmd)) goto done;
        } else if(SerialSendLine(at,cmd) || MiaoyueGuiCanAdapterSend(&adapter,&f)) goto done;
        start=TickMs(); used=0; acks=0; text[0]=0;
        while(TickMs()-start<2000 && used<sizeof(text)-1) {
            int n=SerialReadAvailable(at,text+used,sizeof(text)-used,5);
            if(n<0) goto done;
            used+=(unsigned)n;
            if(!MiaoyueGuiCanAdapterReceive(&adapter,&rx) &&
               rx.id==MiaoyueGuiCanBuildId(0,0,MIAOYUE_GUI_CAN_NODE_ADDRESS,0,0) &&
               rx.dlc==8 && rx.data[0]==0x76 && rx.data[1]==0x0F && rx.data[2]==5) acks++;
        }
        if(acks!=1 || !strstr(text,"RC OK CMD_05") || !strstr(text,"OK result=0") ||
           strstr(text,"RC ERR") || strstr(text,"ERROR")) {
            printf("CONCURRENT_RESPONSE_FAIL round=%u ack=%u %s\n",i+1,acks,text); goto done;
        }
        if(At(at,"AT+MIAOYUETM",text,sizeof(text)) || Params(text,actual)) goto done;
        for(j=0;j<14;j++) {
            if(j==9 ? (actual[j]!=p[j] && actual[j]!=canFreq) : actual[j]!=p[j]) {
                printf("CONCURRENT_VALUE_FAIL round=%u field=%u got=%u\n",i+1,j,actual[j]); goto done;
            }
        }
        if(At(at,"AT+RST",text,sizeof(text)) || !strstr(text,"APP_VERSION=")) goto done;
        if(At(at,"AT+MIAOYUETM",text,sizeof(text)) || Params(text,after) || memcmp(actual,after,sizeof(actual))) goto done;
        if(At(at,"AT+PARAMSTORE",text,sizeof(text)) || !strstr(text,"state=0 version=4") ||
           !strstr(text,"copies=3 readErrors=0 isolated=0")) goto done;
        printf("CONCURRENT_CONFIG_PASS round=%u first=%s frequency=%u rate=%u resetFields=14 copies=3\n",
            i+1,i%2?"CAN":"AT",actual[9],actual[0]);
    }
    puts("CONFIG_CONCURRENCY_BOARD_PASS rounds=20 failures=0"); result=0;
done:
    if(opened) MiaoyueGuiCanAdapterClose(&adapter);
    if(at!=INVALID_HANDLE_VALUE) {
        if(haveBaseline) {
            Settings(cmd,baseline);
            if(At(at,cmd,text,sizeof(text)) || At(at,"AT+RST",text,sizeof(text)) ||
               At(at,"AT+MIAOYUETM",text,sizeof(text)) || Params(text,after) || memcmp(baseline,after,sizeof(after))) {
                puts("CONCURRENT_RESTORE_FAIL"); result=1;
            } else puts("CONCURRENT_RESTORE_PASS");
        }
        CloseHandle(at);
    }
    return result;
}
