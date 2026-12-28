// SEH1: interpret a little-endian Thumb v6-M subset in private data memory.
// Guest addresses are offsets, never native pointers. No executable memory.
static u8 *ram;
static u32 imageEnd;
static u32 moduleHeld;
static bool fault;
static u32 service(u32 op,u32 a,u32 b,u32 c);
static inline u32 getMem(u32 p,u32 n){
    if(p<CODE_START||p>ARENA-n){fault=true;return 0;}
    u32 v=ram[p];
    if(n>=2)v|=(u32)ram[p+1]<<8;
    if(n==4)v|=((u32)ram[p+2]<<16)|((u32)ram[p+3]<<24);
    return v;
}
static inline void putMem(u32 p,u32 n,u32 v){
    if(p<CODE_START||p>ARENA-n){fault=true;return;}
    ram[p]=(u8)v;
    if(n>=2)ram[p+1]=(u8)(v>>8);
    if(n==4){ram[p+2]=(u8)(v>>16);ram[p+3]=(u8)(v>>24);}
}
static u32 execute(u32 eventId,u32 down,u32 nav){
    u32 r[16]={eventId,down,nav};
    if(eventId==2)r[3]=moduleHeld;
    u32 pc=CODE_START,carry=0;
    bool neg=false,zero=false,overflow=false;
    r[13]=ARENA;r[14]=1;
    for(u32 budget=160000000;budget!=0&&!fault;budget--){
        if(pc==0)return r[0];
        if(pc<CODE_START||pc+1>=imageEnd||pc>=ARENA-1)break;
        u32 t=getMem(pc,2);pc+=2;r[15]=pc+2;
        u32 rd=t&7,rs=(t>>3)&7,rn=(t>>6)&7,imm=t&255;
        u32 x=r[rd],y=r[rs],v=0,k=0,op=0,cin=0;
        bool write=true;
        if(t<0x1800){
            x=y;k=(t>>6)&31;op=t>>11;
            if(op!=0&&k==0)k=32;
            goto shift;
        }
        if(t<0x2000){
            x=y;y=(t&1024)!=0?rn:r[rn];
            if((t&512)!=0){y=~y;cin=1;}
            goto add;
        }
        if(t<0x4000){
            rd=(t>>8)&7;x=r[rd];y=imm;op=(t>>11)&3;
            if(op==0){v=y;goto flags;}
            if(op==1)write=false;
            if(op!=2){y=~y;cin=1;}
            goto add;
        }
        if(t<0x4400){
            op=(t>>6)&15;
            switch(op){
                case 0:v=x&y;break;
                case 1:v=x^y;break;
                case 2:case 3:case 4:case 7:k=y&255;op-=2;goto shift;
                case 5:cin=carry;goto add;
                case 6:cin=carry;y=~y;goto add;
                case 8:v=x&y;write=false;break;
                case 9:x=0;y=~y;cin=1;goto add;
                case 10:y=~y;cin=1;write=false;goto add;
                case 11:write=false;goto add;
                case 12:v=x|y;break;
                case 13:v=x*y;break;
                case 14:v=x&~y;break;
                case 15:v=~y;break;
            }
            goto flags;
        }
        if(t<0x4800){
            rd|=(t>>4)&8;x=r[rd];y=r[(t>>3)&15];op=(t>>8)&3;
            if(op==1){y=~y;cin=1;write=false;goto add;}
            if(op==3){if((t&128)!=0)r[14]=pc|1;pc=y&~1u;}
            else{r[rd]=op==0?x+y:y;if(rd==15)pc=r[rd]&~1u;}
            continue;
        }
        if(t<0x5000){r[(t>>8)&7]=getMem(((pc+2)&~3u)+4*imm,4);continue;}
        if(t<0x9000){
            u32 width=4,addr=0;
            if(t<0x6000){
                addr=y+r[rn];op=(t>>9)&7;
                if(op==3){r[rd]=(u32)(int8_t)getMem(addr,1);continue;}
                if(op==7){r[rd]=(u32)(int16_t)getMem(addr,2);continue;}
                width=(op&3)==0?4u:(op&3)==1?2u:1u;
                write=op<4;
            }else{
                width=t>=0x8000?2u:t>=0x7000?1u:4u;
                addr=y+width*((t>>6)&31);write=(t&2048)==0;
            }
            if(write)putMem(addr,width,x);else r[rd]=getMem(addr,width);
            continue;
        }
        if(t<0xa000){
            rd=(t>>8)&7;v=r[13]+4*imm;
            if(t<0x9800)putMem(v,4,r[rd]);else r[rd]=getMem(v,4);
            continue;
        }
        if(t<0xb000){r[(t>>8)&7]=(t<0xa800?((pc+2)&~3u):r[13])+4*imm;continue;}
        if(t<0xb100){v=4*(t&127);r[13]=(t&128)==0?r[13]+v:r[13]-v;continue;}
        if((t>>8)==0xb2){
            op=(t>>6)&3;
            r[rd]=op==0?(u32)(int16_t)y:op==1?(u32)(int8_t)y:op==2?y&65535:y&255;
            continue;
        }
        if((t>>8)==0xba){
            v=((y&0xff00ffu)<<8)|((y>>8)&0xff00ffu);
            op=(t>>6)&3;
            r[rd]=op==0?(v>>16)|(v<<16):op==1?v:(u32)(int16_t)v;
            continue;
        }
        if((t&0xf600)==0xb400){
            if((t&2048)==0){
                if((t&256)!=0){r[13]-=4;putMem(r[13],4,r[14]);}
                for(int i=7;i>=0;i--)if((imm&(1u<<i))!=0){r[13]-=4;putMem(r[13],4,r[i]);}
            }else{
                for(int i=0;i<8;i++)if((imm&(1u<<i))!=0){r[i]=getMem(r[13],4);r[13]+=4;}
                if((t&256)!=0){pc=getMem(r[13],4)&~1u;r[13]+=4;}
            }
            continue;
        }
        if(t==0xbf00)continue;
        if(t<0xc000)break;
        if(t<0xd000){
            rd=(t>>8)&7;v=r[rd];
            for(int i=0;i<8;i++)if((imm&(1u<<i))!=0){
                if(t<0xc800)putMem(v,4,r[i]);else r[i]=getMem(v,4);
                v+=4;
            }
            if(t<0xc800||(imm&(1u<<(int)rd))==0)r[rd]=v;
            continue;
        }
        if(t==0xde00){r[0]=service(r[0],r[1],r[2],r[3]);continue;}
        if(t<0xde00){
            op=(t>>9)&7;
            bool yes=op==0?zero:op==1?carry!=0:op==2?neg:op==3?overflow:
                     op==4?carry!=0&&!zero:op==5?neg==overflow:neg==overflow&&!zero;
            if(yes==((t&256)==0))pc+=2+(u32)(int8_t)imm*2;
            continue;
        }
        if((t>>11)==28){pc+=2+(u32)((int32_t)(t<<21)>>20);continue;}
        if((t>>11)==30){
            u32 b=getMem(pc,2);if((b&0xd000)!=0xd000)break;
            u32 sign=(t>>10)&1;
            v=(sign<<24)|((1^sign^((b>>13)&1))<<23)|((1^sign^((b>>11)&1))<<22)|((t&1023)<<12)|((b&2047)<<1);
            r[14]=(pc+2)|1;pc+=2+(u32)((int32_t)(v<<7)>>7);continue;
        }
        break;
shift:
        if(k==0)v=x;
        else if(op==0){carry=k<=32?(x>>(int)(32-k))&1:0u;v=k<32?x<<(int)k:0u;}
        else if(op==1){carry=k<=32?(x>>(int)(k-1))&1:0u;v=k<32?x>>(int)k:0u;}
        else if(op==2){carry=k<32?(x>>(int)(k-1))&1:x>>31;v=(u32)((int32_t)x>>(int)(k<32?k:31u));}
        else{k&=31;v=k==0?x:(x>>(int)k)|(x<<(int)(32-k));carry=v>>31;}
        goto flags;
add:
        v=x+y+cin;carry=(v<x||(v==x&&cin!=0))?1u:0u;
        overflow=((~(x^y)&(x^v))>>31)!=0;
flags:
        neg=(v>>31)!=0;zero=v==0;
        if(write)r[rd]=v;
    }
    fault=true;return 0;
}
