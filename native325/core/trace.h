#pragma once
// Numeric records only, serialized on the existing background worker.
static struct {
    HANDLE file;
    LONGLONG last;
    U bytes,errors,used;
    char row[16384];
} trace;
static int occurrences(const Entry *a,U n,U key,U mask){
    U l=0,r=n;
    while(l<r){
        U m=l+(r-l)/2;
        if((a[m].key&mask)<key)l=m+1;else r=m;
    }
    if(l==n||(a[l].key&mask)!=key)return 0;
    return 1+(l+1<n&&(a[l+1].key&mask)==key);
}
static const char *miss_reason(Catalog *cat,U voice,U stream){
    int n=occurrences(cat->voices,cat->voice_count,voice,UINT32_MAX);
    if(!n)return "no_voice";
    if(n>1)return "ambiguous_voice";
    U l=0,r=cat->voice_count;
    while(l<r){
        U m=l+(r-l)/2;
        if(cat->voices[m].key<voice)l=m+1;else r=m;
    }
    U i=cat->voices[l].address;
    if(i>=cat->bank_count)return "invalid_bank";
    const Bank *b=cat->banks+i;
    if(b->base>cat->slot_count||b->key[0]>cat->slot_count-b->base)return "invalid_bank";
    n=occurrences(cat->slots+b->base,b->key[0],stream,STREAM_MASK);
    return !n?"no_stream":n>1?"ambiguous_stream":"no_record";
}
static bool tracing(void){return trace.file&&trace.file!=INVALID_HANDLE_VALUE;}
static void trace_event(U actor,SpeechKey key,U stream,const char *result){
    if(!tracing())return;
    size_t left=sizeof trace.row-trace.used;
    int n=snprintf(trace.row+trace.used,left,"%s%08x/%08x/%08x/%s/%08x/%08x/%08x/%u",
        trace.used?"|":"",actor,key.voice,stream,result,key.alt,key.query,key.partial,key.take);
    if(n<0||(size_t)n>=left){trace.errors++;return;}
    trace.used+=(U)n;
}
#ifdef VW_TEST
static void trace_tick(LONGLONG start,LONGLONG end,LONGLONG hz,ULONGLONG now,U game,U mode){
    if(!tracing())return;
    char head[192];
    int n=snprintf(head,sizeof head,"%llu,%u,%u,%u,%lld,%lld,%u,%u,%u,%u,%u,",
        now,game,mode,probe.stage,trace.last?(start-trace.last)*1000000LL/hz:0,
        (end-start)*1000000LL/hz,probe.playing,probe.keys,probe.hits,probe.visible,trace.errors);
    trace.last=start;
    DWORD written=0;
    if(n<=0||(size_t)n>=sizeof head||n+trace.used+2>sizeof trace.row)goto stop;
    memmove(trace.row+n,trace.row,trace.used);
    memcpy(trace.row,head,n);
    trace.used+=n;
    memcpy(trace.row+trace.used,"\r\n",2);trace.used+=2;
    if(!WriteFile(trace.file,trace.row,trace.used,&written,NULL)||written!=trace.used)goto stop;
    trace.bytes+=written;trace.used=trace.errors=0;
    if(trace.bytes<16*1024*1024)return;
stop:
    CloseHandle(trace.file);trace.file=NULL;
}

#endif
