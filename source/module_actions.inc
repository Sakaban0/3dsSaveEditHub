static bool safeName(const char *s){
    return *s&&strcmp(s,".")&&strcmp(s,"..")&&!strpbrk(s,"/\\:");
}
// Only descend from a validated module directory on the SD FAT volume.
static bool deleteTree(char *path,size_t cap,int depth,bool commit){
    if(depth>8)return false;
    DIR *dir=opendir(path);
    if(!dir)return false;
    size_t end=strlen(path);
    bool ok=true;
    for(;;){
        errno=0;
        struct dirent *e=readdir(dir);
        if(!e){if(errno)ok=false;break;}
        const char *name=e->d_name;
        if(!strcmp(name,".")||!strcmp(name,".."))continue;
        if(!safeName(name)||end+strlen(name)+2>cap){ok=false;break;}
        path[end]='/';strcpy(path+end+1,name);
        struct stat st;
        if(stat(path,&st))ok=false;
        else if(S_ISDIR(st.st_mode))ok=deleteTree(path,cap,depth+1,commit);
        else ok=S_ISREG(st.st_mode)&&(!commit||unlink(path)==0);
        path[end]=0;
        if(!ok)break;
    }
    closedir(dir);
    return ok&&(!commit||rmdir(path)==0);
}
static bool removeModule(const Entry *entry){
    char path[512];
    if(strncmp(entry->path,MODULE_DIR "/",sizeof MODULE_DIR))return false;
    strcpy(path,entry->path);
    char *folder=path+sizeof MODULE_DIR,*slash=strchr(folder,'/');
    if(!slash)return false;
    *slash=0;
    if(!safeName(folder)||*folder=='.'||strncmp(slash+1,folder,strlen(folder))||
       strcmp(slash+1+strlen(folder),".seh"))return false;
    FILE *file=fopen(entry->path,"rb");
    if(!file)return false;
    Header h;
    bool same=header(file,&h)&&!memcmp(&h,&entry->h,sizeof h);
    fclose(file);
    return same&&deleteTree(path,sizeof path,0,false)&&deleteTree(path,sizeof path,0,true);
}
#ifndef MOCK_UPDATES
#include "update.inc"
#endif
static void requestUpdate(int *index,const char *source){
    loadError=false;
    menuNotice=checkUpdate(index,source);
    soundCue(up.offer||(menuNotice&&!strcmp(menuNotice,"latest"))?SE_OPEN:SE_ERROR);
}
static void manageLibrary(u32 k,u32 nav,int *index,bool *active){
    if(qrState==QR_URL){
        if((k&KEY_B)||hit(k,16,166,288)){
            memset(scanner.url,0,sizeof scanner.url);qrState=QR_WAIT;soundCue(SE_CANCEL);
        }else if((k&KEY_A)||hit(k,16,106,288)){
            qrState=QR_WAIT;
            requestUpdate(index,scanner.url);
            memset(scanner.url,0,sizeof scanner.url);
        }else if((k&KEY_X)||hit(k,16,57,288)){
            if(!openCamera()){menuNotice="camera_error";soundCue(SE_ERROR);}
            else soundCue(SE_OPEN);
        }else if(qrPages>1){
            if(nav&(KEY_UP|KEY_LEFT))qrPage=(qrPage+qrPages-1)%qrPages;
            else if(nav&(KEY_DOWN|KEY_RIGHT))qrPage=(qrPage+1)%qrPages;
        }
        return;
    }
    if(camera.active){
        if((k&KEY_B)||hit(k,16,166,288)){closeCamera();soundCue(SE_CANCEL);}
        else if(!updateCamera()){closeCamera();menuNotice="camera_error";soundCue(SE_ERROR);}
        else if(qrState==QR_URL){closeCamera();soundCue(SE_OPEN);}
        return;
    }
    if(menuNotice&&!strcmp(menuNotice,"camera_error")){
        if((k&(KEY_A|KEY_B))||hit(k,16,166,288)){menuNotice=NULL;soundCue(SE_CANCEL);}
        return;
    }
    if(confirming){
        if((k&KEY_B)||hit(k,164,183,146)||((k&KEY_A)&&!deleteSelected)){
            confirming=false;soundCue(SE_CANCEL);
        }else if(((k&KEY_A)&&deleteSelected)||hit(k,10,183,146)){
            confirming=false;
            bool ok=removeModule(library+*index);
            loadEditors();
            if(*index>=available)*index=available?available-1:0;
            loadError=false;menuNotice=ok?"removed":"remove_error";
            soundCue(ok?SE_REMOVE:SE_ERROR);
        }else if(k&(KEY_LEFT|KEY_RIGHT)){deleteSelected=!deleteSelected;soundCue(SE_CURSOR);}
        return;
    }
    if(up.offer){
        if((k&KEY_B)||hit(k,164,183,146)){up.offer=false;soundCue(SE_CANCEL);}
        else if((k&KEY_A)||hit(k,10,183,146)){
            up.offer=false;
            menuNotice=installUpdate(up.fresh?NULL:library+*index);
            loadEditors();*index=0;
            for(int i=0;i<available;i++)
                if(!strncmp(library[i].path,up.folder,strlen(up.folder))&&library[i].path[strlen(up.folder)]=='/')*index=i;
            soundCue(!strcmp(menuNotice,"updated")||!strcmp(menuNotice,"installed")?SE_OPEN:SE_ERROR);
        }
        return;
    }
    if(k){menuNotice=NULL;up.status[0]=0;}
    if((k&KEY_X)||hit(k,164,12,146)){
        if(!openCamera()){menuNotice="camera_error";soundCue(SE_ERROR);}
        else soundCue(SE_OPEN);
    }else if(available&&((k&KEY_Y)||hit(k,10,12,146))){
        confirming=true;deleteSelected=false;soundCue(SE_WARNING);
    }else if(!available){if(k&KEY_A)soundCue(SE_ERROR);}
    else if((k&KEY_R)||hit(k,164,145,146)){
        requestUpdate(index,NULL);
    }else if((k&KEY_A)||hit(k,10,145,146)){
        *active=startEditor(*index);loadError=!*active;soundCue(*active?SE_OPEN:SE_ERROR);
    }else if(nav&KEY_UP)*index=(*index+available-1)%available;
    else if(nav&KEY_DOWN)*index=(*index+1)%available;
}
