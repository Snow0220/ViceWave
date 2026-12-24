#define LENGTH(a) (sizeof(a)/sizeof((a)[0]))



typedef struct {float a[3],b[3];unsigned name;} Segment;
typedef struct {int key;unsigned start,count;} Cell;
#include "roads.inc"
typedef struct {unsigned name;float dist;} Hit;
static void road_cell(const float p[3],Hit hit[2],int key,float limit){
    size_t lo=0,hi=LENGTH(cells);
    while(lo<hi){size_t mid=(lo+hi)/2;if(cells[mid].key<key)lo=mid+1;else hi=mid;}
    if(lo>=LENGTH(cells)||cells[lo].key!=key)return;
    const Cell *cell=cells+lo;
    for(unsigned i=0;i<cell->count;i++){
        const Segment *s=segments+refs[cell->start+i];
        float v[3],d[3],dot=0,len=0,dist=0;
        for(int j=0;j<3;j++){v[j]=p[j]-s->a[j];d[j]=s->b[j]-s->a[j];dot+=v[j]*d[j];len+=d[j]*d[j];}
        if(len<=0)continue;
        float t=fminf(1,fmaxf(0,dot/len));
        for(int j=0;j<3;j++){float r=v[j]-t*d[j];dist+=r*r;}
        if(dist>limit*limit)continue;
        dist=sqrtf(dist);
        if(dist<hit[0].dist){
            if(hit[0].name!=s->name)hit[1]=hit[0];
            hit[0]=(Hit){s->name,dist};
        }else if(s->name!=hit[0].name && dist<hit[1].dist)hit[1]=(Hit){s->name,dist};
    }
}

#undef LENGTH

// Only broaden the lookup when a close road cannot be named. Never pick a side at a tie.
static unsigned road_label(const float p[3],bool *area){
    *area=false;
    for(int j=0;j<3;j++)if(!isfinite(p[j])||fabsf(p[j])>100000)return 0;
    if(!p[0]&&!p[1])return 0;
    int x=(int)floorf(p[0]/128),y=(int)floorf(p[1]/128);
    Hit h[2]={{0,70},{0,70}};
    road_cell(p,h,x*1024+y,25);
    if(h[0].dist>20){
        for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++){
            if(fabsf(p[0]-(x+i)*128-64)>132||fabsf(p[1]-(y+j)*128-64)>132)continue;
            road_cell(p,h,(x+i)*1024+y+j,68);
        }
        *area=h[0].dist>20;
    }
    if(!h[0].name||h[0].name>=sizeof streets/sizeof *streets||h[0].dist>60||
       (h[1].name&&h[1].dist-h[0].dist<(*area?8.f:3.f)))return 0;
    return h[0].name;
}
