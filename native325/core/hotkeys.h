#pragma once
#include <wchar.h>
#include <stdio.h>
static inline int bind_base(unsigned k){
    return (k>=112&&k<=123)||(k>='A'&&k<='Z')||(k>='0'&&k<='9');
}
static inline int bind_allowed(unsigned b){
    unsigned k=b&255,m=b>>8;
    if(!bind_base(k)||m>7|| (k==115&&(m&4))) return 0;
    if((k>='1'&&k<='4')||k=='T'||k=='L'||k=='R'||k=='C')return 0;
    if((m&2)&&(k=='Z'||k=='Y'))return 0;
    return !(m==6&&(k=='H'||k=='O'||k=='F'||k=='G'||k=='P'||k=='U'||k=='0'||k=='D'||k=='M'));
}
static inline void bind_name(unsigned b,wchar_t *out){
    unsigned k=b&255;
    int n=swprintf(out,32,L"%ls%ls%ls",b&512?L"Ctrl+":L"",b&1024?L"Alt+":L"",b&256?L"Shift+":L"");
    if(k>=112)swprintf(out+n,32-n,L"F%u",k-111);
    else {out[n]=(wchar_t)k;out[n+1]=0;}
}
static inline unsigned bind_parse(const wchar_t *str){
    wchar_t buf[32];
    for(unsigned m=0;m<8;m++)for(unsigned k=48;k<=123;k++){
        unsigned b=k|(m<<8);
        if(!bind_allowed(b))continue;
        bind_name(b,buf);
        if(!wcscmp(buf,str))return b;
    }
    return 0;
}
