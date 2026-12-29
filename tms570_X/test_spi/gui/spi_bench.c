#define _WIN32_WINNT 0x0600
#define _WIN32_IE 0x0600
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>

#define MAX_N 4096
#define TEXT_CAP (MAX_N * 4 + 1)
#define LOG_CAP 60000
#define WM_EVENT (WM_APP + 1)
#define WM_FINISH (WM_APP + 2)
#define DEFAULT_LENGTHS "1,2,3,7,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1023,1024,1025,2047,2048,2049,4095,4096"
enum { ID_SN1=101, ID_SN2, ID_COM, ID_UART, ID_CONFIRM, ID_MOCK, ID_SCAN,
       ID_HEX, ID_LENGTH, ID_PATTERN, ID_FIXED, ID_GENERATE, ID_DELAY, ID_CHUNK,
       ID_REPEAT, ID_SEED, ID_SEND, ID_AUTO, ID_STOP, ID_SAVE, ID_TX, ID_RX,
       ID_UARTLOG, ID_LOG, ID_STATUS, ID_PROGRESS, ID_BANNER, ID_LENGTHS };
enum { FAULT_NONE, FAULT_MISMATCH, FAULT_WRITE, FAULT_READ, FAULT_MUTATE,
       FAULT_MASTER, FAULT_STATUS, FAULT_STALE, FAULT_READ_LATE, FAULT_NO_BANNER, FAULT_FOREIGN, FAULT_BANNER_MASTER,
       FAULT_SPI1_HISTORY, FAULT_UART_IO, FAULT_QUEUED };
typedef struct {
    int mock, uart, confirmed, scan, automatic, fault, out_explicit;
    unsigned delay, chunk, repeat, seed, length, count, lengths[MAX_N];
    char sn1[13], sn2[13], com[32], out[MAX_PATH];
    uint8_t tx[MAX_N];
} Config;
typedef struct {
    unsigned length, received, mismatches;
    int first, error, cancelled;
    uint8_t tx[MAX_N], rx[MAX_N];
} Result;
typedef struct { int kind; unsigned a, b; char text[2048]; Result result; } Event;
typedef struct {
    HMODULE dll;
    char * (__cdecl *scan)(int, int *);
    void * (__cdecl *open)(int, char *, int);
    int (__cdecl *close)(void *);
    int (__cdecl *vio)(void *, uint8_t);
    int (__cdecl *speed)(void *, uint8_t);
    int (__cdecl *transfer)(void *, int, int, uint32_t, uint8_t *, uint8_t *);
    void *dev[2];
    int mock, fault;
    unsigned scan_calls, write_calls, read_calls, sent, consumed, fifo_n, fifo_pos;
    uint8_t fifo[MAX_N];
} Spi;
typedef struct {
    HANDLE port, thread, stop, request;
    CRITICAL_SECTION lock;
    int mock, fault, banner, slave, master, status_count, io_error;
    unsigned long rx, tx, queued, overflow, logdrop, spi1err, spi2err, underrun;
    volatile LONG mock_rx, mock_tx;
    FILE *raw;
    char line[1024], identity[256];
    unsigned used;
    Result mock_result;
} Uart;
static HWND window;
static HANDLE worker, cancel_event;
static volatile LONG pending_events, cli_timeout;
static int closing, gui_mock, smoke, smoke_stage, smoke_fail, last_exit;
static DWORD smoke_started;
static char root[MAX_PATH], dll_path[MAX_PATH], last_run[MAX_PATH];
/* Written by the SPI worker; the UI reads it after joining that worker. */
static char failure_reason[512];
static Config job;
static FILE *run_log;

static void fmt(char *dst, size_t cap, const char *format, ...)
{
    va_list ap; va_start(ap, format); vsnprintf(dst, cap, format, ap); va_end(ap); dst[cap-1]=0;
}
static int hex_digit(int c)
{
    if (c >= '0' && c <= '9') return c-'0';
    c=toupper((unsigned char)c); return c >= 'A' && c <= 'F' ? c-'A'+10 : -1;
}
static int parse_hex(const char *s, uint8_t *out, unsigned *n)
{
    int high=-1, d; *n=0;
    for (; *s; ++s) {
        if (isspace((unsigned char)*s)) { if (high >= 0) return 0; continue; }
        d=hex_digit((unsigned char)*s); if (d < 0) return 0;
        if (high < 0) high=d;
        else { if (*n == MAX_N) return 0; out[(*n)++]=(uint8_t)(high*16+d); high=-1; }
    }
    return high < 0 && *n > 0;
}
static int serial_valid(const char *s)
{
    unsigned i; if (strlen(s) != 12) return 0;
    for (i=0; i<12; ++i) if (hex_digit(s[i]) < 0) return 0;
    return 1;
}
static int ascii_nocase(const char *a, const char *b, size_t n)
{
    size_t i; for (i=0; i<n; ++i) {
        int diff=toupper((unsigned char)a[i])-toupper((unsigned char)b[i]);
        if (diff || !a[i]) return diff;
    }
    return 0;
}
static int number(const char *s, unsigned low, unsigned high, unsigned *out)
{
    unsigned long long n=0; if (!*s) return 0;
    for (; *s; ++s) { if (*s<'0' || *s>'9') return 0; n=n*10+(*s-'0'); if (n>high) return 0; }
    *out=(unsigned)n; return n>=low;
}
static int lengths_parse(const char *s, Config *c)
{
    char part[16]; unsigned i=0, n; c->count=0;
    do {
        i=0; while (*s && *s!=',') { if (i==sizeof(part)-1) return 0; part[i++]=*s++; }
        part[i]=0; if (!number(part,1,MAX_N,&n) || c->count==MAX_N) return 0;
        c->lengths[c->count++]=n;
        if (!*s) return 1;
        ++s;
    } while (*s);
    return 0;
}
static int com_path(const char *s, char *out, size_t cap)
{
    unsigned n; if (ascii_nocase(s,"COM",3) || !number(s+3,1,65535,&n)) return 0;
    fmt(out,cap,"\\\\.\\COM%u",n); return 1;
}
static uint32_t random_next(uint32_t *state)
{
    *state ^= *state<<13; *state ^= *state>>17; *state ^= *state<<5; return *state;
}
static void pattern(uint8_t *out, unsigned n, unsigned seed, unsigned ordinal, int mode, unsigned fixed)
{
    unsigned i; uint32_t s=seed ^ (0x9e3779b9u*(ordinal+1)) ^ (n*0x85ebca6bu);
    if (!s) s=0x6d2b79f5u;
    for (i=0; i<n; ++i) out[i]= mode==0 ? (uint8_t)i : mode==2 ? (uint8_t)fixed : (uint8_t)random_next(&s);
    /* Adjacent cases differ even at N=1; this is payload data, not a protocol header. */
    if (mode==1 && n) out[0]=(uint8_t)((seed^(seed>>8)^(seed>>16)^(seed>>24))+ordinal*73u);
}
static void compare(Result *r)
{
    unsigned i; r->first=-1; r->mismatches=0;
    for (i=0; i<r->length; ++i) if (i>=r->received || r->tx[i]!=r->rx[i]) {
        if (r->first<0) r->first=(int)i;
        ++r->mismatches;
    }
}
static unsigned drain_ms(unsigned n) { return (n*8000u+11519u)/11520u+100u; }
static int stopped(void) { return cancel_event && WaitForSingleObject(cancel_event,0)==WAIT_OBJECT_0; }
static int pause_ms(unsigned ms) { return cancel_event ? WaitForSingleObject(cancel_event,ms)==WAIT_OBJECT_0 : 0; }
static void post_event(int kind, const char *text, const Result *r, unsigned a, unsigned b)
{
    Event *e;
    if (!window) return;
    if (InterlockedIncrement(&pending_events)>96 && kind<=1) { InterlockedDecrement(&pending_events); return; }
    e=(Event *)calloc(1,sizeof(*e));
    if (!e) { InterlockedDecrement(&pending_events); return; }
    e->kind=kind; e->a=a; e->b=b;
    if (text) fmt(e->text,sizeof(e->text),"%s",text);
    if (r) e->result=*r;
    if (!PostMessageA(window,WM_EVENT,0,(LPARAM)e)) { free(e); InterlockedDecrement(&pending_events); }
}
static void report(const char *format, ...)
{
    char text[2048]; va_list ap;
    va_start(ap,format); vsnprintf(text,sizeof(text),format,ap); va_end(ap); text[sizeof(text)-1]=0;
    if (run_log) { fputs(text,run_log); fputc('\n',run_log); fflush(run_log); }
    if (window) post_event(0,text,NULL,0,0);
    else { fwrite(text,1,strlen(text),stdout); fwrite("\n",1,1,stdout); fflush(stdout); }
}
static int under_root(const char *path, char *full)
{
    size_t n=strlen(root); DWORD len=GetFullPathNameA(path,MAX_PATH,full,NULL);
    return len && len<MAX_PATH && !ascii_nocase(full,root,n) && (full[n]=='\\' || !full[n]);
}
static int directories(const char *path)
{
    char p[MAX_PATH]; size_t i; fmt(p,sizeof(p),"%s",path);
    for (i=3; ; ++i) if (!p[i] || p[i]=='\\') {
        char c=p[i]; p[i]=0;
        if (!CreateDirectoryA(p,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS) return 0;
        p[i]=c; if (!c) break;
    }
    return 1;
}
static FILE *new_file(const char *dir, const char *name, const void *data, size_t size)
{
    char path[MAX_PATH]; FILE *f;
    fmt(path,sizeof(path),"%s\\%s",dir,name); f=fopen(path,"wb");
    if (f && data) { if (fwrite(data,1,size,f)!=size) { fclose(f); return NULL; } }
    return f;
}
static int new_run(const Config *c, char *dir)
{
    char parent[MAX_PATH]; SYSTEMTIME t; unsigned attempt;
    if (!under_root(c->out,parent) || strlen(parent)>MAX_PATH-85 || !directories(parent)) return 0;
    GetSystemTime(&t);
    for (attempt=0; attempt<1000; ++attempt) {
        fmt(dir,MAX_PATH,"%s\\run_%04u%02u%02uT%02u%02u%02u_%03u_%lu_%u",parent,
            t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,(unsigned long)GetCurrentProcessId(),attempt);
        if (CreateDirectoryA(dir,NULL)) return 1;
        if (GetLastError()!=ERROR_ALREADY_EXISTS) return 0;
    }
    return 0;
}
static void default_output(Config *c)
{
    if (!c->out_explicit) fmt(c->out,sizeof(c->out),"%s\\logs\\%s",root,c->mock ? "gui_selftest" : "runs");
}
static void defaults(Config *c)
{
    memset(c,0,sizeof(*c)); c->delay=100; c->repeat=1; c->seed=1; c->length=32;
    strcpy(c->sn1,"9A85A46B0453"); strcpy(c->sn2,"9A85B9A50453"); strcpy(c->com,"COM47");
    default_output(c); lengths_parse(DEFAULT_LENGTHS,c);
}
static const char *validate(const Config *c)
{
    char path[MAX_PATH];
    if (!serial_valid(c->sn1) || !serial_valid(c->sn2)) return "Serial numbers must each contain exactly 12 hexadecimal digits.";
    if (!ascii_nocase(c->sn1,c->sn2,12)) return "SPI1 and SPI2 must use different JTOOL serial numbers.";
    if (c->uart && !com_path(c->com,path,sizeof(path))) return "COM port must be COM followed by a number (for example COM47).";
    if (!c->uart && !c->confirmed && !c->scan) return "UART is off: explicitly confirm TEST_SPI firmware with both target ports SLAVE.";
    if (!under_root(c->out,path) || strlen(path)>MAX_PATH-85) return "Output parent must be a short path inside test_spi.";
    return NULL;
}
/* The UART reader owns reads and line assembly; status is copied under lock.
 * LEGACY_SCILIN is accepted only for shipped historical firmware using the
 * same scilinREG LIN UART peripheral. Current firmware emits LIN_UART. */
static void uart_line(Uart *u, const char *line)
{
    unsigned long rx,tx,q,ov,ld,e1,e2,un; char spi[24],uart[32],spi1[24]; unsigned baud,max_n; int end=0;
    EnterCriticalSection(&u->lock);
    if (!strncmp(line,"TEST_SPI READY",14)) {
        fmt(u->identity,sizeof(u->identity),"%s",line);
        if (sscanf(line,"TEST_SPI READY spi1=%23s spi2=%23s uart=%31s baud=%u max=%u",spi1,spi,uart,&baud,&max_n)==5 &&
            !strcmp(spi1,"SLAVE") && !strcmp(spi,"SLAVE") && (!strcmp(uart,"LEGACY_SCILIN") || !strcmp(uart,"LIN_UART")) &&
            baud==115200 && max_n>=MAX_N) u->banner=1;
        else u->master=1;
    }
    if (sscanf(line,"STAT rx=%lu tx=%lu queued=%lu overflow=%lu logdrop=%lu spi1err=%lu spi2err=%lu underrun=%lu spi2=%23s uart=%31s%n",
               &rx,&tx,&q,&ov,&ld,&e1,&e2,&un,spi,uart,&end)==10 && end>0) {
        while (isspace((unsigned char)line[end])) ++end;
        if (line[end] || (strcmp(uart,"LEGACY_SCILIN") && strcmp(uart,"LIN_UART"))) { LeaveCriticalSection(&u->lock); return; }
        if (!strcmp(spi,"MASTER")) u->master=1;
        u->slave=!strcmp(spi,"SLAVE"); u->rx=rx; u->tx=tx; u->queued=q;
        u->overflow=ov; u->logdrop=ld; u->spi1err=e1; u->spi2err=e2; u->underrun=un;
        ++u->status_count;
        if (!u->banner && !u->master) fmt(u->identity,sizeof(u->identity),"TEST_SPI STATUS: spi2=%s uart=%s (startup READY not captured)",spi,uart);
    }
    LeaveCriticalSection(&u->lock);
}
static void uart_bytes(Uart *u, const char *data, unsigned n)
{
    unsigned i;
    if (u->raw && (fwrite(data,1,n,u->raw)!=n || fflush(u->raw))) {
        EnterCriticalSection(&u->lock); u->io_error=1; LeaveCriticalSection(&u->lock);
    }
    for (i=0; i<n; ++i) {
        if (data[i]=='\n') { u->line[u->used]=0; uart_line(u,u->line); post_event(1,u->line,NULL,0,0); u->used=0; }
        else if (data[i]!='\r') {
            if (u->used+1<sizeof(u->line)) u->line[u->used++]=data[i];
            else { u->used=0; EnterCriticalSection(&u->lock); u->io_error=1; LeaveCriticalSection(&u->lock); }
        }
    }
}
static DWORD WINAPI uart_thread(void *arg)
{
    Uart *u=(Uart *)arg; char data[512]; DWORD n; OVERLAPPED ov;
    memset(&ov,0,sizeof(ov)); ov.hEvent=CreateEventA(NULL,TRUE,FALSE,NULL);
    if (!ov.hEvent) { EnterCriticalSection(&u->lock); u->io_error=1; LeaveCriticalSection(&u->lock); return 1; }
    if (u->mock && u->fault!=FAULT_NO_BANNER && u->fault!=FAULT_FOREIGN && u->fault!=FAULT_SPI1_HISTORY) {
        fmt(data,sizeof(data),"TEST_SPI READY spi1=SLAVE spi2=%s uart=LIN_UART baud=115200 max=4096\n",
            u->fault==FAULT_MASTER || u->fault==FAULT_BANNER_MASTER ? "MASTER" : "SLAVE");
        uart_bytes(u,data,(unsigned)strlen(data));
    }
    while (WaitForSingleObject(u->stop,0)!=WAIT_OBJECT_0) {
        if (u->mock) {
            HANDLE events[2]={u->stop,u->request};
            if (WaitForMultipleObjects(2,events,FALSE,50)==WAIT_OBJECT_0+1) {
                Result trace; unsigned side,at,j,count;
                LONG rx=InterlockedCompareExchange(&u->mock_rx,0,0), tx=InterlockedCompareExchange(&u->mock_tx,0,0);
                EnterCriticalSection(&u->lock); trace=u->mock_result; u->mock_result.length=0; LeaveCriticalSection(&u->lock);
                for (side=0; side<2 && trace.length; ++side) {
                    count=side ? trace.received : trace.length;
                    for (at=0; at<count; at+=32) {
                        fmt(data,sizeof(data),"%s %08X:",side ? "TX2" : "RX1",at);
                        for (j=at; j<count && j<at+32; ++j) {
                            size_t used=strlen(data); fmt(data+used,sizeof(data)-used," %02X",side ? trace.rx[j] : trace.tx[j]);
                        }
                        strcat(data,"\n"); uart_bytes(u,data,(unsigned)strlen(data));
                    }
                }
                fmt(data,sizeof(data),"STAT rx=%ld tx=%ld queued=%ld overflow=%d logdrop=0 spi1err=%d spi2err=0 underrun=0 spi2=%s uart=LIN_UART\n",
                    rx,tx,rx-tx+(u->fault==FAULT_QUEUED),u->fault==FAULT_STATUS && rx>0,
                    u->fault==FAULT_SPI1_HISTORY ? 4 : 0,u->fault==FAULT_MASTER ? "MASTER" : "SLAVE");
                if (u->fault==FAULT_FOREIGN) strcpy(data,"PRODUCTION READY\nSTATUS OK\n");
                if (u->fault==FAULT_UART_IO) { EnterCriticalSection(&u->lock); u->io_error=1; LeaveCriticalSection(&u->lock); continue; }
                uart_bytes(u,data,(unsigned)strlen(data));
            }
            continue;
        }
        ResetEvent(ov.hEvent); n=0;
        if (!ReadFile(u->port,data,sizeof(data),&n,&ov)) {
            if (GetLastError()!=ERROR_IO_PENDING) break;
            { HANDLE events[2]={u->stop,ov.hEvent};
              if (WaitForMultipleObjects(2,events,FALSE,INFINITE)!=WAIT_OBJECT_0+1) {
                  CancelIo(u->port); GetOverlappedResult(u->port,&ov,&n,TRUE); break;
              }
            }
            if (!GetOverlappedResult(u->port,&ov,&n,FALSE)) break;
        }
        if (n) uart_bytes(u,data,n);
        else WaitForSingleObject(u->stop,10);
    }
    if (WaitForSingleObject(u->stop,0)!=WAIT_OBJECT_0) { EnterCriticalSection(&u->lock); u->io_error=1; LeaveCriticalSection(&u->lock); }
    CloseHandle(ov.hEvent); return 0;
}
static int uart_start(Uart *u, const Config *c, const char *dir)
{
    char path[64]; DCB dcb; COMMTIMEOUTS timeouts;
    memset(u,0,sizeof(*u)); InitializeCriticalSection(&u->lock); u->port=INVALID_HANDLE_VALUE;
    u->mock=c->mock; u->fault=c->fault; u->stop=CreateEventA(NULL,TRUE,FALSE,NULL); u->request=CreateEventA(NULL,FALSE,FALSE,NULL);
    u->raw=new_file(dir,"uart.raw.log",NULL,0);
    if (!u->stop || !u->request || !u->raw) return 0;
    if (!c->mock) {
        if (!com_path(c->com,path,sizeof(path))) return 0;
        u->port=CreateFileA(path,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,NULL);
        if (u->port==INVALID_HANDLE_VALUE) return 0;
        memset(&dcb,0,sizeof(dcb)); dcb.DCBlength=sizeof(dcb);
        if (!GetCommState(u->port,&dcb)) return 0;
        dcb.BaudRate=115200; dcb.ByteSize=8; dcb.Parity=NOPARITY; dcb.StopBits=ONESTOPBIT;
        dcb.fBinary=TRUE; dcb.fParity=FALSE; dcb.fOutxCtsFlow=FALSE; dcb.fOutxDsrFlow=FALSE;
        dcb.fDtrControl=DTR_CONTROL_DISABLE; dcb.fRtsControl=RTS_CONTROL_DISABLE;
        dcb.fDsrSensitivity=FALSE; dcb.fOutX=FALSE; dcb.fInX=FALSE; dcb.fErrorChar=FALSE; dcb.fNull=FALSE; dcb.fAbortOnError=FALSE;
        memset(&timeouts,0,sizeof(timeouts)); timeouts.ReadIntervalTimeout=MAXDWORD;
        timeouts.ReadTotalTimeoutMultiplier=MAXDWORD; timeouts.ReadTotalTimeoutConstant=50; timeouts.WriteTotalTimeoutConstant=500;
        if (!SetCommState(u->port,&dcb) || !SetCommTimeouts(u->port,&timeouts)) return 0;
    }
    u->thread=CreateThread(NULL,0,uart_thread,u,0,NULL); return u->thread!=NULL;
}
static int uart_stop(Uart *u)
{
    int ok=1;
    if (u->stop) SetEvent(u->stop);
    if (u->thread) { WaitForSingleObject(u->thread,INFINITE); CloseHandle(u->thread); }
    if (u->port!=INVALID_HANDLE_VALUE) CloseHandle(u->port);
    if (u->raw && fclose(u->raw)) ok=0;
    if (u->stop) CloseHandle(u->stop);
    if (u->request) CloseHandle(u->request);
    DeleteCriticalSection(&u->lock); return ok;
}
static int uart_status(Uart *u, int initial)
{
    int previous, valid=0; DWORD began=GetTickCount();
    failure_reason[0]=0;
    EnterCriticalSection(&u->lock); previous=u->status_count; LeaveCriticalSection(&u->lock);
    if (u->mock) SetEvent(u->request);
    else {
        OVERLAPPED ov; DWORD written=0; BOOL ok; memset(&ov,0,sizeof(ov)); ov.hEvent=CreateEventA(NULL,TRUE,FALSE,NULL);
        if (!ov.hEvent) { fmt(failure_reason,sizeof(failure_reason),"UART I/O setup failed: STATUS event error %lu.",(unsigned long)GetLastError()); goto diagnostic; }
        EnterCriticalSection(&u->lock);
        ok=WriteFile(u->port,"STATUS\n",7,&written,&ov);
        if (!ok && GetLastError()==ERROR_IO_PENDING) {
            HANDLE events[2]={cancel_event,ov.hEvent}; DWORD wait=WaitForMultipleObjects(2,events,FALSE,1000);
            if (wait!=WAIT_OBJECT_0+1) CancelIo(u->port);
            ok=GetOverlappedResult(u->port,&ov,&written,TRUE);
        }
        LeaveCriticalSection(&u->lock); CloseHandle(ov.hEvent);
        if (!ok || written!=7) { fmt(failure_reason,sizeof(failure_reason),"UART I/O failure writing STATUS: %lu/7 bytes, error %lu.",(unsigned long)written,(unsigned long)GetLastError()); goto diagnostic; }
    }
    while (!stopped() && GetTickCount()-began<2500) {
        EnterCriticalSection(&u->lock);
        if (u->master || u->io_error) valid=-1;
        else if (u->status_count>previous)
            valid=u->slave && !u->overflow && !u->logdrop && !u->spi1err && !u->spi2err && !u->underrun && !u->queued ? 1 : -1;
        LeaveCriticalSection(&u->lock);
        if (valid) break;
        pause_ms(10);
    }
diagnostic:
    EnterCriticalSection(&u->lock);
    if (valid!=1 && !failure_reason[0]) {
        if (stopped()) fmt(failure_reason,sizeof(failure_reason),"UART STATUS check cancelled.");
        else if (u->io_error) fmt(failure_reason,sizeof(failure_reason),"UART I/O failure while reading STATUS or recording UART data.");
        else if (u->master || (u->status_count>previous && !u->slave))
            fmt(failure_reason,sizeof(failure_reason),"Incompatible firmware role/banner; TEST_SPI SPI1=SLAVE and SPI2=SLAVE required.");
        else if (!valid) fmt(failure_reason,sizeof(failure_reason),"No fresh valid STATUS within 2500 ms.");
        else if (u->queued) fmt(failure_reason,sizeof(failure_reason),"Pending payload: queued=%lu byte(s); FIFO must be empty.",u->queued);
        else fmt(failure_reason,sizeof(failure_reason),"Firmware error/drop counters (zero required): spi1err=%lu spi2err=%lu overflow=%lu logdrop=%lu underrun=%lu.",
                 u->spi1err,u->spi2err,u->overflow,u->logdrop,u->underrun);
    }
    report("UART %s: banner=%d spi2=%s rx=%lu tx=%lu queued=%lu overflow=%lu logdrop=%lu spi1err=%lu spi2err=%lu underrun=%lu io_error=%d",
           initial ? "preflight" : "postcase",u->banner,u->master ? "MASTER" : u->slave ? "SLAVE" : "UNKNOWN",
           u->rx,u->tx,u->queued,u->overflow,u->logdrop,u->spi1err,u->spi2err,u->underrun,u->io_error);
    if (valid!=1) report("UART %s failed: %s",initial ? "preflight" : "postcase",failure_reason);
    if (initial) post_event(3,u->identity[0] ? u->identity : failure_reason,NULL,0,0);
    LeaveCriticalSection(&u->lock);
    return valid==1;
}
/* This function and every SDK call run exclusively on the SPI worker. */
static int LoadLibraryJTool32(Spi *s)
{
    if (s->mock) return 1;
    s->dll=LoadLibraryA(dll_path); if (!s->dll) return 0;
#define LOAD(field,name) do { FARPROC p=GetProcAddress(s->dll,name); if (!p) return 0; memcpy(&s->field,&p,sizeof(p)); } while (0)
    LOAD(scan,"DevicesScan"); LOAD(open,"DevOpen"); LOAD(close,"DevClose");
    LOAD(vio,"JSPISetVio"); LOAD(speed,"JSPISetSpeed"); LOAD(transfer,"SPIWriteRead");
#undef LOAD
    return 1;
}
static int spi_open(Spi *s, const Config *c)
{
    int i,count=0,rc; char serial[13]; unsigned j;
    ++s->scan_calls;
    if (s->mock) return 1;
    s->scan(2,&count);
    if (count<2) { report("DevicesScan found %d SPI adapters; two are required.",count); return 0; }
    for (i=0; i<2; ++i) {
        if (stopped()) return 0;
        strcpy(serial,i ? c->sn2 : c->sn1);
        for (j=0; j<12; ++j) serial[j]=(char)toupper((unsigned char)serial[j]);
        s->dev[i]=s->open(2,serial,0);
        if (!s->dev[i]) {
            fmt(failure_reason,sizeof(failure_reason),"SPI%d DevOpen failed: serial=%s Win32=%lu.",i+1,serial,GetLastError());
            report("%s",failure_reason); return 0;
        }
        rc=s->vio(s->dev[i],33);
        if (rc) {
            fmt(failure_reason,sizeof(failure_reason),"SPI%d JSPISetVio(33) failed: serial=%s SDK=%d.",i+1,serial,rc);
            report("%s",failure_reason); return 0;
        }
        rc=s->speed(s->dev[i],0);
        if (rc) {
            fmt(failure_reason,sizeof(failure_reason),"SPI%d JSPISetSpeed(0) failed: serial=%s SDK=%d.",i+1,serial,rc);
            report("%s",failure_reason); return 0;
        }
        report("SPI%d opened serial=%s VIO=33 speed=0.",i+1,serial);
    }
    return 1;
}
static int spi_close(Spi *s)
{
    int i,ok=1;
    for (i=1; i>=0; --i) if (s->dev[i] && !s->close(s->dev[i])) ok=0;
    if (s->dll && ok) FreeLibrary(s->dll);
    return ok;
}
static int transfer(Spi *s, int side, unsigned n, uint8_t *tx, uint8_t *rx)
{
    unsigned i;
    if (side) ++s->read_calls; else ++s->write_calls;
    if (!s->mock) return s->transfer(s->dev[side],side,0,n,tx,rx);
    if (!n || n>MAX_N) return 901;
    if (!side) {
        if (s->fault==FAULT_WRITE) return 902;
        memcpy(s->fifo,tx,n); s->fifo_n=n; s->fifo_pos=0; s->sent+=n; memset(rx,0,n);
        if (s->fault==FAULT_STALE) memset(s->fifo,0,n);
        if (s->fault==FAULT_MUTATE) memset(tx,0,n);
    } else {
        if (s->fault==FAULT_READ || (s->fault==FAULT_READ_LATE && s->read_calls==2)) return 903;
        for (i=0; i<n; ++i) if (tx[i]) return 904;
        if (s->fifo_pos+n>s->fifo_n) return 905;
        memcpy(rx,s->fifo+s->fifo_pos,n);
        if (s->fault==FAULT_MISMATCH && s->fifo_pos==0) rx[0]^=0x80;
        s->fifo_pos+=n; s->consumed+=n;
    }
    return 0;
}
static void exchange(Spi *s, const Config *c, Result *r, int fast)
{
    uint8_t send[MAX_N], scratch[MAX_N]; unsigned n;
    memcpy(send,r->tx,r->length); r->received=0; r->error=0; r->cancelled=0;
    if (stopped()) { r->cancelled=1; compare(r); return; }
    r->error=transfer(s,0,r->length,send,scratch);
    if (!r->error && !fast && pause_ms(c->delay)) r->cancelled=1;
    while (!r->error && !r->cancelled && r->received<r->length) {
        if (stopped()) { r->cancelled=1; break; }
        n=r->length-r->received; if (c->chunk && n>c->chunk) n=c->chunk;
        memset(send,0,n); memset(scratch,0,n);
        r->error=transfer(s,1,n,send,scratch);
        if (!r->error) { memcpy(r->rx+r->received,scratch,n); r->received+=n; }
    }
    compare(r);
}
static int save_case(FILE *status, const char *dir, unsigned ordinal, const Result *r, int uart_ok, DWORD elapsed)
{
    char name[64]; FILE *f; int ok=1;
    fmt(name,sizeof(name),"case_%06u_tx.bin",ordinal); f=new_file(dir,name,r->tx,r->length);
    if (!f) ok=0; else if (fclose(f)) ok=0;
    fmt(name,sizeof(name),"case_%06u_rx.bin",ordinal); f=new_file(dir,name,r->rx,r->received);
    if (!f) ok=0; else if (fclose(f)) ok=0;
    if (fprintf(status,"{\"case\":%u,\"length\":%u,\"received\":%u,\"mismatch_offset\":%d,\"mismatch_count\":%u,\"sdk_error\":%d,\"cancelled\":%s,\"uart_ok\":%s,\"elapsed_ms\":%lu,\"pass\":%s}\n",
        ordinal,r->length,r->received,r->first,r->mismatches,r->error,r->cancelled ? "true" : "false",uart_ok ? "true" : "false",(unsigned long)elapsed,
        !r->error && !r->cancelled && !r->mismatches && uart_ok ? "true" : "false")<0 || fflush(status)) ok=0;
    return ok;
}
static int metadata(FILE *f, const Config *c)
{
    unsigned i;
    fprintf(f,"{\"transport\":\"%s\",\"spi1_serial\":\"%s\",\"spi2_serial\":\"%s\",\"adapters\":\"both MASTER\",\"target\":\"both SLAVE required\",\"spi1_mode\":0,\"spi2_mode\":1,\"vio\":33,\"speed_code\":0,\"nominal_hz\":1000000,\"firstbit_code\":0,\"vcc_calls\":0,\"max_length\":4096,\"guard_ms\":%u,\"read_chunk\":%u,\"repeat\":%u,\"seed\":%u,\"pattern\":\"%s\",\"drain\":\"ceil(N*8000/11520)+100 ms, always\",\"uart_enabled\":%s,\"com\":\"%s\",\"baud\":115200,\"framing\":\"8N1\",\"dtr\":false,\"rts\":false,\"slave_confirmed\":%s,\"mock_fault\":%d,\"lengths\":[",
        c->mock ? "mock" : "JTOOL32",c->sn1,c->sn2,c->delay,c->chunk,c->repeat,c->seed,c->automatic ? "xorshift32 per case with advancing first payload byte" : "user hex",
        c->uart ? "true" : "false",c->uart ? c->com : "",c->confirmed ? "true" : "false",c->fault);
    for (i=0; i<(c->automatic ? c->count : 1); ++i) fprintf(f,"%s%u",i ? "," : "",c->automatic ? c->lengths[i] : c->length);
    fprintf(f,"]}\n"); return !ferror(f);
}
static DWORD WINAPI run_worker(void *arg)
{
    const Config *c=(const Config *)arg; Spi s; Uart u; Result r; char dir[MAX_PATH],name[128];
    FILE *status=NULL,*f; unsigned ordinal=0,rep,index,total=(c->automatic ? c->count*c->repeat : 1);
    int rc=1, uart_started=0, ok; DWORD start=GetTickCount(); const char *error=validate(c);
    memset(&s,0,sizeof(s)); s.mock=c->mock; s.fault=c->fault; dir[0]=0; failure_reason[0]=0;
    if (error) { report("REJECTED: %s",error); goto done; }
    if (!new_run(c,dir)) { report("Cannot create unique run directory under test_spi (error %lu).",(unsigned long)GetLastError()); goto done; }
    fmt(last_run,sizeof(last_run),"%s",dir); run_log=new_file(dir,"session.log",NULL,0);
    status=new_file(dir,"status.jsonl",NULL,0); f=new_file(dir,"metadata.json",NULL,0);
    if (!run_log || !status || !f) { if (f) fclose(f); report("Cannot create run files."); goto done; }
    ok=metadata(f,c); if (fclose(f)) ok=0; if (!ok) goto done;
    report("Run: %s",dir); report("%s | BOTH JTOOLs MASTER | target SPI1 SLAVE mode 0, SPI2 SLAVE mode 1 | raw bytes, no header/padding",c->mock ? "MOCK: no DLL or COM access" : "HARDWARE");
    if (stopped()) { rc=2; goto done; }
    if (c->scan) {
        ++s.scan_calls;
        if (s.mock) report("MOCK scan: %s, %s",c->sn1,c->sn2);
        else {
            int count=0; char *list;
            if (!LoadLibraryJTool32(&s)) { report("Cannot load app-relative jtool.dll (error %lu).",(unsigned long)GetLastError()); goto done; }
            list=s.scan(2,&count); report("DevicesScan(dev_spi=2): count=%d, serials=%.1600s",count,list ? list : "(none)");
        }
        rc=0; goto done;
    }
    if (c->uart) {
        uart_started=1;
        if (!uart_start(&u,c,dir)) {
            fmt(failure_reason,sizeof(failure_reason),"UART I/O failure: open/setup error %lu.",(unsigned long)GetLastError());
            report("%s",failure_reason); post_event(3,failure_reason,NULL,0,0); goto done;
        }
        report("Checking TEST_SPI STATUS signature, SPI2=SLAVE and any captured startup banner (2.5 second timeout).");
        if (!uart_status(&u,1)) { report("ABORT before SPI: %s",failure_reason); goto done; }
    } else {
        f=new_file(dir,"uart.raw.log",NULL,0); if (!f) goto done; if (fclose(f)) goto done;
        post_event(3,"UART absent: user confirmed TEST_SPI, target SPI1 + SPI2 SLAVE.",NULL,0,0);
    }
    if (stopped()) { rc=2; goto done; }
    if (!s.mock && !LoadLibraryJTool32(&s)) { report("Cannot load app-relative jtool.dll (error %lu).",(unsigned long)GetLastError()); goto done; }
    if (!spi_open(&s,c)) { report("Scan, DevOpen(2, serial, 0), VIO=33 or speed=0 failed."); goto done; }
    rc=0;
    for (rep=0; rep<(c->automatic ? c->repeat : 1) && !rc; ++rep) for (index=0; index<(c->automatic ? c->count : 1); ++index) {
        DWORD began=GetTickCount(); int uart_ok=1;
        if (stopped()) { rc=2; break; }
        memset(&r,0,sizeof(r)); r.length=c->automatic ? c->lengths[index] : c->length;
        if (!window && GetTickCount()-start+c->delay+drain_ms(r.length)+(c->uart ? 2500u : 0u)+1000u>=52000) {
            report("52 second CLI budget: insufficient time for next case; batch fewer lengths/repeats."); rc=3; break;
        }
        if (c->automatic) pattern(r.tx,r.length,c->seed,ordinal,1,0); else memcpy(r.tx,c->tx,r.length);
        ++ordinal; exchange(&s,c,&r,0);
        if (c->uart && c->mock) {
            InterlockedExchange(&u.mock_rx,(LONG)s.sent); InterlockedExchange(&u.mock_tx,(LONG)s.consumed);
            EnterCriticalSection(&u.lock); u.mock_result=r; if (r.error==902) u.mock_result.length=0; LeaveCriticalSection(&u.lock);
        }
        if (!r.cancelled && !pause_ms(drain_ms(r.length)) && c->uart) uart_ok=uart_status(&u,0);
        if (stopped()) r.cancelled=1;
        ok=save_case(status,dir,ordinal,&r,uart_ok,GetTickCount()-began);
        report("Case %u/%u: N=%u RX=%u %s mismatch_offset=%d mismatch_count=%u sdk_error=%d UART=%s",ordinal,total,r.length,r.received,
               !r.error && !r.cancelled && !r.mismatches && uart_ok && ok ? "PASS" : "FAIL",r.first,r.mismatches,r.error,uart_ok ? "OK/off" : "FAIL");
        post_event(2,NULL,&r,ordinal,total);
        if (!ok || r.error || r.mismatches || !uart_ok) rc=1;
        if (r.cancelled) rc=2;
        if (rc) break;
    }
done:
    if (!spi_close(&s)) { report("DevClose failed; SDK DLL remains mapped until process exit."); if (!rc) rc=1; }
    if (uart_started && !uart_stop(&u)) { report("UART raw log close failed."); if (!rc) rc=1; }
    if (stopped()) rc=InterlockedCompareExchange(&cli_timeout,0,0) ? 3 : 2;
    if (dir[0]) {
        f=new_file(dir,"summary.json",NULL,0);
        if (f) {
            ok=fprintf(f,"{\"exit_code\":%d,\"cases\":%u,\"planned_cases\":%u,\"scan_calls\":%u,\"write_calls\":%u,\"read_calls\":%u,\"elapsed_ms\":%lu}\n",
                       rc,ordinal,total,s.scan_calls,s.write_calls,s.read_calls,(unsigned long)(GetTickCount()-start))>=0;
            if (fclose(f)) ok=0;
            if (!ok) rc=1;
        } else rc=1;
    }
    if (status && fclose(status)) rc=1;
    fmt(name,sizeof(name),"%s: %u/%u cases. Exit %d. Worker cleanup finished.",rc==0 ? "COMPLETE" : rc==2 ? "STOPPED" : "FAILED",ordinal,total,rc); report("%s",name);
    if (rc==1 && failure_reason[0]) report("FAILED: %s",failure_reason);
    if (run_log) { if (fclose(run_log)) rc=1; run_log=NULL; }
    if (window) PostMessageA(window,WM_FINISH,(WPARAM)rc,0);
    return (DWORD)rc;
}

static int self_test(void)
{
    Config c; Spi s; Result r; Uart u; uint8_t bytes[MAX_N],again[MAX_N]; char text[TEXT_CAP+8],path[64];
    unsigned n,i,j,passed=0; int failures=0;
#define CHECK(x) do { if (x) ++passed; else { printf("FAIL line %d: %s\n",__LINE__,#x); ++failures; } } while (0)
    CHECK(parse_hex("00 12\tAb\r\nff",bytes,&n) && n==4 && bytes[2]==0xab);
    CHECK(parse_hex("0012ABff",bytes,&n) && n==4);
    { const char *bad[]={""," ","0","0 1","00 1","0x12","AA,BB","-1","GG","12;34"};
      for (i=0; i<sizeof(bad)/sizeof(bad[0]); ++i) CHECK(!parse_hex(bad[i],bytes,&n)); }
    memset(text,'A',MAX_N*2); text[MAX_N*2]=0; CHECK(parse_hex(text,bytes,&n) && n==MAX_N);
    text[MAX_N*2]='A'; text[MAX_N*2+1]='A'; text[MAX_N*2+2]=0; CHECK(!parse_hex(text,bytes,&n));
    CHECK(serial_valid("9a85a46b0453")); CHECK(!serial_valid("9A85A46B045")); CHECK(!serial_valid("9A85A46B04533")); CHECK(!serial_valid("9A85A46B045Z"));
    CHECK(number("4294967295",0,0xffffffffu,&n) && n==0xffffffffu); CHECK(!number("4294967296",0,0xffffffffu,&n));
    CHECK(!number("-1",0,4096,&n)); CHECK(!number("1x",0,4096,&n)); CHECK(!number("",0,4096,&n));
    CHECK(!number("999999999999999999999999",0,0xffffffffu,&n));
    CHECK(com_path("COM47",path,sizeof(path)) && !strcmp(path,"\\\\.\\COM47"));
    CHECK(com_path("com256",path,sizeof(path))); CHECK(!com_path("COM0",path,sizeof(path))); CHECK(!com_path("COM47x",path,sizeof(path)));
    defaults(&c); CHECK(c.count==30 && c.lengths[29]==4096);
    CHECK(!strcmp(c.com,"COM47") && !c.uart);
    CHECK(!lengths_parse("1,0",&c)); CHECK(!lengths_parse("4097",&c)); CHECK(!lengths_parse("1,",&c)); CHECK(!lengths_parse(",1",&c));
    CHECK(!lengths_parse("1,,2",&c)); CHECK(lengths_parse("1,17,4096",&c) && c.count==3);
    CHECK(drain_ms(4096)==2945); CHECK(drain_ms(1)==101);
    pattern(bytes,MAX_N,123,0,1,0); pattern(again,MAX_N,123,0,1,0); CHECK(!memcmp(bytes,again,MAX_N));
    pattern(again,MAX_N,123,1,1,0); CHECK(memcmp(bytes,again,MAX_N)!=0);
    memset(&u,0,sizeof(u)); InitializeCriticalSection(&u.lock);
    uart_line(&u,"RX1 00000000: 01 02"); CHECK(!u.banner && !u.status_count);
    uart_line(&u,"STAT rx=0 tx=0 queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=SLAVE uart=LIN_UART");
    CHECK(u.slave && u.status_count==1 && !u.banner);
    uart_line(&u,"TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4096"); CHECK(u.banner && u.slave && !u.master);
    uart_line(&u,"STAT rx=0 tx=0 queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=SLAVE uart=OTHER"); CHECK(u.status_count==1);
    uart_line(&u,"STAT rx=17 tx=17 queued=0 overflow=2 logdrop=3 spi1err=4 spi2err=5 underrun=6 spi2=MASTER uart=LIN_UART");
    CHECK(u.master && !u.slave && u.overflow==2 && u.logdrop==3 && u.spi1err==4 && u.spi2err==5 && u.underrun==6);
    DeleteCriticalSection(&u.lock);
    memset(&u,0,sizeof(u)); InitializeCriticalSection(&u.lock);
    uart_line(&u,"TEST_SPI READY spi1=SLAVEx spi2=SLAVE uart=LIN_UART baud=115200 max=4096"); CHECK(!u.banner && u.master);
    DeleteCriticalSection(&u.lock);
    memset(&u,0,sizeof(u)); InitializeCriticalSection(&u.lock);
    strcpy(text,"TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4096\r\n");
    for (i=0; text[i]; ++i) uart_bytes(&u,text+i,1);
    CHECK(u.banner && !u.used && !u.io_error);
    memset(text,'X',sizeof(u.line)+1); uart_bytes(&u,text,sizeof(u.line)+1); CHECK(u.io_error);
    DeleteCriticalSection(&u.lock);
    defaults(&c);
    for (i=0; i<c.count; ++i) for (j=0; j<4; ++j) {
        static const unsigned chunks[]={0,1,17,4096}; c.chunk=chunks[j];
        memset(&s,0,sizeof(s)); s.mock=1; memset(&r,0,sizeof(r)); r.length=c.lengths[i];
        pattern(r.tx,r.length,777,i,1,0); memcpy(bytes,r.tx,r.length); exchange(&s,&c,&r,1);
        CHECK(!r.error && !r.cancelled && !r.mismatches && r.received==r.length && r.first==-1);
        CHECK(s.write_calls==1 && s.read_calls==(c.chunk ? (r.length+c.chunk-1)/c.chunk : 1) && s.sent==r.length && s.consumed==r.length);
        CHECK(!memcmp(bytes,r.tx,r.length));
    }
    for (i=1; i<=MAX_N; ++i) {
        memset(&s,0,sizeof(s)); s.mock=1; memset(&r,0,sizeof(r)); r.length=i; c.chunk=13;
        pattern(r.tx,i,0,i,1,0); exchange(&s,&c,&r,1);
        CHECK(!r.error && !r.mismatches && r.received==i && s.sent==i && s.consumed==i);
        pattern(bytes,1,0,i-1,1,0); CHECK(bytes[0]!=r.tx[0]);
    }
    for (i=FAULT_MISMATCH; i<=FAULT_READ_LATE; ++i) {
        if (i==FAULT_MASTER || i==FAULT_STATUS) continue;
        memset(&s,0,sizeof(s)); s.mock=1; s.fault=(int)i; memset(&r,0,sizeof(r)); r.length=33; c.chunk=7;
        pattern(r.tx,r.length,111,0,1,0); memcpy(bytes,r.tx,r.length); exchange(&s,&c,&r,1);
        CHECK(!memcmp(bytes,r.tx,r.length));
        if (i==FAULT_MISMATCH) CHECK(r.first==0 && r.mismatches==1 && s.read_calls==5);
        if (i==FAULT_WRITE) CHECK(r.error==902 && s.write_calls==1 && s.read_calls==0 && r.received==0);
        if (i==FAULT_READ) CHECK(r.error==903 && s.write_calls==1 && s.read_calls==1 && r.received==0);
        if (i==FAULT_MUTATE) CHECK(!r.error && !r.mismatches);
        if (i==FAULT_STALE) CHECK(r.mismatches>0);
        if (i==FAULT_READ_LATE) CHECK(r.error==903 && s.read_calls==2 && r.received==7);
    }
    memset(&r,0,sizeof(r)); r.length=4; r.received=4; r.rx[1]=1; r.rx[3]=1; compare(&r); CHECK(r.first==1 && r.mismatches==2);
    r.received=1; compare(&r); CHECK(r.first==1 && r.mismatches==3);
    printf("SELF_TEST %s: %u assertions passed, %d failed. Pure memory; no DLL load, device scan/open or COM access.\n",failures ? "FAIL" : "PASS",passed,failures);
    fflush(stdout); return failures ? 1 : 0;
#undef CHECK
}
static void hex_text(const uint8_t *bytes, unsigned n, char *text)
{
    static const char digits[]="0123456789ABCDEF"; unsigned i,p=0;
    for (i=0; i<n; ++i) {
        text[p++]=digits[bytes[i]>>4]; text[p++]=digits[bytes[i]&15];
        if (i%16==15) { text[p++]='\r'; text[p++]='\n'; } else text[p++]=' ';
    }
    text[p]=0;
}
static void append_log(int id, const char *text)
{
    HWND control=GetDlgItem(window,id); int length=GetWindowTextLengthA(control); char line[2080];
    if (length>LOG_CAP-2200) { SendMessageA(control,EM_SETSEL,0,length/2); SendMessageA(control,EM_REPLACESEL,FALSE,(LPARAM)""); }
    fmt(line,sizeof(line),"%s\r\n",text); SendMessageA(control,EM_SETSEL,(WPARAM)-1,(LPARAM)-1);
    SendMessageA(control,EM_REPLACESEL,FALSE,(LPARAM)line); SendMessageA(control,EM_SCROLLCARET,0,0);
}
static HWND control(const char *cls, const char *text, DWORD style, int id, int x, int y, int w, int h)
{
    HWND ctrl=CreateWindowExA(!strcmp(cls,"EDIT") ? WS_EX_CLIENTEDGE : 0,cls,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,window,(HMENU)(INT_PTR)id,GetModuleHandleA(NULL),NULL);
    SendMessageA(ctrl,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE); return ctrl;
}
static void edit(int id, const char *value, int x, int y, int w)
{
    control("EDIT",value,WS_TABSTOP|ES_AUTOHSCROLL,id,x,y,w,24);
}
static void button(int id, const char *text, int x, int y, int w, DWORD style)
{
    control("BUTTON",text,WS_TABSTOP|style,id,x,y,w,27);
}
static void label(const char *text, int x, int y, int w)
{
    control("STATIC",text,0,0,x,y,w,22);
}
static void busy(int active)
{
    int id; for (id=ID_SN1; id<=ID_LENGTHS; ++id) {
        if (id==ID_STOP || id==ID_SAVE || id>=ID_TX) continue;
        EnableWindow(GetDlgItem(window,id),!active);
    }
    EnableWindow(GetDlgItem(window,ID_LENGTHS),!active); EnableWindow(GetDlgItem(window,ID_STOP),active);
    if (gui_mock) EnableWindow(GetDlgItem(window,ID_MOCK),FALSE);
}
static int get_text(int id, char *out, unsigned cap)
{
    if ((unsigned)GetWindowTextLengthA(GetDlgItem(window,id))>=cap) return 0;
    GetDlgItemTextA(window,id,out,(int)cap); return 1;
}
static int get_number(int id, unsigned low, unsigned high, unsigned *n)
{
    char text[32]; return get_text(id,text,sizeof(text)) && number(text,low,high,n);
}
static void ui_error(const char *text)
{
    SetDlgItemTextA(window,ID_STATUS,text); append_log(ID_LOG,text);
}
static int read_config(Config *c, int automatic, int scan)
{
    char text[TEXT_CAP]; const char *error;
    defaults(c); c->mock=gui_mock || IsDlgButtonChecked(window,ID_MOCK)==BST_CHECKED;
    c->uart=IsDlgButtonChecked(window,ID_UART)==BST_CHECKED; c->confirmed=IsDlgButtonChecked(window,ID_CONFIRM)==BST_CHECKED;
    c->automatic=automatic; c->scan=scan; c->out_explicit=job.out_explicit;
    if (smoke && smoke_stage==4) c->fault=FAULT_SPI1_HISTORY;
    if (smoke && smoke_stage==5) c->fault=FAULT_FOREIGN;
    fmt(c->out,sizeof(c->out),"%s",job.out); default_output(c);
    if (!get_text(ID_SN1,c->sn1,sizeof(c->sn1)) || !get_text(ID_SN2,c->sn2,sizeof(c->sn2)) || !get_text(ID_COM,c->com,sizeof(c->com))) { ui_error("Serial or COM field is too long."); return 0; }
    if (!get_number(ID_DELAY,0,5000,&c->delay) || !get_number(ID_CHUNK,0,MAX_N,&c->chunk) ||
        !get_number(ID_REPEAT,1,1000000,&c->repeat) || !get_number(ID_SEED,0,0xffffffffu,&c->seed)) { ui_error("Invalid guard (0..5000), chunk (0..4096), repeat (1..1000000), or uint32 seed."); return 0; }
    if (automatic) {
        if (!get_text(ID_LENGTHS,text,sizeof(text)) || !lengths_parse(text,c)) { ui_error("Autotest lengths must be comma-separated integers, each 1..4096."); return 0; }
    } else if (!scan && (!get_text(ID_HEX,text,sizeof(text)) || !parse_hex(text,c->tx,&c->length))) { ui_error("Hex input requires 1..4096 complete byte pairs; whitespace only between bytes."); return 0; }
    error=validate(c); if (error) { ui_error(error); return 0; }
    return 1;
}
static void start_job(int automatic, int scan)
{
    Config next;
    if (worker || !read_config(&next,automatic,scan)) return;
    job=next; ResetEvent(cancel_event); busy(1); SetDlgItemTextA(window,ID_STATUS,"Working; Stop and Close cancel cooperatively.");
    SetDlgItemTextA(window,ID_BANNER,scan ? "Scanning adapters on SPI worker..." : "Verifying target firmware / explicit slave confirmation...");
    SendDlgItemMessageA(window,ID_PROGRESS,PBM_SETPOS,0,0);
    worker=CreateThread(NULL,0,run_worker,&job,0,NULL);
    if (!worker) { busy(0); ui_error("Cannot create SPI worker."); }
}
static void generate(void)
{
    char text[TEXT_CAP],fixed[8]; uint8_t data[MAX_N]; unsigned n,seed,value=0;
    int mode=(int)SendDlgItemMessageA(window,ID_PATTERN,CB_GETCURSEL,0,0);
    if (!get_number(ID_LENGTH,1,MAX_N,&n) || !get_number(ID_SEED,0,0xffffffffu,&seed)) { ui_error("Generate length must be 1..4096; seed must be uint32."); return; }
    if (mode==2) {
        if (!get_text(ID_FIXED,fixed,sizeof(fixed)) || strlen(fixed)!=2 || hex_digit(fixed[0])<0 || hex_digit(fixed[1])<0) { ui_error("Fixed byte must be exactly two hex digits."); return; }
        value=(unsigned)(hex_digit(fixed[0])*16+hex_digit(fixed[1]));
    }
    pattern(data,n,seed,0,mode,value); hex_text(data,n,text); SetDlgItemTextA(window,ID_HEX,text);
    SetDlgItemTextA(window,ID_STATUS,"Generated exact raw bytes. Autotest always uses a new seeded pattern per case.");
}
static void save_log(void)
{
    OPENFILENAMEA ofn; char path[MAX_PATH],full[MAX_PATH],text[LOG_CAP+1]; HANDLE file; DWORD written; int n;
    memset(&ofn,0,sizeof(ofn)); fmt(path,sizeof(path),"%s\\gui\\session_%lu.txt",root,(unsigned long)GetTickCount());
    ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=window; ofn.lpstrFilter="Text logs\0*.txt\0\0";
    ofn.lpstrFile=path; ofn.nMaxFile=sizeof(path); ofn.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR; ofn.lpstrDefExt="txt";
    if (smoke) fmt(path,sizeof(path),"%s\\visible_session.txt",last_run);
    else if (!GetSaveFileNameA(&ofn)) return;
    if (!under_root(path,full)) { ui_error("Save Log must stay inside test_spi."); return; }
    file=CreateFileA(full,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) { ui_error("Cannot create log; choose a new filename (no overwrite)."); return; }
    n=GetDlgItemTextA(window,ID_LOG,text,sizeof(text));
    if (!WriteFile(file,text,(DWORD)n,&written,NULL) || written!=(DWORD)n) ui_error("Log write failed.");
    else SetDlgItemTextA(window,ID_STATUS,"Visible session log saved. Full run and raw UART logs are saved automatically.");
    CloseHandle(file);
}
static void layout(int w, int h)
{
    int half=(w-30)/2, low=h-477;
    MoveWindow(GetDlgItem(window,ID_HEX),10,207,w-20,85,TRUE);
    MoveWindow(GetDlgItem(window,ID_LENGTHS),110,336,w-120,24,TRUE);
    MoveWindow(GetDlgItem(window,ID_TX),10,391,half,low/2,TRUE);
    MoveWindow(GetDlgItem(window,ID_RX),20+half,391,half,low/2,TRUE);
    MoveWindow(GetDlgItem(window,ID_UARTLOG),10,401+low/2,half,low-low/2,TRUE);
    MoveWindow(GetDlgItem(window,ID_LOG),20+half,401+low/2,half,low-low/2,TRUE);
    MoveWindow(GetDlgItem(window,ID_STATUS),10,h-57,w-20,23,TRUE);
    MoveWindow(GetDlgItem(window,ID_PROGRESS),10,h-30,w-20,18,TRUE);
    MoveWindow(GetDlgItem(window,ID_BANNER),10,145,w-20,35,TRUE);
}
static void create_ui(void)
{
    char text[TEXT_CAP]; int ids[]={ID_HEX,ID_TX,ID_RX,ID_UARTLOG,ID_LOG}; unsigned i;
    label("BOTH JTOOL adapters are MASTER: SPI1 mode 0 / SPI2 mode 1, MSB first, VIO 3.3 V, nominal 1 MHz.",10,10,980);
    label("Target: test_spi/bench, both SLAVE, LIN UART. default has SPI2 MASTER; root prod/test use the protocol GUI.",10,32,980);
    label("SPI1 serial",10,65,70); edit(ID_SN1,job.sn1,85,61,140);
    label("SPI2 serial",240,65,70); edit(ID_SN2,job.sn2,315,61,140);
    button(ID_SCAN,"Scan",470,60,65,BS_PUSHBUTTON);
    button(ID_UART,"Connect UART",550,60,125,BS_AUTOCHECKBOX); edit(ID_COM,job.com,680,61,85);
    label("LIN 115200 8N1 | DTR/RTS off",775,65,210);
    button(ID_CONFIRM,"I confirm TEST_SPI with both target ports SLAVE (required when UART is off)",10,98,650,BS_AUTOCHECKBOX);
    button(ID_MOCK,gui_mock ? "MOCK (locked this session)" : "MOCK: no hardware",680,98,250,BS_AUTOCHECKBOX);
    control("STATIC","Firmware unverified. UART must provide the complete TEST_SPI SLAVE STATUS; any captured READY must agree.",0,ID_BANNER,10,145,960,35);
    label("Raw hex TX (1..4096 bytes; byte pairs, whitespace allowed; no header, padding, or length prefix)",10,184,980);
    for (i=0; i<sizeof(ids)/sizeof(ids[0]); ++i) {
        HWND e=control("EDIT","",WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_AUTOVSCROLL|(i ? ES_READONLY : 0),ids[i],10,207,960,85);
        SendMessageA(e,EM_SETLIMITTEXT,i>2 ? LOG_CAP : TEXT_CAP,0);
        SendMessageA(e,WM_SETFONT,(WPARAM)GetStockObject(ANSI_FIXED_FONT),TRUE);
    }
    label("Length",10,305,45); edit(ID_LENGTH,"32",58,301,60);
    control("COMBOBOX","",WS_TABSTOP|CBS_DROPDOWNLIST,ID_PATTERN,130,301,120,120);
    SendDlgItemMessageA(window,ID_PATTERN,CB_ADDSTRING,0,(LPARAM)"Increment");
    SendDlgItemMessageA(window,ID_PATTERN,CB_ADDSTRING,0,(LPARAM)"Random");
    SendDlgItemMessageA(window,ID_PATTERN,CB_ADDSTRING,0,(LPARAM)"Fixed byte");
    SendDlgItemMessageA(window,ID_PATTERN,CB_SETCURSEL,1,0); edit(ID_FIXED,"A5",260,301,38);
    button(ID_GENERATE,"Generate",307,300,83,BS_PUSHBUTTON);
    label("Guard ms",400,305,58); fmt(text,sizeof(text),"%u",job.delay); edit(ID_DELAY,text,460,301,55);
    label("Read chunk (0=full)",528,305,125); fmt(text,sizeof(text),"%u",job.chunk); edit(ID_CHUNK,text,656,301,55);
    label("Repeat",723,305,46); fmt(text,sizeof(text),"%u",job.repeat); edit(ID_REPEAT,text,771,301,55);
    label("Seed",838,305,35); fmt(text,sizeof(text),"%u",job.seed); edit(ID_SEED,text,876,301,100);
    label("Test lengths",10,340,90); edit(ID_LENGTHS,DEFAULT_LENGTHS,110,336,860);
    button(ID_SEND,"Send / Read / Compare",10,363,190,BS_PUSHBUTTON);
    button(ID_AUTO,"Autotest",210,363,90,BS_PUSHBUTTON); button(ID_STOP,"Stop",310,363,70,BS_PUSHBUTTON);
    button(ID_SAVE,"Save Log",390,363,85,BS_PUSHBUTTON);
    label("Below: TX | RX, then UART | session log. Full raw logs saved per run.",490,369,490);
    control("STATIC","Ready. Guard and adaptive UART drain apply even with UART off.",0,ID_STATUS,10,730,960,23);
    control(PROGRESS_CLASSA,"",0,ID_PROGRESS,10,758,960,18);
    CheckDlgButton(window,ID_UART,job.uart ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(window,ID_CONFIRM,job.confirmed ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(window,ID_MOCK,gui_mock ? BST_CHECKED : BST_UNCHECKED); generate(); busy(0);
}
/* In-process Win32 harness: drive actual edit/button controls, including close during a job. */
static void smoke_check(int condition, const char *what)
{
    if (!condition) { ++smoke_fail; ui_error(what); }
}
static void click(int id) { SendMessageA(GetDlgItem(window,id),BM_CLICK,0,0); }
static void smoke_tick(void)
{
    char text[TEXT_CAP]; uint8_t data[MAX_N]; unsigned n;
    if (GetTickCount()-smoke_started>15000) { ++smoke_fail; KillTimer(window,1); SendMessageA(window,WM_CLOSE,0,0); return; }
    if (worker) {
        if (smoke_stage==7 && GetTickCount()-smoke_started>500) { click(ID_STOP); smoke_stage=8; }
        if (smoke_stage==9) { KillTimer(window,1); smoke_stage=10; SendMessageA(window,WM_CLOSE,0,0); }
        return;
    }
    switch (smoke_stage) {
    case 0:
        smoke_check(GetDlgItem(window,ID_SN1) && GetDlgItem(window,ID_RX) && GetDlgItem(window,ID_PROGRESS),"Missing real controls");
        get_text(ID_COM,text,sizeof(text)); smoke_check(!strcmp(text,"COM47"),"Default LIN COM port must be COM47");
        CheckDlgButton(window,ID_CONFIRM,BST_CHECKED); SetDlgItemTextA(window,ID_SN1,"xyz"); click(ID_SEND); smoke_check(!worker,"Invalid serial accepted");
        SetDlgItemTextA(window,ID_SN1,"9A85B9A50453"); click(ID_SEND); smoke_check(!worker,"Same serial accepted");
        SetDlgItemTextA(window,ID_SN1,"9A85A46B0453"); SetDlgItemTextA(window,ID_HEX,"0x01"); click(ID_SEND); smoke_check(!worker,"Invalid hex accepted");
        CheckDlgButton(window,ID_CONFIRM,BST_UNCHECKED); SetDlgItemTextA(window,ID_HEX,"01"); click(ID_SEND); smoke_check(!worker,"Missing slave confirmation accepted");
        CheckDlgButton(window,ID_UART,BST_CHECKED); SetDlgItemTextA(window,ID_DELAY,"0"); SetDlgItemTextA(window,ID_CHUNK,"7");
        SendDlgItemMessageA(window,ID_PATTERN,CB_SETCURSEL,0,0); click(ID_GENERATE); get_text(ID_HEX,text,sizeof(text));
        smoke_check(parse_hex(text,data,&n) && n==32 && data[31]==31,"Increment Generate failed");
        SendDlgItemMessageA(window,ID_PATTERN,CB_SETCURSEL,2,0); click(ID_GENERATE); get_text(ID_HEX,text,sizeof(text));
        smoke_check(parse_hex(text,data,&n) && n==32 && data[0]==0xa5 && data[31]==0xa5,"Fixed Generate failed");
        SendDlgItemMessageA(window,ID_PATTERN,CB_SETCURSEL,1,0); click(ID_GENERATE); click(ID_SEND); smoke_check(worker!=NULL,"Compare did not start"); smoke_stage=1; break;
    case 1:
        smoke_check(last_exit==0,"Compare failed"); get_text(ID_RX,text,sizeof(text)); smoke_check(parse_hex(text,data,&n) && n==32,"RX pane missing result");
        get_text(ID_BANNER,text,sizeof(text)); smoke_check(strstr(text,"spi2=SLAVE uart=LIN_UART baud=115200 max=4096")!=NULL,"Current LIN_UART bench banner missing from GUI");
        click(ID_SAVE); get_text(ID_STATUS,text,sizeof(text)); smoke_check(strstr(text,"log saved")!=NULL,"Save Log failed");
        click(ID_SAVE); get_text(ID_STATUS,text,sizeof(text)); smoke_check(strstr(text,"no overwrite")!=NULL,"Save Log overwrote existing file");
        click(ID_SCAN); smoke_check(worker!=NULL,"Scan worker did not start"); smoke_stage=2; break;
    case 2:
        smoke_check(last_exit==0,"Mock scan failed"); SetDlgItemTextA(window,ID_LENGTHS,"1,17,4096"); SetDlgItemTextA(window,ID_CHUNK,"17");
        click(ID_AUTO); smoke_check(worker!=NULL,"Autotest did not start"); smoke_stage=3; break;
    case 3:
        smoke_check(last_exit==0,"Autotest failed");
        smoke_check(SendDlgItemMessageA(window,ID_PROGRESS,PBM_GETPOS,0,0)==1000,"Progress did not finish");
        smoke_check(GetWindowTextLengthA(GetDlgItem(window,ID_UARTLOG))<=LOG_CAP,"UART display exceeded bound");
        smoke_stage=4; click(ID_SEND); break;
    case 4:
        get_text(ID_STATUS,text,sizeof(text));
        smoke_check(last_exit==1 && strstr(text,"Firmware error/drop counters") && strstr(text,"spi1err=4") && !strstr(text,"No fresh"),"Historical error reason missing from final GUI status");
        printf("GUI_HISTORY_STATUS: %s\n",text); fflush(stdout);
        get_text(ID_BANNER,text,sizeof(text)); smoke_check(strstr(text,"TEST_SPI STATUS: spi2=SLAVE")!=NULL,"Valid STATUS identity lost without startup banner");
        smoke_stage=5; click(ID_SEND); break;
    case 5:
        get_text(ID_STATUS,text,sizeof(text));
        smoke_check(last_exit==1 && strstr(text,"No fresh valid STATUS within 2500 ms") && !strstr(text,"spi1err=4"),"Timeout reason missing from final GUI status");
        printf("GUI_TIMEOUT_STATUS: %s\n",text); fflush(stdout);
        get_text(ID_BANNER,text,sizeof(text)); smoke_check(strstr(text,"No fresh valid STATUS")!=NULL,"Missing identity hid the UART timeout reason");
        SetDlgItemTextA(window,ID_LENGTHS,"4096"); SetDlgItemTextA(window,ID_REPEAT,"100"); SetDlgItemTextA(window,ID_DELAY,"1000");
        smoke_stage=7; click(ID_AUTO); break;
    case 8:
        smoke_check(last_exit==2,"Stop did not cancel"); click(ID_AUTO); smoke_stage=9; break;
    default: ++smoke_fail; SendMessageA(window,WM_CLOSE,0,0); break;
    }
}
static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: window=hwnd; create_ui(); if (smoke) { smoke_started=GetTickCount(); SetTimer(hwnd,1,50,NULL); } return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO *)lp)->ptMinTrackSize.x=1010; ((MINMAXINFO *)lp)->ptMinTrackSize.y=740; return 0;
    case WM_SIZE: if (wp!=SIZE_MINIMIZED) layout(LOWORD(lp),HIWORD(lp)); return 0;
    case WM_COMMAND:
        if (HIWORD(wp)!=BN_CLICKED) break;
        switch (LOWORD(wp)) {
        case ID_SEND: start_job(0,0); break;
        case ID_AUTO: start_job(1,0); break;
        case ID_SCAN: start_job(0,1); break;
        case ID_GENERATE: generate(); break;
        case ID_STOP: SetEvent(cancel_event); SetDlgItemTextA(hwnd,ID_STATUS,"Stopping; waiting for active SDK call and handle cleanup..."); break;
        case ID_SAVE: save_log(); break;
        default: break;
        } return 0;
    case WM_EVENT: {
        Event *e=(Event *)lp;
        if (e->kind==0 || e->kind==1) append_log(e->kind ? ID_UARTLOG : ID_LOG,e->text);
        if (e->kind==3) SetDlgItemTextA(hwnd,ID_BANNER,e->text[0] ? e->text : "Firmware identity unavailable.");
        if (e->kind==2) {
            char text[TEXT_CAP]; hex_text(e->result.tx,e->result.length,text); SetDlgItemTextA(hwnd,ID_TX,text);
            hex_text(e->result.rx,e->result.received,text); SetDlgItemTextA(hwnd,ID_RX,text);
            SendDlgItemMessageA(hwnd,ID_PROGRESS,PBM_SETRANGE32,0,1000);
            SendDlgItemMessageA(hwnd,ID_PROGRESS,PBM_SETPOS,e->b ? (WPARAM)((uint64_t)e->a*1000/e->b) : 0,0);
            fmt(text,sizeof(text),"Case %u/%u | RX %u/%u | mismatch offset %d, count %u | SDK error %d",e->a,e->b,e->result.received,e->result.length,e->result.first,e->result.mismatches,e->result.error);
            SetDlgItemTextA(hwnd,ID_STATUS,text);
        }
        free(e); InterlockedDecrement(&pending_events); return 0;
    }
    case WM_FINISH:
        if (worker) { WaitForSingleObject(worker,INFINITE); CloseHandle(worker); worker=NULL; }
        last_exit=(int)wp; busy(0);
        SetDlgItemTextA(hwnd,ID_STATUS,wp==0 ? "Complete. All handles closed; results saved in the run directory shown in session log." : wp==2 ? "Stopped. Partial results saved; no automatic read retry." : "Failed. See session log and saved TX/RX files; no automatic retry.");
        if (wp==1 && failure_reason[0]) { char text[560]; fmt(text,sizeof(text),"Failed: %s",failure_reason); SetDlgItemTextA(hwnd,ID_STATUS,text); }
        if (closing) { if (smoke) smoke_check(smoke_stage==10 && last_exit==2,"Close did not wait for cancellation"); DestroyWindow(hwnd); } return 0;
    case WM_TIMER: if (smoke) smoke_tick(); return 0;
    case WM_CLOSE:
        if (worker) { closing=1; SetEvent(cancel_event); busy(1); SetDlgItemTextA(hwnd,ID_STATUS,"Closing after worker cancellation and handle cleanup..."); }
        else DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY: PostQuitMessage(smoke ? smoke_fail!=0 : 0); return 0;
    default: break;
    }
    return DefWindowProcA(hwnd,msg,wp,lp);
}
static void usage(void)
{
    const char *text=
        "spi_bench.exe                      GUI (no hardware access until an action)\n"
        "spi_bench.exe --mock               GUI, mock locked for this session\n"
        "spi_bench.exe --gui-smoke          Automated real-controls GUI test, mock only\n"
        "spi_bench.exe --self-test          Pure-memory parser/engine/fault tests, no DLL or COM\n"
        "spi_bench.exe --self-test-banner   Focused banner and output-default regressions, memory only\n"
        "spi_bench.exe --test [--mock] --spi1 SN --spi2 SN [options]\n"
        "  --lengths 1,2,...  (default: boundary cases through 4096; every 1..4096 is valid)\n"
        "  --repeat N        1..1000000, default 1; repeat the entire list\n"
        "  --seed N          uint32, default 1; deterministic fresh pattern per case\n"
        "  --delay-ms N      SPI1-to-SPI2 guard, 0..5000, default 100\n"
        "  --read-chunk N    0=one N-byte read; 1..4096=separate CS reads, default 0\n"
        "  --com COM47       Optional LIN UART: 115200 8N1, DTR/RTS disabled\n"
        "  --slave-confirmed Required without UART, including mock CLI\n"
        "  --out-dir PATH    Parent INSIDE test_spi; unique new run directory, no overwrite\n"
        "  --mock-fault mismatch|write|read|mutate|master|status|stale|read-late|no-banner|foreign|banner-master (requires --mock)\n"
        "               spi1-history|uart-io|queued also exercise preflight diagnostics\n"
        "Default output: test_spi/logs/runs for hardware; test_spi/logs/gui_selftest for mock.\n"
        "Defaults: SPI1 9A85A46B0453 mode0, SPI2 9A85B9A50453 mode1, both JTOOLs MASTER.\n"
        "Target: test_spi/bench, both ports SLAVE, LIN_UART. test_spi/default has SPI2 MASTER and is incompatible.\n"
        "Root prod/test use the separate protocol GUI. LEGACY_SCILIN is a historical name for the same LIN UART.\n"
        "UART requires the full TEST_SPI zero-error SLAVE STATUS signature; any captured READY must agree. No CLEAR.\n"
        "Always pause ceil(N*8000/11520)+100 ms after each case, independent of guard.\n"
        "Exit: 0 pass, 1 fail/rejected, 2 cancelled, 3 CLI time budget, 64 bad arguments.\n"
        "CLI has a 52-second cooperative budget; batch lengths/repeats. SDK calls cannot be forcibly interrupted.\n";
    fwrite(text,1,strlen(text),stdout); fflush(stdout);
}
static int parse_args(int argc, char **argv, Config *c, int *cli)
{
    int i; const char *a,*v; *cli=0;
    for (i=1; i<argc; ++i) {
        a=argv[i];
        if (!strcmp(a,"--test")) { *cli=1; c->automatic=1; continue; }
        if (!strcmp(a,"--mock")) { c->mock=1; continue; }
        if (!strcmp(a,"--gui-smoke")) { smoke=1; c->mock=1; continue; }
        if (!strcmp(a,"--slave-confirmed")) { c->confirmed=1; continue; }
        if (i+1==argc) return 0;
        v=argv[++i];
        if (!strcmp(a,"--spi1") || !strcmp(a,"--spi2")) {
            if (!serial_valid(v)) return 0;
            strcpy(!strcmp(a,"--spi1") ? c->sn1 : c->sn2,v);
        } else if (!strcmp(a,"--lengths")) { if (!lengths_parse(v,c)) return 0; }
        else if (!strcmp(a,"--repeat")) { if (!number(v,1,1000000,&c->repeat)) return 0; }
        else if (!strcmp(a,"--seed")) { if (!number(v,0,0xffffffffu,&c->seed)) return 0; }
        else if (!strcmp(a,"--delay-ms")) { if (!number(v,0,5000,&c->delay)) return 0; }
        else if (!strcmp(a,"--read-chunk")) { if (!number(v,0,MAX_N,&c->chunk)) return 0; }
        else if (!strcmp(a,"--com")) { if (strlen(v)>=sizeof(c->com)) return 0; strcpy(c->com,v); c->uart=1; }
        else if (!strcmp(a,"--out-dir")) { if (strlen(v)>=sizeof(c->out)) return 0; strcpy(c->out,v); c->out_explicit=1; }
        else if (!strcmp(a,"--mock-fault")) {
            const char *faults[]={"none","mismatch","write","read","mutate","master","status","stale","read-late","no-banner","foreign","banner-master","spi1-history","uart-io","queued"}; unsigned j;
            for (j=1; j<sizeof(faults)/sizeof(faults[0]); ++j) if (!strcmp(v,faults[j])) break;
            if (j==sizeof(faults)/sizeof(faults[0])) return 0;
            c->fault=(int)j;
        } else return 0;
    }
    default_output(c); return !(smoke && *cli) && (!c->fault || (c->mock && *cli));
}
static int banner_self_test(void)
{
    const struct { const char *line; int accepted; } cases[]={
        {"TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4096",1},
        {"TEST_SPI READY spi1=SLAVE spi2=MASTER uart=LIN_UART baud=115200 max=4096",0},
        /* Shipped same-LIN banners remain readable; MASTER must still fail. */
        {"TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LEGACY_SCILIN baud=115200 max=4096",1},
        {"TEST_SPI READY spi1=SLAVE spi2=MASTER uart=LEGACY_SCILIN baud=115200 max=4096",0},
        {"TEST_SPI READY spi1=MASTER spi2=SLAVE uart=LIN_UART baud=115200 max=4096",0},
        {"TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=OTHER baud=115200 max=4096",0},
        {"TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UARTx baud=115200 max=4096",0},
        {"TEST_SPI READY spi1=SLAVE spi2=SLAVE baud=115200 max=4096",0},
        {"TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=9600 max=4096",0},
        {"TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4095",0}
    };
    Uart u; Config c; unsigned i,j,passed=0; int failures=0,cli;
    char *real[]={"bench","--test"}, *mock[]={"bench","--test","--mock"};
    char *explicit[]={"bench","--out-dir","chosen-run-parent","--test","--mock"};
#define CHECK(x) do { if (x) ++passed; else { printf("FAIL line %d: %s\n",__LINE__,#x); ++failures; } } while (0)
    for (i=0; i<sizeof(cases)/sizeof(cases[0]); ++i) {
        memset(&u,0,sizeof(u)); InitializeCriticalSection(&u.lock);
        for (j=0; cases[i].line[j]; ++j) uart_bytes(&u,cases[i].line+j,1);
        uart_bytes(&u,"\r\n",2);
        CHECK(u.banner==cases[i].accepted && u.master==!cases[i].accepted && !u.used && !u.io_error);
        CHECK(!strcmp(u.identity,cases[i].line));
        uart_line(&u,"STAT rx=0 tx=0 queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=SLAVE uart=LIN_UART");
        CHECK(u.slave && u.status_count==1 && u.master==!cases[i].accepted);
        if (cases[i].accepted) {
            uart_line(&u,"STAT rx=0 tx=0 queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=MASTER uart=LIN_UART");
            CHECK(u.master && !u.slave);
        }
        DeleteCriticalSection(&u.lock);
    }
    /* Historical same-LIN STATUS can identify a running image without READY. */
    memset(&u,0,sizeof(u)); InitializeCriticalSection(&u.lock);
    uart_line(&u,"STAT rx=0 tx=0 queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=SLAVE uart=LEGACY_SCILIN");
    CHECK(u.slave && u.status_count==1 && !u.banner && !u.master);
    uart_line(&u,"STAT rx=0 tx=0 queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=MASTER uart=LEGACY_SCILIN");
    CHECK(u.master && !u.slave && u.status_count==2);
    DeleteCriticalSection(&u.lock);
    defaults(&c); CHECK(parse_args(2,real,&c,&cli) && cli && !c.out_explicit && !strcmp(c.out,"\\logs\\runs"));
    defaults(&c); CHECK(parse_args(3,mock,&c,&cli) && cli && !c.out_explicit && !strcmp(c.out,"\\logs\\gui_selftest"));
    c.mock=0; default_output(&c); CHECK(!strcmp(c.out,"\\logs\\runs"));
    c.mock=1; default_output(&c); CHECK(!strcmp(c.out,"\\logs\\gui_selftest"));
    defaults(&c); CHECK(parse_args(5,explicit,&c,&cli) && c.out_explicit && !strcmp(c.out,"chosen-run-parent"));
    c.mock=0; default_output(&c); CHECK(!strcmp(c.out,"chosen-run-parent"));
    printf("BANNER_SELF_TEST %s: %u assertions passed, %d failed. LIN_UART and historical same-LIN label, MASTER rejection, defaults; no DLL or COM.\n",failures ? "FAIL" : "PASS",passed,failures);
    fflush(stdout); return failures ? 1 : 0;
#undef CHECK
}
static BOOL WINAPI console_signal(DWORD signal)
{
    if (signal==CTRL_C_EVENT || signal==CTRL_BREAK_EVENT || signal==CTRL_CLOSE_EVENT) { SetEvent(cancel_event); return TRUE; }
    return FALSE;
}
int main(int argc, char **argv)
{
    int cli,i; char exe[MAX_PATH],*slash; DWORD code; MSG msg; WNDCLASSA wc; INITCOMMONCONTROLSEX controls;
    if (argc==2 && !strcmp(argv[1],"--self-test-banner")) return banner_self_test();
    if (argc==2 && !strcmp(argv[1],"--self-test")) { int result=banner_self_test(); return self_test() || result; }
    if (argc==2 && (!strcmp(argv[1],"--help") || !strcmp(argv[1],"-h"))) { usage(); return 0; }
    if (!GetModuleFileNameA(NULL,exe,sizeof(exe)) || strlen(exe)>=sizeof(exe)-1) return 1;
    slash=strrchr(exe,'\\'); if (!slash) return 1; *slash=0; fmt(dll_path,sizeof(dll_path),"%s\\jtool.dll",exe);
    strcpy(root,exe); for (i=0; i<2; ++i) { slash=strrchr(root,'\\'); if (!slash) return 1; *slash=0; }
    defaults(&job);
    if (!parse_args(argc,argv,&job,&cli)) { usage(); return 64; }
    cancel_event=CreateEventA(NULL,TRUE,FALSE,NULL); if (!cancel_event) return 1;
    if (cli) {
        SetConsoleCtrlHandler(console_signal,TRUE); worker=CreateThread(NULL,0,run_worker,&job,0,NULL);
        if (!worker) { CloseHandle(cancel_event); return 1; }
        if (WaitForSingleObject(worker,52000)==WAIT_TIMEOUT) { InterlockedExchange(&cli_timeout,1); SetEvent(cancel_event); WaitForSingleObject(worker,INFINITE); }
        GetExitCodeThread(worker,&code); CloseHandle(worker); CloseHandle(cancel_event); return (int)code;
    }
    gui_mock=job.mock; memset(&controls,0,sizeof(controls)); controls.dwSize=sizeof(controls); controls.dwICC=ICC_PROGRESS_CLASS;
    InitCommonControlsEx(&controls); memset(&wc,0,sizeof(wc)); wc.lpfnWndProc=window_proc; wc.hInstance=GetModuleHandleA(NULL);
    wc.hCursor=LoadCursor(NULL,IDC_ARROW); wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1); wc.lpszClassName="TestSpiRawBench";
    if (!RegisterClassA(&wc)) { CloseHandle(cancel_event); return 1; }
    window=CreateWindowExA(0,wc.lpszClassName,gui_mock ? "TEST_SPI raw byte bench - MOCK (no hardware)" : "TEST_SPI raw byte bench - two JTOOL masters",
                          WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1040,840,NULL,NULL,wc.hInstance,NULL);
    if (!window) { CloseHandle(cancel_event); return 1; }
    ShowWindow(window,SW_SHOW); UpdateWindow(window);
    while (GetMessageA(&msg,NULL,0,0)>0) { if (!IsDialogMessageA(window,&msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); } }
    CloseHandle(cancel_event); window=NULL;
    if (smoke) report("GUI_SMOKE %s: real controls 101..128, validation, generate patterns, compare, mock scan, autotest, progress, Save Log (no overwrite), Stop, cooperative Close; failures=%d",smoke_fail ? "FAIL" : "PASS",smoke_fail);
    return (int)msg.wParam;
}
