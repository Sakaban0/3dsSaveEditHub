#include <bearssl.h>
#define NET_DIAG "NET06"
#include <netdb.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <poll.h>
#include <malloc.h>
#include <3ds/services/sslc.h>
#include <3ds/services/soc.h>
static const br_x509_trust_anchor roots[]={
#include "trust.inc"
};
typedef struct {
    br_ssl_client_context client;
    br_x509_minimal_context cert;
    br_sslio_context io;
    unsigned char tls[BR_SSL_BUFSIZE_BIDI],buf[4096];
    char url[4096],host[256],line[4096],redirect[4096];
    int fd,pos,end,err;
    const char *stage,*kind;
    bool canceled;
    u32 received;
    time_t validationTime;
    FILE *log;
} Network;
static void netLog(Network *n,const char *fmt,...){
    if(!n->log)return;
    char date[32];camStamp(date,"%Y-%m-%d %H:%M:%S");
    fprintf(n->log,"[%s] %s ",date,n->kind);
    va_list args;va_start(args,fmt);vfprintf(n->log,fmt,args);va_end(args);
    fputc('\n',n->log);fflush(n->log);
}
static int netWait(Network *n,int events,u64 start){
    struct pollfd p={n->fd,events,0};
    while(svcGetSystemTick()-start<15ULL*SYSCLOCK_ARM11){
        hidScanInput();
        if(hidKeysDown()&KEY_B){n->canceled=true;return -1;}
        int r=poll(&p,1,100);
        if(r>0)return p.revents;
        if(r<0&&errno!=EINTR){n->err=errno;return -1;}
        musicUpdate();
    }
    n->err=ETIMEDOUT;return -1;
}
static int netIO(Network *n,void *buf,size_t len,bool write){
    u64 start=svcGetSystemTick();
    for(;;){
        int r=write?send(n->fd,buf,len,0):recv(n->fd,buf,len,0);
        if(r>0)return r;
        if(!r){n->err=ECONNRESET;return -1;}
        if(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR){n->err=errno;return -1;}
        if(netWait(n,write?POLLOUT:POLLIN,start)<0)return -1;
    }
}
static int netRead(void *n,unsigned char *p,size_t len){return netIO(n,p,len,false);}
static int netWrite(void *n,const unsigned char *p,size_t len){return netIO(n,(void*)p,len,true);}
// SOC's SO_ERROR payload may still contain the native -26 even after
// poll reports writability. libctru converts syscall errors, not this payload.
static bool connectPending(int value){
    return value==-26||value==EINPROGRESS||value==EALREADY||value==EWOULDBLOCK;
}
static bool finishConnect(Network *n){
    u64 start=svcGetSystemTick();
    int last=0;
    for(;;){
        n->stage="TCP-poll";
        int events=netWait(n,POLLOUT,start);
        if(events<0)return false;
        n->stage="TCP-state";
        int err=0;socklen_t len=sizeof err;
        if(getsockopt(n->fd,SOL_SOCKET,SO_ERROR,&err,&len)<0){n->err=errno;return false;}
        if(err!=last){
            netLog(n,"poll=0x%X SO_ERROR=%d",events,err);
            last=err;
        }
        if(err&&!connectPending(err)){n->err=err;return false;}
        if(!err&&(events&POLLOUT)&&!(events&(POLLERR|POLLHUP|POLLNVAL)))return true;
        // Confirm a stale in-progress result without issuing another connect.
        struct sockaddr_in peer={0};
        len=sizeof peer;
        if(getpeername(n->fd,(struct sockaddr*)&peer,&len)==0&&peer.sin_port){
            netLog(n,"TCP peer confirmed");
            return true;
        }
        if(!err&&(events&(POLLERR|POLLHUP|POLLNVAL))){n->err=ECONNABORTED;return false;}
        svcSleepThread(10000000LL);
    }
}
static bool netConnect(Network *n,unsigned port){
    n->stage="DNS";
    struct hostent *info;
    for(int attempt=1;;attempt++){
        info=gethostbyname(n->host);
        if(info&&info->h_addrtype==AF_INET&&info->h_length==4&&
           info->h_addr_list&&info->h_addr_list[0]){
            n->err=0;
            break;
        }
        n->err=info?NO_DATA:h_errno;
        netLog(n,"DNS host=%s attempt=%d error=%d",n->host,attempt,n->err);
        if(attempt>=3)return false;
        for(int i=0;i<attempt*20;i++){
            hidScanInput();
            if(hidKeysDown()&KEY_B){n->canceled=true;return false;}
            musicUpdate();
            svcSleepThread(50000000LL);
        }
    }
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;addr.sin_port=htons(port);
    memcpy(&addr.sin_addr,info->h_addr_list[0],4);
    n->stage="Socket";
    n->fd=socket(AF_INET,SOCK_STREAM,0);
    if(n->fd<0){n->err=errno;return false;}
    n->stage="Nonblock";
    if(fcntl(n->fd,F_SETFL,O_NONBLOCK)<0){n->err=errno;return false;}
    n->stage="Connect";
    if(connect(n->fd,(struct sockaddr*)&addr,sizeof addr)<0){
        int err=errno;
        netLog(n,"connect errno=%d",err);
        if(!connectPending(err)){n->err=err;return false;}
        if(!finishConnect(n))return false;
    }
    netLog(n,"TCP connected");
    return true;
}
// Bound the wire length separately from the fields we need to retain.
// Large browser-only headers (notably GitHub's CSP) may span many reads.
static bool netReadLine(Network *n,bool header){
    size_t used=0;
    bool skip=false,cr=false;
    for(size_t wire=0;wire<65536;wire++){
        if(n->pos==n->end){
            n->pos=0;n->end=br_sslio_read(&n->io,n->buf,sizeof n->buf);
            if(n->end<=0){n->stage="Read";return false;}
        }
        char c=n->buf[n->pos++];
        if(cr){
            if(c!='\n'){n->stage="LineEnd";return false;}
            n->line[used]=0;
            if(skip&&wire>=sizeof n->line)netLog(n,"skipped header value bytes=%lu",(unsigned long)(wire-1-used));
            return true;
        }
        if(c=='\r'){cr=true;continue;}
        if(!c||c=='\n'){n->stage="LineEnd";return false;}
        if(skip)continue;
        if(used+1>=sizeof n->line){n->stage="LineSize";return false;}
        if(header&&c==':'&&!memchr(n->line,':',used)){
            n->line[used]=0;
            skip=strcasecmp(n->line,"Location")&&strcasecmp(n->line,"Content-Length")&&
                 strcasecmp(n->line,"Transfer-Encoding");
        }
        n->line[used++]=c;
    }
    n->stage="LineLimit";return false;
}
static bool netLine(Network *n){return netReadLine(n,false);}
static bool netBody(Network *n,u8 *out,u32 capacity,bool chunked,u32 length){
    n->stage="Body";
    u32 last=0;
    do{
        if(chunked){
            if(!netLine(n)||!isxdigit((unsigned char)n->line[0]))return false;
            char *tail;length=strtoul(n->line,&tail,16);
            if(*tail&&*tail!=';')return false;
            if(!length)break;
        }
        if(length>capacity-n->received)return false;
        while(length){
            int k=n->end-n->pos;
            if(k>0){
                if((u32)k>length)k=length;
                memcpy(out+n->received,n->buf+n->pos,k);n->pos+=k;
            }else{
                k=br_sslio_read(&n->io,out+n->received,length);
                if(k<=0)return false;
            }
            length-=k;n->received+=k;
            if(n->received-last>=32768){
                last=n->received;
                musicUpdate();hidScanInput();
                if(hidKeysDown()&KEY_B){n->canceled=true;return false;}
                progressFrame(tr(up.fresh?"install_new":"apply"),tr("receiving"),last/1024,(capacity+1023)/1024,false);
            }
        }
        if(chunked&&(!netLine(n)||*n->line))return false;
    }while(chunked);
    return n->received>0;
}
static bool netRequest(Network *n,u8 *out,u32 capacity){
    n->pos=n->end=0;n->redirect[0]=0;n->stage="URL";
    char *host=n->url+8,*path=strpbrk(host,"/?");
    size_t hn=path?(size_t)(path-host):strlen(host);
    if(!hn||hn>=sizeof n->host)return false;
    memcpy(n->host,host,hn);n->host[hn]=0;
    char *colon=strchr(n->host,':');unsigned port=443;
    if(colon){
        *colon++=0;char *end;
        port=strtoul(colon,&end,10);if(*end||!port||port>65535)return false;
    }
    if(!n->host[0])return false;
    netLog(n,"host=%s port=%u",n->host,port);
    if(!netConnect(n,port))return false;
    n->stage="RNG";
    unsigned char seed[48];
    Result r=sslcGenerateRandomData(seed,sizeof seed);
    if(r){n->err=r;return false;}
    n->stage="TLS";
    br_ssl_client_init_full(&n->client,&n->cert,roots,sizeof roots/sizeof roots[0]);
    br_ssl_engine_context *engine=&n->client.eng;
    br_ssl_engine_set_versions(engine,BR_TLS12,BR_TLS12);
    br_ssl_engine_inject_entropy(engine,seed,sizeof seed);
    time_t now=time(NULL);
    n->validationTime=now;
    if(now<=0){n->stage="CLOCK";up.clockError=true;return false;}
    netLog(n,"X509 host=%s unix=%llu",n->host,(unsigned long long)now);
    br_x509_minimal_set_time(&n->cert,719528+now/86400,now%86400);
    br_ssl_engine_set_buffer(engine,n->tls,sizeof n->tls,1);
    if(!br_ssl_client_reset(&n->client,n->host,0))return false;
    br_sslio_init(&n->io,engine,netRead,n,netWrite,n);
    const char *suffix=" HTTP/1.1\r\nHost: ";
    const char *headers="\r\nUser-Agent: SaveEditHub/" SAVEEDITHUB_VERSION "\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n";
    if(!path)path="/";
    if(br_sslio_write_all(&n->io,*path=='?'?"GET /":"GET ",*path=='?'?5:4)||
       br_sslio_write_all(&n->io,path,strlen(path))||br_sslio_write_all(&n->io,suffix,strlen(suffix))||
       br_sslio_write_all(&n->io,host,hn)||br_sslio_write_all(&n->io,headers,strlen(headers))||
       br_sslio_flush(&n->io))return false;
    n->stage="Header";
    unsigned status=0;
    if(!netLine(n)||sscanf(n->line,"HTTP/1.%*u %u",&status)!=1)return false;
    netLog(n,"HTTP %u",status);
    bool chunked=false,hasLength=false;
    u32 length=0;
    for(int i=0;;i++){
        if(i>=128){n->stage="HeaderCount";return false;}
        if(!netReadLine(n,true))return false;
        if(!*n->line)break;
        char *v=strchr(n->line,':');if(!v)return false;
        *v++=0;while(*v==' '||*v=='\t')v++;
        if(!strcasecmp(n->line,"Location"))strcpy(n->redirect,v);
        if(!strcasecmp(n->line,"Content-Length")){
            char *end;length=strtoul(v,&end,10);
            if(!*v||*end||hasLength)return false;
            hasLength=true;
        }
        if(!strcasecmp(n->line,"Transfer-Encoding")){
            if(strcasecmp(v,"chunked"))return false;
            chunked=true;
        }
    }
    if(status==301||status==302||status==303||status==307||status==308){
        n->stage="Redirect";
        if(n->redirect[0]=='/'&&n->redirect[1]!='/'){
            if(8+hn+strlen(n->redirect)>=sizeof n->url)return false;
            strcpy(n->url+8+hn,n->redirect);
        }else if(httpsUrl(n->redirect))strcpy(n->url,n->redirect);
        else return false;
        return httpsUrl(n->url);
    }
    if(status!=200){n->stage="HTTP";n->err=status;return false;}
    if(!chunked&&!hasLength)return false;
    return netBody(n,out,capacity,chunked,length);
}
static FILE *openNetLog(void){
    char stamp[32],path[128];camStamp(stamp,"%Y-%m-%d");
    snprintf(path,sizeof path,CAMERA_LOG_DIR "/%s_" NET_DIAG ".log",stamp);
    return fopen(path,"a");
}
// Retry only transport loss. Close each socket before waiting and restart
// the GET at byte zero, retaining the current redirect target.
static bool requestWithRetry(Network *n,u8 *buf,u32 cap){
    for(int attempt=1;;attempt++){
        n->fd=-1;n->err=0;n->received=0;
        bool ok=netRequest(n,buf,cap);
        if(n->fd>=0)closesocket(n->fd);
        if(ok||n->canceled)return ok;
        if(n->err==ENETDOWN&&strcmp(n->stage,"HTTP"))up.networkDown=true;
        else if(strcmp(n->stage,"DNS"))up.networkDown=false;
        if(!up.networkDown)return false;
        netLog(n,"network down attempt=%d host=%s stage=%s errno=%d bytes=%lu",
               attempt,n->host,n->stage,n->err,(unsigned long)n->received);
        if(attempt>=3||n->err!=ENETDOWN)return false;
        progressFrame(tr("check"),tr("reconnect"),attempt,3,false);
        for(int i=0;i<40*attempt;i++){
            hidScanInput();
            if(hidKeysDown()&KEY_B){n->canceled=true;up.networkDown=false;return false;}
            musicUpdate();
            svcSleepThread(50000000LL);
        }
    }
}
static bool fetchUpdate(const char *url,u8 *buf,u32 cap,u32 *length){
    up.status[0]=0;up.clockError=up.certDate=up.networkDown=false;
    progressFrame(tr("check"),tr("connecting"),0,1,false);
    Network *n=calloc(1,sizeof *n);
    if(!n){strcpy(up.status,"RAM");return false;}
    n->kind=cap==4096?"JSON":"ZIP";n->stage="RAM";
    mkdir("sdmc:/3ds",0777);mkdir(CAMERA_LOG_ROOT,0777);mkdir(CAMERA_LOG_DIR,0777);
    n->log=openNetLog();
    netLog(n,"SaveEditHub v%s " NET_DIAG " %s",SAVEEDITHUB_VERSION,camModel());
    strcpy(n->url,url);
    bool done=false,soc=false,ssl=false;
    u32 *mem=memalign(4096,1024*1024);
    if(!mem)goto finish;
    n->stage="SOC";n->err=socInit(mem,1024*1024);
    if(n->err)goto finish;
    soc=true;
    n->stage="SSL";n->err=sslcInit(0);
    if(n->err)goto finish;
    ssl=true;
    for(int hop=0;hop<6;hop++){
        if(!requestWithRetry(n,buf,cap))break;
        up.networkDown=false;
        if(n->received){*length=n->received;done=true;break;}
    }
finish:
    if(ssl)sslcExit();
    if(soc)socExit();
    free(mem);
    int tls=br_ssl_engine_last_error(&n->client.eng);
    netLog(n,"stage=%s result=%s err=0x%08lX tls=%d bytes=%lu",n->stage,
           done?"OK":n->canceled?"cancel":"failure",(unsigned long)(u32)n->err,tls,(unsigned long)n->received);
    if(!done&&!n->canceled&&(tls==BR_ERR_X509_EXPIRED||tls==BR_ERR_X509_TIME_UNKNOWN)){
        up.clockError=true;
        up.certDate=tls==BR_ERR_X509_EXPIRED;
        netLog(n,"X509 host=%s reason=%s",n->host,
            tls==BR_ERR_X509_EXPIRED?"outside certificate validity":"time unknown");
    }
    if(n->log)fclose(n->log);
    if(!done&&!n->canceled){
        if(up.networkDown&&!n->err)snprintf(up.status,sizeof up.status,"%s offline",n->kind);
        else if(up.networkDown&&n->err==ENETDOWN)snprintf(up.status,sizeof up.status,"%s %s ENETDOWN",n->kind,n->stage);
        else if(up.clockError){
            char stamp[20]="";
            struct tm *when=n->validationTime>0?localtime(&n->validationTime):NULL;
            if(when)strftime(stamp,sizeof stamp,"%Y-%m-%d %H:%M",when);
            if(tls)snprintf(up.status,sizeof up.status,"%s TLS %d %s",n->kind,tls,stamp);
            else snprintf(up.status,sizeof up.status,"%s CLOCK",n->kind);
        }
        else if(n->err)snprintf(up.status,sizeof up.status,"%s %s %08lX",n->kind,n->stage,(unsigned long)(u32)n->err);
        else if(tls&&!strcmp(n->stage,"TLS"))snprintf(up.status,sizeof up.status,"%s TLS %d",n->kind,tls);
        else if(tls)snprintf(up.status,sizeof up.status,"%s %s TLS %d",n->kind,n->stage,tls);
        else snprintf(up.status,sizeof up.status,"%s %s",n->kind,n->stage);
    }
    free(n);return done;
}
