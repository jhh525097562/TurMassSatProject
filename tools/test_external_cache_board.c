/* Destructive test of the test-board pending queue; requires connected SPI Flash. */
#define main GuiTesterMain
#include "gui_tester/gui_tester.c"
#undef main
static int At(HANDLE s,const char *cmd,char *reply,unsigned cap)
{
    unsigned start,used=0; SerialDrain(s); reply[0]=0;
    if(SerialSendLine(s,cmd)) return 1;
    start=TickMs();
    while(TickMs()-start<30000 && used<cap-1) {
        int n=SerialReadAvailable(s,reply+used,cap-used,80);
        if(n<0) return 1;
        used+=(unsigned)n;
        if(strstr(reply,"SAT>")) return strstr(reply,"ERROR")!=NULL;
    }
    printf("AT_TIMEOUT %s %.100s\n",cmd,reply); return 1;
}
int main(int argc,char **argv)
{
    HANDLE at=INVALID_HANDLE_VALUE,rs=INVALID_HANDLE_VALUE;
    char text[4096],error[200]; uint8_t frame[896],*bytes=NULL;
    unsigned i,j,used=0,frames=0,have=0,start,n,expected=5*65536;
    uint32_t seq; uint16_t len; DWORD got; int result=1;
    if(argc!=3) { puts("usage: test_external_cache_board AT_COM RS422_COM"); return 2; }
    at=SerialOpen(argv[1],921600); rs=SerialOpen(argv[2],921600);
    if(at==INVALID_HANDLE_VALUE || rs==INVALID_HANDLE_VALUE) goto done;
    bytes=(uint8_t *)malloc(expected); if(!bytes) goto done;
    if(At(at,"AT+DTCLEAR",text,sizeof(text))) goto done;
    for(i=0;i<5;i++) {
        if(At(at,"AT+DTFILL64K",text,sizeof(text))) { printf("FILL_FAIL %s\n",text); goto done; }
    }
    if(At(at,"AT+MIAOYUETM",text,sizeof(text)) || !strstr(text,"pending=332800")) goto done;
    puts("CACHE_APPEND_PASS bytes=332800 flushed=327680 ramTail=5120");
    if(At(at,"AT+RST",text,sizeof(text)) || !strstr(text,"APP_VERSION=")) goto done;
    if(At(at,"AT+MIAOYUETM",text,sizeof(text)) || !strstr(text,"pending=327680")) goto done;
    puts("CACHE_RESET_PASS persisted=327680 ramTailNotPersistent=5120");
    SerialDrain(rs);
    if(RunCanCommand(4,(char *[]){"tester","can-command","09","1"})) goto done;
    start=TickMs();
    while(used<expected && TickMs()-start<60000) {
        got=0;
        if(!ReadFile(rs,frame+have,896-have,&got,NULL)) goto done;
        have+=got;
        if(have!=896) continue;
        if(ValidateDtFrame(frame,&seq,&len,error,sizeof(error)) || seq!=frames || used+len>expected) {
            printf("FRAME_FAIL seq=%lu %s\n",(unsigned long)seq,error); goto done;
        }
        memcpy(bytes+used,frame+12,len); used+=len; frames++; have=0;
    }
    if(used!=expected) { printf("CAPTURE_FAIL got=%u expected=%u\n",used,expected); goto done; }
    for(i=0;i<expected;i+=520) {
        n=expected-i; if(n>520) n=520;
        if(n>7 && (bytes[i+4]!=2 || bytes[i+5]!=0x7E || bytes[i+6]!=2 || bytes[i+7]!=0)) goto done;
        for(j=8;j<n;j++) {
            unsigned payloadOffset=((i/520)%128)*512+j-8;
            if(bytes[i+j]!=(uint8_t)('A'+payloadOffset%26)) {
                printf("PAYLOAD_MISMATCH offset=%u\n",i+j); goto done;
            }
        }
    }
    printf("CACHE_EXPORT_PASS bytes=%u frames=%u boundary64K=PASS boundary256K=PASS checksum=PASS payload=PASS\n",used,frames);
    if(At(at,"AT+MIAOYUETM",text,sizeof(text)) || !strstr(text,"pending=0 ")) goto done;
    puts("EXTERNAL_CACHE_BOARD_PASS"); result=0;
done:
    if(at!=INVALID_HANDLE_VALUE) {
        if(At(at,"AT+DTCLEAR",text,sizeof(text))) { puts("CACHE_CLEANUP_FAIL"); result=1; }
        CloseHandle(at);
    }
    if(rs!=INVALID_HANDLE_VALUE) CloseHandle(rs);
    free(bytes); return result;
}
