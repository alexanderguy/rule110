#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int ETHER[]={0,0,0,1,0,0,1,1,0,1,1,1,1,1};
static const struct{int p;int b;}C2L[14]={
    {0,1},{1,1},{2,1},{0,1},{1,1},{2,1},{3,1},{4,1},
    {0,0},{1,0},{2,0},{0,0},{0,0},{1,0}};
static void fe(int*c,int s,int e,int p){
    for(int i=s;i<e;i++) c[i]=ETHER[((i-p)%14+14)%14];
}
static int place_c2(int*c,int*cur,int*ph,int w){
    int lp=((*ph)%14+14)%14,tgt=C2L[lp].p,bv=C2L[lp].b;
    while((*cur%14+14)%14!=tgt){if(*cur<w)c[*cur]=ETHER[((*cur-*ph)%14+14)%14];(*cur)++;}
    int pos=*cur;if(pos<w)c[pos]=bv;*ph+=3;(*cur)++;return pos;
}
static int best_phase(const int*c,int center,int w){
    int best=-1,bs=0;
    for(int p=0;p<14;p++){int s=0;for(int d=-7;d<=7;d++){int i=center+d;if(i>=0&&i<w&&c[i]==ETHER[((i-p)%14+14)%14])s++;}if(s>bs){bs=s;best=p;}}
    return best;
}
static int place_a4_group(int*c, int pos, int*phase, int w) {
    (void)w;
    int a4b[]={0,1,1,1,0};
    int seps[]={24,10,24};
    int cursor=pos;
    for(int i=0;i<4;i++){
        while(cursor%14!=0&&cursor%14!=6&&cursor%14!=12){
            c[cursor]=ETHER[((cursor-*phase)%14+14)%14];cursor++;
        }
        for(int j=0;j<5;j++) c[cursor+j]=a4b[j];
        *phase+=10;cursor+=5;
        if(i<3){fe(c,cursor,cursor+seps[i],*phase);cursor+=seps[i];}
    }
    return cursor;
}

static int count_c2_phase_profile(const int*cells, int w, int start, int end) {
    int count=0, prev=-1, last=-100;
    for(int i=start;i<end;i+=2){
        int ph=best_phase(cells,i,w);
        if(prev>=0&&ph>=0&&ph!=prev){
            int diff=((ph-prev)%14+14)%14;
            if(diff==3&&i-last>28){count++;last=i;}
        }
        prev=ph;
    }
    return count;
}

int main(void) {
    tap_plan(3);

    int w=50000, margin=12000;
    int*c=malloc((size_t)w*sizeof(int));
    int phase=0, cursor=0;

    fe(c,0,margin,0); cursor=margin;

    /* 5 ossifier groups */
    int inter_gap=14*15+5;
    for(int g=0;g<5;g++){
        cursor=place_a4_group(c,cursor,&phase,w);
        if(g<4){fe(c,cursor,cursor+inter_gap,phase);cursor+=inter_gap;}
    }

    /* Gap to tape */
    fe(c,cursor,cursor+4000,phase); cursor+=4000;

    /* 3 C2 tape data */
    for(int i=0;i<3;i++){
        place_c2(c,&cursor,&phase,w);
        if(i<2){fe(c,cursor,cursor+16,phase);cursor+=16;}
    }

    /* Crossing gap */
    fe(c,cursor,cursor+86,phase); cursor+=86;

    /* Ebar */
    while(ETHER[((cursor-phase)%14+14)%14]!=1){
        c[cursor]=ETHER[((cursor-phase)%14+14)%14];cursor++;
    }
    c[cursor]=1;c[cursor+1]=0;c[cursor+2]=0;
    phase+=7;cursor+=3;
    fe(c,cursor,w,phase);

    /* Initial C2 count */
    int init_c2 = count_c2_phase_profile(c, w, margin-500, w-margin+500);
    fprintf(stderr, "# Initial C2 count: %d\n", init_c2);
    tap_ok(init_c2 >= 2, "initial tape has multiple C2 gliders");

    /* Evolve 10000 gen */
    Automaton*a=automaton_create_from_cells(c,w);
    for(int g=0;g<10000;g++) automaton_step(a);

    /* Check: non-ether cells persist */
    int non_eth=0;
    for(int i=margin;i<w-margin;i++){
        int match=0;
        for(int p=0;p<14;p++){
            int s=0;
            for(int d=-3;d<=3;d++){int j=i+d;
                if(j>=0&&j<w&&a->cells[j]==ETHER[((j-p)%14+14)%14])s++;}
            if(s>=6){match=1;break;}
        }
        if(!match) non_eth++;
    }
    fprintf(stderr, "# After 10000 gen: %d non-ether cells\n", non_eth);

    int final_c2 = count_c2_phase_profile(a->cells, w, margin, w-margin);
    fprintf(stderr, "# Final C2 count: %d\n", final_c2);

    tap_ok(non_eth > 0, "glider structures persist after 10000 generations");
    tap_ok(final_c2 >= 1, "C2 gliders survive the multi-ossifier CTS step");

    automaton_destroy(a);
    free(c);
    return tap_finish();
}
