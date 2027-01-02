#pragma once
#include <stdint.h>
#include <math.h>

inline bool atlasRange(uint32_t begin,uint32_t end,uint32_t size) {
    return begin>=6412 && end<=size && end>=begin && end-begin>=7442 &&
        (end-begin-7442)%9==0 && end-begin-7442<=36000;
}

// March a single DEM cell, south-west, south-east, north-east, north-west.
// The callback gets the contour height and endpoints in cell coordinates.
template<class Line> void atlasCell(int a,int b,int c,int d,int step,Line line) {
    const int z[]={a,b,c,d,a};
    int lo=a,hi=a;
    for(int i=1;i<4;i++){ if(z[i]<lo) lo=z[i]; if(z[i]>hi) hi=z[i]; }
    if(step<=0 || lo < -100 || hi>9000 || hi==lo) return;
    const int x[]={0,1,1,0,0},y[]={0,0,1,1,0};
    for(int h=(int)ceilf((lo+1)/(float)step)*step;h<=hi;h+=step) {
        float X[4],Y[4]; int n=0;
        for(int i=0;i<4;i++) {
            if((z[i]<h)==(z[i+1]<h)) continue;
            const float t=(float)(h-z[i])/(z[i+1]-z[i]);
            X[n]=x[i]+(x[i+1]-x[i])*t;
            Y[n]=y[i]+(y[i+1]-y[i])*t;
            n++;
        }
        if(n==4 && ((a<h)==(a+b+c+d<4*h))) {
            line(h,X[0],Y[0],X[1],Y[1]); line(h,X[2],Y[2],X[3],Y[3]);
        } else if(n>=2) {
            line(h,X[0],Y[0],X[n-1],Y[n-1]);
            if(n==4) line(h,X[1],Y[1],X[2],Y[2]);
        }
    }
}
