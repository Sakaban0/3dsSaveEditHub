static bool keyboard(const char *label,char *buf,int size,bool numeric,int limit){
    SwkbdState kb;
    swkbdInit(&kb,numeric?SWKBD_TYPE_NUMPAD:SWKBD_TYPE_NORMAL,2,limit);
    swkbdSetHintText(&kb,label);
    swkbdSetInitialText(&kb,buf);
    char out[256]={0};
    if(swkbdInputText(&kb,out,sizeof out)!=SWKBD_BUTTON_CONFIRM){soundCue(SE_CANCEL);return false;}
    if((int)strlen(out)>=size){msg(size==31?"UTF-8で30バイト以内です":"入力が長すぎます");return false;}
    strcpy(buf,out);return true;
}
static bool inputInt(const char *label,int *v,int lo,int hi){
    char text[32],title[128];snprintf(text,sizeof text,"%d",*v);
    snprintf(title,sizeof title,"%s  (%d ～ %d)",label,lo,hi);
    if(!keyboard(title,text,sizeof text,lo>=0,10))return false;
    char *end;errno=0;long n=strtol(text,&end,10);
    if(!*text||*end||errno||n<lo||n>hi){msg("入力範囲を確認してください");return false;}
    if(*v!=(int)n)soundCue(SE_CHANGE);
    *v=(int)n;return true;
}
static void editText(int a,const char *label){
    char b[33];textAt(a,b);
    if(keyboard(gameText(label),b,31,false,30)){
        if(*b){writeText(a,b);soundCue(SE_CHANGE);}else msg("名前を入力してください");
    }
}
static void editInfo(void){
    int i=V.sel;
    if(!V.tab){
        if(i<2){editText(i?92:60,i?"チーム名":"主人公名");return;}
        if(i==2){msg("現在の章は閲覧のみです");return;}
        word time=read32(32);int n=i==3?time/3600:time/60%60;
        if(inputInt(gameText(i==3?"プレイ時間":"分"),&n,0,i==3?999:59))
            set32(32,i==3?n*3600+time%3600:time-time%3600+n*60+time%60);
    }else if(V.tab==1){
        int a=0x1c060+i*4,n=read32(a);
        if(inputInt(gameText(i?"友情ポイント":"熱血ポイント"),&n,0,999999))set32(a,n);
    }else if(!i){
        int n=data[0x364];
        if(inputInt(gameText("シークレット連動"),&n,0,data[0x10ac]>=10?3:2)){
            if(n==3)prompt(LINKFINAL,0,"シークレット連動　警告",NULL);
            else data[0x364]=n;
        }
    }else if(data[0x10ac]<2)msg("第2章から解放できます。");
    else prompt(UNLOCKYES,0,"追加コンテンツを解放します","配信・パスワード・GO連動");
}
static void pick(int a,int cat){target=a;category=cat;push(PICK);}
static void editPlayer(void){
    int i=V.sel,p=row[selected];
    if(V.tab==1)pick(p+88+12*i,0);
    else if(V.tab==2)pick(p+gearOff[i],i+1);
    else if(i==7)push(STATS);
    else if(i==5){toggle(p);soundCue(SE_CHANGE);}
    else{
        int a=p+detailOff[i],n=i?get16(a):data[a];
        if(inputInt(gameText(detailNames[i]),&n,i?0:1,!i?99:i==3||i==4?9999:999)){
            if(!i)setlevel(p,n);else set16(a,n);
        }
    }
}
static void chooseItem(int a){
    if(!category){
        word id=a?moveDB[a-1].id:0;
        if(id!=read32(target)){
            set32(target,id);data[target+4]=1;data[target+5]=0;set32(target+6,id?1:0);
        }
    }else if(category<=4){
        if(!changeGear(target,a?read32(a):0)){msg("装備の空きがありません");return;}
    }else set32(target,read32(a));
    pop();
}
static void openRow(void){
    if(V.sel<0||V.sel>=topCount)return;
    soundCue(SE_DECIDE);
    int i=V.sel,j=isList()?list[i].key:0;
    switch(V.page){
    case FILES:
        if(items[j].folder){
            char path[PATH_CAP];
            if(join(path,current,items[j].name))refreshFiles(path,"game.ie");else {notice="パスが長すぎます";soundCue(SE_ERROR);}
        }else{
            cursor=j;
            if(loadBackup()){saved=false;push(HOME);soundCue(SE_LOAD);}else soundCue(SE_ERROR);
        }
        break;
    case INFO:editInfo();break;
    case RECORDS:setRecord(j,!isOpen(j));soundCue(isOpen(j)?SE_UNLOCK:SE_CHANGE);refresh=true;break;
    case ROSTER:selected=j;push(DETAIL);break;
    case DETAIL:editPlayer();break;
    case STATS:{
        int a=row[selected]+44+i*2,n=(short)get16(a);
        if(inputInt(gameText(stats[i]),&n,-999,999))set16(a,n);
        break;
    }
    case TEAMS:team=j;push(TACTICS);break;
    case TACTICS:
        if(V.tab){
            if(!team&&i>=players){msg("選手を先に加入させてください");break;}
            slot=i;push(MEMBER);
        }else if(i==0)editText(teamName(team),"チーム名");
        else pick(teamInfo(team)+teamOff[i-1],teamCats[i-1]);
        break;
    case MEMBER:soundCue(SE_CHANGE);swapMember(team,slot,j);pop();break;
    case PICK:soundCue(SE_CHANGE);chooseItem(j);break;
    case NEWITEM:{
        const ItemDef *it=itemDB+j;
        int group=storageGroup(it);
        if(vacantSlot(group)<0){msg("所持品の空き枠がありません");break;}
        amount=1;
        if(group!=2&&!inputInt(it->name,&amount,1,99))break;
        prompt(ITEMYES,j,"この所持品を追加しますか？",it->name);
        break;
    }
    case BAG:{
        if(itemType(j)==2){msg("個数のない所持品です");break;}
        int n=read32(j+8),min=1;
        if(itemType(j)==1){
            int used=0;
            if(cats[V.tab][V.sub]==21){
                for(int k=0;k<players;k++)if(read32(row[k]+60)==read32(j+4))used++;
            }else used=worn(read32(j));
            if(read32(j+12)>99||used>99){msg("使用数が上限を超えています");break;}
            if(read32(j+12)>1)min=read32(j+12);
            if(used>min)min=used;
        }
        if(inputInt(list[i].name,&n,min,99)){set32(j+8,n);refresh=true;}
        break;
    }
    case JOIN:case REPLACE:
        prompt(ADDYES,j,V.page==JOIN?"この選手を加入させますか？":"この選手に変更しますか？",names[j].name);
        break;
    default:break;
    }
}
static void cancel(void){
    soundCue(SE_CANCEL);
    if(dialog){
        if(dialog==LINKFINAL||dialog==LINK3)data[0x364]=2;
        dialog=0;saved=false;return;
    }
    if(V.page==FILES){
        if(!strcmp(current,SD)){leaving=true;return;}
        char parent[PATH_CAP];strcpy(parent,current);
        char *end=strrchr(parent,'/');*end=0;
        refreshFiles(end==parent+5?SD:parent,end+1);
    }else if(V.page==HOME&&changed())prompt(DISCARD,0,"変更を破棄して戻りますか？",NULL);
    else pop();
}
static void action(int op,int arg){
    if(op==BACK){cancel();return;}
    dialog=0;
    soundCue(SE_DECIDE);
    switch(op){
    case OPEN:push(arg);break;
    case TAB:case SUB:
        soundCue(SE_TAB);
        if(op==TAB){V.tab=arg;V.sub=0;}else V.sub=arg;
        V.query[0]=0;V.sort=0;resetList();break;
    case SEARCH:
        if(keyboard(gameText("検索"),V.query,sizeof V.query,false,24))resetList();
        break;
    case CLEAR:V.query[0]=0;resetList();break;
    case SORT:prompt(SORTBY,0,"並び替え",NULL);choice=V.sort;break;
    case SORTBY:V.sort=arg;resetList();break;
    case CHECKPOINT:refreshFiles(checkpointRoot(),"");break;
    case AZAHAR:refreshFiles(AZ,"game.ie");break;
    case EXIT:soundCue(SE_CANCEL);leaving=true;break;
    case SAVE:
        if(!changed())msg("変更はありません。");
        else if(keyboard(gameText("新しい保存フォルダ名"),savedName,sizeof savedName,false,24)){
            if(!validName(savedName))msg("別のフォルダ名を入力してください");
            else prompt(WRITE,0,"この名前で保存しますか？",savedName);
        }
        break;
    case WRITE:{
        const char *error=saveNew();
        if(!error){
            memcpy(original,data,sizeof data);saved=true;soundCue(SE_SAVE);
            prompt(OK,0,"別名保存・照合完了",savedName);
        }else msg(error);
        break;
    }
    case DISCARD:soundCue(SE_CANCEL);pop();break;
    case ALL:prompt(ALLYES,arg,arg?"全記録を解放します。":"全記録を未解放に戻します。",NULL);break;
    case ALLYES:soundCue(arg?SE_UNLOCK:SE_CHANGE);for(int i=0;i<LEN(records);i++)setRecord(i,arg);refresh=true;break;
    case LINKFINAL:prompt(LINK3,0,"連動レベル3に変更します。",NULL);break;
    case LINK3:soundCue(SE_CHANGE);data[0x364]=3;break;
    case UNLOCKYES:unlockData();soundCue(SE_UNLOCK);prompt(OK,0,"解放しました。イナリンクを確認",NULL);break;
    case ITEMPAGE:category=cats[V.tab][V.sub];push(NEWITEM);break;
    case ITEMYES:{
        int addr=insertItem(arg,amount);
        if(addr<0){msg("追加できません。所持数を確認");break;}
        soundCue(SE_CHANGE);pop();V.query[0]=0;resetList();focusItem=addr;
        break;
    }
    case JOINPAGE:if(players>=336)msg("選手枠がいっぱいです");else push(JOIN);break;
    case REPLACEPAGE:if(linked(row[selected]))msg("ミキシマックスを解除してください");else push(REPLACE);break;
    case ADDYES:
        if(V.page==JOIN){
            if(!recruit(arg)){msg("新規の選手枠を確保できません");break;}
            soundCue(SE_JOIN);pop();resetList();V.query[0]=0;V.sort=0;V.sel=players-1;
        }else{soundCue(SE_CHANGE);set32(row[selected]+4,names[arg].id);pop();}
        break;
    case REMOVE:
        if(V.page==ROSTER){if(!total)break;selected=list[V.sel].key;}
        if(players<2)msg("最後の選手は退去できません");
        else if(linked(row[selected]))msg("ミキシマックスを解除してください");
        else prompt(REMOVEYES,selected,"この選手を退去させますか？",nameFor(read32(row[selected]+4)));
        break;
    case REMOVEYES:
        if(removeAt(arg)){soundCue(SE_REMOVE);if(V.page==DETAIL)pop();refresh=true;selected=0;}
        else msg("退去できません");
        break;
    case STYLE:prompt(STYLESET,0,"スタイル",NULL);choice=clamp(data[row[selected]+35]>>4,5);break;
    case STYLESET:soundCue(SE_CHANGE);data[row[selected]+35]=(data[row[selected]+35]&15)|(arg<<4);break;
    case RESET:prompt(STAT,arg,arg?"振り分けをリセットします。":"保存時の選手に戻します。",NULL);break;
    case STAT:
        soundCue(SE_CHANGE);
        if(arg)memset(data+row[selected]+44,0,16);
        else if(!resetPlayer(row[selected]))msg("保存時の状態に戻せません");
        break;
    case CREATE:prompt(CREATEYES,arg,"メインから作成しますか？",NULL);break;
    case CREATEYES:soundCue(SE_CHANGE);createTeam(arg);refresh=true;V.btn=-1;break;
    default:break;
    }
}

static void moveButton(int dx,int dy){
    int *index=dialog?&choice:&V.btn;
    if(*index<0||*index>=nb)return;
    Control a=buttons[*index];
    int best=-1,cost=1000000;
    for(int i=0;i<nb;i++){
        Control b=buttons[i];
        int x=b.x+b.w/2-a.x-a.w/2,y=b.y+b.h/2-a.y-a.h/2;
        if(dx?(dx*x<=0||y!=0):dy*y<=0)continue;
        int score=abs(y)*8+abs(x);
        if(score<cost){cost=score;best=i;}
    }
    if(best>=0)*index=best;
    else if(dy<0&&!dialog&&topCount)*index=-1;
}
static void moveRow(int step){
    if(step>0&&V.sel==topCount-1&&step==1&&nb){V.btn=0;return;}
    if(!topCount){if(nb)V.btn=0;return;}
    V.sel=clamp(V.sel+step,topCount-1);frames=0;
    if(isList()){
        if(V.sel<V.first)V.first=V.sel;
        if(V.sel>=V.first+per)V.first=V.sel-per+1;
    }
}
static void openEditor(void){
    depth=dialog=choice=nb=topCount=0;
    leaving=saved=false;
    strcpy(current,SD);refreshFiles(SD,"");
    openPictures();
    openIcons();
    loaded=C3D_TexInit(&banner,512,128,GPU_RGB565);
    if(loaded){
        memcpy(banner.data,pitchBanner,512*128*2);
        C3D_TexSetFilter(&banner,GPU_NEAREST,GPU_NEAREST);
        C3D_TexFlush(&banner);
    }
}
static bool update(u32 k,u32 nav){
    int prevSel=V.sel,prevBtn=V.btn,prevChoice=choice,prevDialog=dialog;
    int dx=!!(nav&KEY_RIGHT)-!!(nav&KEY_LEFT),dy=!!(nav&KEY_DOWN)-!!(nav&KEY_UP);
    int n=V.page==BAG?4:V.page==INFO||V.page==DETAIL?3:V.page==TACTICS?2:0;
    if(k&KEY_B)cancel();
    else if(k&KEY_TOUCH){
        touchPosition t;hidTouchRead(&t);
        for(int i=0;i<nb;i++){
            Control c=buttons[i];
            if(t.px>=c.x&&t.px<c.x+c.w&&t.py>=c.y&&t.py<c.y+c.h){
                action(c.action,c.arg);break;
            }
        }
    }else if(k&KEY_A){
        int i=dialog?choice:V.btn;
        if(i<0&&!dialog)openRow();
        else if(i>=0&&i<nb)action(buttons[i].action,buttons[i].arg);
    }else if(dialog){if(dx||dy)moveButton(dx,dy);}
    else if(k&KEY_START){
        if(V.page==FILES)leaving=true;
        else if(V.page==HOME)action(SAVE,0);
        else if(topCount&&nb)V.btn=V.btn<0?0:-1;
    }else if(V.page==FILES&&(k&(KEY_X|KEY_Y)))action(k&KEY_X?CHECKPOINT:AZAHAR,0);
    else if(V.page==HOME&&(k&KEY_X))action(SAVE,0);
    else if(V.page==DETAIL&&(k&(KEY_X|KEY_Y)))action(k&KEY_X?SAVE:RESET,0);
    else if(isList()&&(k&(KEY_X|KEY_Y)))action(k&KEY_X?SEARCH:SORT,0);
    else if(nav&(KEY_L|KEY_R)){
        int step=nav&KEY_L?-1:1;
        if(n)action(TAB,(V.tab+n+step)%n);
        else if(isList()&&topCount){V.btn=-1;moveRow(per*step);}
    }else if(dx||dy){
        if(V.btn>=0)moveButton(dx,dy);
        else if(dy)moveRow(dy);
        else if(isList()||(V.page==TACTICS&&V.tab))moveRow(dx*8);
    }
    if(leaving&&!(k&KEY_B))soundCue(SE_CANCEL);
    else if(!(k&(KEY_A|KEY_B|KEY_TOUCH|KEY_X|KEY_Y))&&!(nav&(KEY_L|KEY_R)&&n)
            &&prevDialog==dialog&&(prevSel!=V.sel||prevBtn!=V.btn||prevChoice!=choice))
        soundCue(SE_CURSOR);
    if(!leaving)return true;
    releaseList(items,count);items=NULL;count=cursor=0;
    free(list);list=NULL;capacity=total=0;
    closeIcons();
    closePictures();
    if(loaded)C3D_TexDelete(&banner);
    loaded=false;return false;
}
static const char *gameTitle(bool subtitle){
    Label *entry=&gameLabels[subtitle?1:0];
    return entry->local[0]?entry->local:entry->fallback;
}
const Editor neppuu={gameTitle,"game.ie",loadModule,unloadModule,openEditor,update,draw};
