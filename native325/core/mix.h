#pragma once
typedef struct {int start;U key,marker;} MixMark;
typedef struct {U key;int ms;U marker;} MixResult;
#include "markers.inc"
static MixResult mix_song(U station,U program,int pos){
    const MixMark *marks;
    unsigned count;
    int end;
    if(station==0x2d31ab60u && program==0xb339be6cu){
        marks=marks_2d31ab60;count=sizeof marks_2d31ab60/sizeof *marks;end=3004700;
    }else if(station==0xacbc6409u && program==0x248a04d7u){
        marks=marks_acbc6409;count=sizeof marks_acbc6409/sizeof *marks;end=7231718;
    }else return (MixResult){program,pos,0};
    if(pos<0||pos>=end)return (MixResult){0,-1,0};
    unsigned lo=0,hi=count;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        if(marks[mid].start<=pos)lo=mid+1;else hi=mid;
    }
    if(!lo)return (MixResult){0,-1,0};
    const MixMark *m=&marks[lo-1];
    return (MixResult){m->key,m->key?pos-m->start:-1,m->marker};
}
