// Indices match the five pedalboard inputs. 5..8 mirror the portable sources.
static int mixDB[5]={-10,0,0,0,5};
static float mixOffset[2];
static int mix_channel(int i){return i<5?i:i==8?4:i-5;}
static void mix_set(int k,int db){
    mixDB[k]=db;
    mi_volume(k,db==-40?0:powf(10.f,.05f*db));
}
static void mix_file(bool save){
    char path[360];snprintf(path,sizeof path,"%s/mixer-v1.bin",W.dataDir);
    FILE *f=fopen(path,save?"wb":"rb");
    if(f){
        int levels[5];
        if(save)fwrite(mixDB,sizeof mixDB,1,f);
        else if(fread(levels,sizeof levels,1,f)==1)
            for(int i=0;i<5;i++)if(levels[i]>=-40&&levels[i]<=6)mixDB[i]=levels[i];
        fclose(f);
    }
    if(!save)for(int k=0;k<5;k++)mix_set(k,mixDB[k]);
}
static Q4 mix_rot(int i){
    return i<5?loop_rot():qmul(IN.q[i-5],qaxis(v3(1,0,0),i==6?-.1f:-.46f));
}
static V3 mix_point(int i,float x,float y,float z){
    static const V3 mounts[]={{.506f,.99f,.034f},{.586f,1.09f,.11f},{.11f,.75f,.102f},{.535f,1.145f,-.046f}};
    V3 c=i<5?loop_at(v3((i-2)*.181f,.36f,0)):in_w(i-5,mounts[i-5]);
    return vadd(c,qrot(mix_rot(i),v3(x,y,z)));
}
static float mix_y(int k){return -.099f+(mixDB[k]+40)*(.169f/46);}
static float mix_local_y(int i,V3 p){return qrot(qconj(mix_rot(i)),vsub(p,mix_point(i,0,0,0))).y;}
static int mix_target(V3 p){
    for(int i=0;i<9;i++){
        V3 l=qrot(qconj(mix_rot(i)),vsub(p,mix_point(i,0,0,0)));
        if(fabsf(l.x)<.061f&&l.y>-.128f&&l.y<.093f&&l.z>-.033f&&l.z<.083f)return i;
    }
    return -1;
}
static bool mix_grip(int h,bool g,bool fresh,V3 p){
    if(!g){mixHeld[h]=-1;return false;}
    if(fresh){
        int i=mix_target(p);
        if(i<0||mix_channel(i)==mix_channel(mixHeld[1-h]))return false;
        mixHeld[h]=i;
        float offset=mix_local_y(i,p)-mix_y(mix_channel(i));
        mixOffset[h]=fabsf(offset)<.029f?offset:0;
    }
    int i=mixHeld[h];if(i<0)return false;
    int k=mix_channel(i);
    int db=roundf(clampf((mix_local_y(i,p)-mixOffset[h]+.099f)*46/.169f-40,-40,6));
    if(db!=mixDB[k])mix_set(k,db);
    return true;
}
static void mix_draw(void){
    static const char *names[]={"MERIDIAN","LOOM","SWARM","FM-1","PULSE"};
    static unsigned tex[5];static int shown[5];
    Col body=hexcol(0x21262c,1),slot=hexcol(0x080c10,1),ivory=hexcol(0xe8e2d6,1);
    boxq(loop_at(v3(0,.36f,-.032f)),loop_rot(),v3(.955f,.31f,.062f),body,0);
    for(int i=0;i<9;i++){
        int k=mix_channel(i);Q4 q=mix_rot(i);Col tint=patch_color(k);
        if(i>=5){
            boxq(mix_point(i,0,0,-.031f),q,v3(.133f,.293f,.062f),body,0);
            static const V3 anchors[]={{.47f,.8f,0},{.56f,1.09f,0},{0,.71f,0},{.51f,.918f,-.09f}};
            draw_beam(in_w(i-5,anchors[i-5]),mix_point(i,0,0,-.05f),body,.022f,0);
        }
        if(!tex[k]||shown[k]!=mixDB[k]){
            uint32_t pixels[160*56];Canvas canvas={pixels,160,56};char s[24];
            cv_clear(&canvas,rgb(0x10151a));
            cv_text(&canvas,names[k],80,4,2,rgb(0xf2ebda),1);
            snprintf(s,sizeof s,"VOL %+d dB",mixDB[k]);
            cv_text(&canvas,mixDB[k]==-40?"MUTE":s,80,31,2,rgb(mixDB[k]==-40?0xff8656:0x88e6c9),1);
            if(!tex[k])tex[k]=gfx_tex_create(160,56,pixels,false);
            else gfx_tex_update(tex[k],160,56,pixels);
            shown[k]=mixDB[k];
        }
        gfx_draw(MESH_QUAD,mtrs(mix_point(i,0,.115f,.002f),q,v3(.124f,.0434f,1)),col(1,1,1,1),tex[k],NULL,.76f);
        float y=mix_y(k);
        boxq(mix_point(i,0,-.015f,.001f),q,v3(.014f,.179f,.004f),slot,0);
        if(y>-.099f)boxq(mix_point(i,0,(y-.099f)*.5f,.004f),q,v3(.006f,y+.099f,.003f),tint,.48f);
        boxq(mix_point(i,0,.048f,.002f),q,v3(.107f,.002f,.002f),ivory,.2f);
        boxq(mix_point(i,0,y,.016f),q,v3(.078f,.037f,.028f),mixHeld[0]==i||mixHeld[1]==i?ivory:tint,.14f);
        boxq(mix_point(i,0,y,.031f),q,v3(.074f,.004f,.002f),slot,0);
    }
}
