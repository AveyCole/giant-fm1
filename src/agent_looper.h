#pragma once
#include <stdint.h>
#include <stdbool.h>
#define AL_POINTS 128
#define AL_RATE 32000
#define AL_LAYERS 8
#define AL_SECONDS 48
enum { AL_REC, AL_DUB, AL_PLAY, AL_UNDO, AL_AUTO, AL_TIME, AL_DOWN, AL_UP, AL_CLEAR, AL_COUNT,
       AL_SOURCE, AL_LINK, AL_CLICK };
enum { AL_EMPTY, AL_RECORDING, AL_PLAYING, AL_DUBBING, AL_STOPPED, AL_WAIT };
typedef struct {
    int start,end,state,layers,frames,pos,bars,level,source;
    bool autoDub,link,click;
    int wave[AL_POINTS];
} LoopView;
bool agent_snapshot(int bank);
int agent_render_snapshot(int16_t **pcm);
void agent_stop_all(void);
void agent_init(void);
void agent_bpm(int bpm);
bool agent_trim(int bank,int start,int end);
bool agent_cmd(int bank,int action);
void agent_view(int bank,LoopView *out);
void agent_process(int16_t *io,int frames);
void agent_monitor(int16_t *io,int frames);
