#include <stdarg.h>
typedef struct {int x,y,w,h,action,arg;} Control;
static Control buttons[28];
static int nb;
static C3D_Tex banner;
static bool loaded;
static void box(int x,int y,int w,int h,unsigned color){C2D_DrawRectSolid(x,y,0,w,h,color);}
static void txt(int x,int y,int w,unsigned color,const char *s){line(x,y,w,1,color,s);}
static void fmt(int x,int y,int w,unsigned color,const char *f,...){
    char buf[160];va_list args;va_start(args,f);vsnprintf(buf,sizeof buf,f,args);va_end(args);txt(x,y,w,color,buf);
}
static void frame(int x,int y,int w,int h,unsigned c){
    box(x,y,w,2,c);box(x,y+h-2,w,2,c);box(x,y,2,h,c);box(x+w-2,y,2,h,c);
}
static void button(int x,int y,int w,int h,const char *label,int action,int arg){
    label=gameText(label);
    int i=nb++;buttons[i]=(Control){x,y,w,h,action,arg};
    bool sel=dialog?choice==i:V.btn==i;
    bool active=(action==TAB&&V.tab==arg)||(action==SUB&&V.sub==arg);
    box(x,y,w,h,sel||active?focus:C2D_Color32(21,46,71,255));
    if(sel||active)frame(x,y,w,h,sel?accent:C2D_Color32(92,168,208,255));
    int dx=(w-measure(label))/2;
    txt(x+(dx>4?dx:4),y+(h-16)/2,w-8,sel?accent:white,label);
}
static void pair(int y,const char *a,int ac,int av,const char *b,int bc,int bv){
    button(8,y,150,32,a,ac,av);button(162,y,150,32,b,bc,bv);
}
static void tabs(const char *const *labels,int n){
    int x=8;
    for(int i=0;i<n;i++){
        int w=n==4?(int[]){77,113,45,73}[i]:labels==tabsInfo?(int[]){85,85,138}[i]:308/n;
        button(x,7,w-4,32,labels[i],TAB,i);x+=w;
    }
}
static void foot(void){
    if(changed())txt(9,209,186,accent,gameText("未保存の変更あり"));
    button(205,202,107,33,"一覧に戻る",BACK,0);
}
static const char *const *orders(void){
    if(isCatalog())return playerSort;
    if(V.page==ROSTER||V.page==MEMBER)return levelSort;
    if(V.page==RECORDS)return recordSort;
    if(V.page==BAG)return itemSort;
    return sortNames;
}
static void tools(int y){
    pair(y,"検索",SEARCH,0,"並び替え",SORT,0);
    if(V.query[0]){
        fmt(9,y+39,208,muted,"%s  %s",gameText("検索"),V.query);
        button(224,y+35,88,26,"解除",CLEAR,0);
    }else fmt(9,y+39,302,muted,"%s  %s",gameText("並び順"),gameText(orders()[V.sort]));
}
static void heading(const char *name,const char *end){
    screen(top);txt(10,8,265,accent,name);int w=small(measure(end),135);
    txt(390-w,8,w,muted,end);box(8,30,384,1,focus);
}
static void field(const char *name,const char *val){
    name=gameText(name);
    int i=topCount++,y=35+25*i;
    bool portrait=V.page==DETAIL&&!V.tab&&hasPicture;
    int left=portrait?120:8;
    if(V.sel==i){if(V.btn<0&&!dialog)frame(left,y,392-left,24,accent);else box(left,y,392-left,24,focus);}
    txt(left+20,y+4,portrait?132:160,white,name);
    txt(portrait?282:192,y+4,portrait?104:192,V.sel==i?accent:muted,val);
}
static void number(const char *name,int value){
    char buf[32];snprintf(buf,sizeof buf,"%d",value);field(name,buf);
}
static void mainMenu(void){
    screen(top);
    if(loaded){
        Tex3DS_SubTexture rect={368,124,0,1,368.f/512,4.f/128};
        C2D_DrawImageAt((C2D_Image){&banner,&rect},16,58,.4f,NULL,1,1);
    }
    txt(31,94,190,white,gameText("イナズマイレブンGO2"));txt(31,128,206,white,gameText("クロノ・ストーン"));
    if(dialog)return;
    screen(bottom);
    const char *const labels[]={"基本情報","記録","選手","チーム","所持品"};
    int pages[]={INFO,RECORDS,ROSTER,TEAMS,BAG};
    for(int i=0;i<5;i++)button(9+i%2*155,10+i/2*48,147,40,labels[i],OPEN,pages[i]);
    box(9,181,302,1,focus);
    button(8,193,98,38,"セーブ",SAVE,0);button(110,193,98,38,"使い方",OPEN,HELP);button(212,193,98,38,"戻る",BACK,0);
}
static void drawList(void){
    const char *label=V.page==FILES?"ファイル選択":V.page==ROSTER?"所属選手":V.page==RECORDS?"記録":V.page==JOIN?"選手の加入":
        V.page==NEWITEM?"所持品の追加":V.page==REPLACE?"選手変更":V.page==MEMBER?"メンバー変更":V.page==TEAMS?"チーム":V.page==BAG?types[V.tab][V.sub]:"変更先";
    char buf[144];snprintf(buf,sizeof buf,"%s",gameText("0 件"));
    if(total)snprintf(buf,sizeof buf,"%d～%d / %d",V.first+1,small(V.first+per,total),total);
    label=gameText(label);
    heading(label,buf);topCount=total;
    bool showItem=iconCount&&(V.page==BAG||V.page==NEWITEM||(V.page==PICK&&category));
    if(!total)txt(13,56,375,muted,gameText(V.query[0]?"該当する項目がありません。":"項目がありません。"));
    for(int i=0;i<per&&V.first+i<total;i++){
        EntryRow r=list[V.first+i];
        int x=per==16?4+i/8*195:showItem?44:8,w=per==16?191:388-x,y=35+(i%8)*25;
        if(showItem){
            word id=V.page==NEWITEM?itemDB[r.key].id:r.key?read32(r.key+4):0;
            drawItemIcon(id,13,y,1);
        }
        bool sel=V.first+i==V.sel;
        if(sel){if(V.btn<0&&!dialog)frame(x,y,w,24,accent);else box(x,y,w,24,focus);}
        buf[0]=0;
        switch(V.page){
        case PICK:
            if(read32(target)==(category?(r.key?read32(r.key):0):(r.key?moveDB[r.key-1].id:0)))strcpy(buf,gameText("選択中"));
            break;
        case FILES:strcpy(buf,r.value?gameText("フォルダ"):"game.ie");break;
        case ROSTER:case MEMBER:snprintf(buf,sizeof buf,"Lv.%d",r.value);break;
        case RECORDS:strcpy(buf,gameText(r.value?"解放済み":"未解放"));break;
        case TEAMS:if(r.key)snprintf(buf,sizeof buf,"%s %d",gameText("対戦"),r.key);else strcpy(buf,gameText("メイン"));break;
        case BAG:snprintf(buf,sizeof buf,"× %d",r.value);break;
        case JOIN:case REPLACE:snprintf(buf,sizeof buf,"%s",defs[r.key].label);break;
        }
        int col=per==16?133:V.page==PICK||V.page==NEWITEM?w-(*buf?70:5):V.page==BAG?w-75:245;
        int pad=per==16?6:showItem?12:20;
        txt(x+pad,y+4,col-pad-7,white,r.name);
        if(*buf)txt(x+col,y+4,w-col-5,muted,buf);
    }
    if(total>per){
        int h=198*per/total;if(h<12)h=12;
        box(392,35,4,198,focus);box(392,35+(198-h)*V.first/(total-per),4,h,accent);
    }
    if(dialog)return;
    screen(bottom);
    if(V.page==FILES){
        const char *tail=current;
        while(strlen(tail)>54||measure(tail)>300){tail++;while((*tail&192)==128)tail++;}
        txt(10,9,300,accent,tail);
        const char *name=total?list[V.sel].name:"";
        int skip=frames/22-2;
        while(skip-->0&&*name){name++;while((*name&192)==128)name++;}
        if(measure(name)<=296&&frames%22==21)frames=0;else frames++;
        txt(10,34,300,white,name);txt(10,56,300,accent,notice?notice:"game.ie と head.ie を使用");
        tools(80);pair(147,"Checkpoint",CHECKPOINT,0,"Azahar",AZAHAR,0);
        pair(201,"ソフト一覧",EXIT,0,"戻る",BACK,0);return;
    }
    if(V.page==BAG){
        tabs(tabsBag,4);int cols=V.tab==1?3:2;
        for(int i=0;i<6&&types[V.tab][i];i++)button(8+i%cols*(308/cols),42+i/cols*30,308/cols-4,27,types[V.tab][i],SUB,i);
        pair(134,"検索",SEARCH,0,"並び替え",SORT,0);
        button(8,170,104,28,"追加",ITEMPAGE,0);
        if(V.query[0]){
            txt(118,176,106,muted,V.query);
            button(228,170,84,28,"解除",CLEAR,0);
        }else txt(124,176,186,muted,gameText(orders()[V.sort]));
    }else if(V.page==ROSTER){
        if(total)txt(9,9,302,accent,list[V.sel].name);
        pair(40,"加入",JOINPAGE,0,"退去",REMOVE,0);tools(95);
    }else if(V.page==RECORDS){
        int n=0;for(int j=0;j<LEN(records);j++)n+=isOpen(j);
        fmt(9,9,300,accent,"%s  %d / %d",gameText("解放済み"),n,LEN(records));
        pair(40,"全解除",ALL,0,"全解放",ALL,1);tools(96);
    }else{
        if(V.page==MEMBER)fmt(9,9,300,accent,"枠 %d　選手を入れ替える",slot+1);
        else txt(9,9,300,accent,label);
        tools(40);
        if(V.page==TEAMS&&total&&freeTeam(list[V.sel].key))button(8,120,304,36,"メインから作成",CREATE,list[V.sel].key);
        if(V.page==NEWITEM&&!total&&!V.query[0])txt(9,129,302,muted,gameText("追加できる所持品はありません"));
        if((isCatalog()||V.page==NEWITEM)&&total){
            EntryRow r=list[V.sel];
            bool item=V.page==NEWITEM;
            word id=item?itemDB[r.key].id:names[r.key].id;
            int x=item?(drawItemIcon(id,18,128,2)?80:9):(preview(0,id,8,105)?112:9);
            txt(x,121,312-x,white,r.name);
            if(!item)txt(x,147,312-x,muted,defs[r.key].label);
            fmt(x,173,312-x,muted,"ID  %08lX",(unsigned long)id);
        }
    }
    foot();
}
static void destination(int y){
    const char *path=titlePath;
    while(measure(path)>290){path++;while((*path&192)==128)path++;}
    txt(10,y,300,muted,checkpoint?"開いたバックアップと同じ階層":"保存先");
    txt(10,y+21,300,muted,path);
}
static void folderName(int y){
    char first[sizeof savedName];strcpy(first,savedName);
    while(measure(first)>300){
        size_t len=strlen(first);
        do{len--;}while(len&&(first[len]&192)==128);
        first[len]=0;
    }
    txt(10,y,300,white,first);
    txt(10,y+20,300,white,savedName+strlen(first));
}
static void drawFields(void){
    char buf[64];int p=row[selected];
    if(V.page==INFO){
        heading(gameText(tabsInfo[V.tab]),"");
        if(!V.tab){
            textAt(60,buf);field("主人公名",buf);textAt(92,buf);field("チーム名",buf);
            number("現在の章",data[0x10ac]);number("プレイ時間",read32(32)/3600);number("分",read32(32)/60%60);
        }else if(V.tab==1){
            number("熱血ポイント",read32(0x1c060));number("友情ポイント",read32(0x1c064));
        }else{
            number("シークレット連動",data[0x364]);field("追加コンテンツ",gameText(data[0x10ac]<2?"第2章から":"解放する"));
        }
        if(dialog)return;
        screen(bottom);tabs(tabsInfo,3);
        if(V.tab==2){
            txt(10,64,300,muted,"解放対象　配信・パスワード・GO連動");
            txt(10,125,300,muted,data[0x10ac]<10?"連動レベル3は第10章から":"連動レベル　0 ～ 3");
        }else txt(10,66,300,muted,"上下  項目選択");
    }else if(V.page==DETAIL){
        int id=playerId(read32(p+4));heading(nameFor(read32(p+4)),id<0?"":defs[id].label);
        if(!V.tab){
            preview(0,read32(p+4),12,83);
            for(int i=0;i<7;i++){
                if(i==5)field(detailNames[i],gameText(data[p+34]&64?"オン":"オフ"));
                else number(detailNames[i],i?get16(p+detailOff[i]):data[p+18]);
            }
            field("振り分け",gameText("詳細  >"));
        }else if(V.tab==1){
            for(int i=0;i<6;i++){snprintf(buf,sizeof buf,"%s %d",gameText("必殺技"),i+1);field(buf,moveName(read32(p+88+12*i)));}
        }else for(int i=0;i<4;i++)field(types[2][i],equipped(p+gearOff[i]));
        if(dialog)return;
        screen(bottom);tabs(tabsPlayer,3);int n=0;
        for(int i=0;i<players;i++)n+=!!(data[row[i]+34]&64);
        fmt(8,50,304,accent,"必須 %d人    所属 %d人",n,players);
        button(8,78,115,36,"選手変更",REPLACEPAGE,0);
        int s=data[p+35]>>4;snprintf(buf,sizeof buf,"%s  %s",gameText("スタイル"),gameText(s<6?styles[s]:"未設定"));
        button(128,78,184,36,buf,STYLE,0);
        pair(121,"元に戻す",RESET,0,"退去",REMOVE,0);
        txt(8,167,303,muted,"レベルを変えても経験値は同じです。");
    }else if(V.page==STATS){
        heading(gameText("振り分け"),nameFor(read32(p+4)));
        for(int i=0;i<8;i++)number(stats[i],(short)get16(p+44+2*i));
        if(dialog)return;
        screen(bottom);fmt(9,9,300,accent,"%s  %d",gameText("特訓"),get16(p+16));button(9,51,143,34,"リセット",RESET,1);
    }else if(V.page==TACTICS){
        heading(gameText("戦術"),gameText(V.tab?"フォーメーション":"基本情報"));
        if(!V.tab){
            textAt(teamName(team),buf);field(teamFields[0],buf);
            for(int i=0;i<4;i++)field(teamFields[i+1],equipped(teamInfo(team)+teamOff[i]));
        }else{
            for(int i=0;i<16;i++){
                int j=findMember(read32(members(team)+4*i)),x=5+i/8*197,y=35+i%8*25;
                if(V.sel==i)frame(x,y,193,24,V.btn<0&&!dialog?accent:focus);
                fmt(x+6,y+4,181,white,"%d  %s",i+1,j<0?gameText("未設定"):nameFor(read32(row[j]+4)));
            }
            topCount=16;
        }
        if(dialog)return;
        screen(bottom);pair(7,"基本情報",TAB,0,"フォーメーション",TAB,1);
        if(freeTeam(team))button(8,80,304,36,"メインから作成",CREATE,team);
    }else{
        heading(gameText("使い方"),"");
        const char *lines[]={"上下左右    選択枠の移動","A    決定・項目を変更","B    ひとつ前の画面に戻る","L / R    タブ切替・一覧の早送り","下画面はタッチで操作できます。","セーブはメイン画面から行います。","長い一覧は上下でスクロール。","元データは上書きしません。"};
        for(int i=0;i<8;i++)txt(10,38+i*25,380,white,lines[i]);
        if(dialog)return;
        screen(bottom);txt(9,12,300,accent,"セーブ先");destination(45);
    }
    foot();
}
static void draw(void){
    nb=topCount=0;red=C2D_Color32(255,102,102,255);
    if(refresh)rebuild();
    if(V.page==HOME)mainMenu();else if(isList())drawList();else drawFields();
    if(!dialog){
        if(V.btn>=nb)V.btn=-1;
        return;
    }
    screen(bottom);nb=0;
    txt(10,14,300,dialog==OK||dialog==SORTBY||dialog==STYLESET||dialog==WRITE?accent:red,gameText(question));
    if(dialog==SORTBY||dialog==STYLESET){
        const char *const *labels=dialog==STYLESET?styles:orders();
        int n=dialog==STYLESET||isCatalog()?6:labels==sortNames?3:5;
        for(int i=0;i<n;i++)button(8+i%2*156,53+i/2*47,148,36,labels[i],dialog,i);
        button(164,197,148,36,"戻る",BACK,0);
    }else if(dialog==OK){
        if(saved){folderName(48);destination(97);}
        else txt(10,61,300,white,contextText);
        button(80,159,160,36,"閉じる",BACK,0);
    }else if(dialog==ADDYES||dialog==REMOVEYES||dialog==ITEMYES){
        bool item=dialog==ITEMYES;
        word id=item?itemDB[pending].id:dialog==REMOVEYES?read32(row[pending]+4):names[pending].id;
        int x=item?(drawItemIcon(id,18,67,2)?80:10):(preview(0,id,8,46)?112:10);
        txt(x,53,312-x,white,contextText);
        if(item&&storageGroup(itemDB+pending)!=2)fmt(x,81,312-x,muted,"%s  %d",gameText("個数"),amount);
        else if(!item&&playerId(id)>=0)txt(x,81,312-x,muted,defs[playerId(id)].label);
        txt(x,119,312-x,red,gameText("本当にいいですか？"));
        pair(156,"はい",dialog,pending,"いいえ",BACK,0);
    }else if(dialog==LINKFINAL){
        const char *warn[]={"限定チームに勝利する前に","レベル3にすると、セーブに","不具合が生じます。","限定チームに勝利しましたか？","未確認なら「いいえ」を選択"};
        for(int i=0;i<5;i++)txt(10,40+i*23,300,i<3?red:white,warn[i]);
        pair(188,"はい",dialog,pending,"いいえ",BACK,0);
    }else{
        if(dialog==WRITE){folderName(48);destination(97);}
        else{
            txt(10,52,300,white,contextText);
            txt(10,106,300,red,gameText("本当にいいですか？"));
        }
        pair(156,"はい",dialog,pending,"いいえ",BACK,0);
    }
}
