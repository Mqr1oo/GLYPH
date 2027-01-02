#pragma once
#include <math.h>
#include <stdint.h>

// Approximate solar time (NOAA General Solar Position Calculations).
// -2 means unknown / no sunset, -1 means outside daylight.
inline int tripLight(int year,int month,int day,int hour,int minute,double lat,double lon) {
    if (year<2024 || year>2099 || month<1 || month>12 || hour<0 || hour>23 ||
        minute<0 || minute>59 || !(fabs(lat)<89.9 && fabs(lon)<=180)) return -2;
    int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    bool leap=year%4==0;
    days[1]+=leap;
    if (day<1 || day>days[month-1]) return -2;
    for(int i=1;i<month;i++) day+=days[i-1];
    const double r=0.017453292519943295;
    const double g=360*r/(365+leap)*(day-1+(hour-12)/24.0);
    const double eq=229.18*(.000075+.001868*cos(g)-.032077*sin(g)-.014615*cos(2*g)-.040849*sin(2*g));
    const double d=.006918-.399912*cos(g)+.070257*sin(g)-.006758*cos(2*g)
                  +.000907*sin(2*g)-.002697*cos(3*g)+.00148*sin(3*g);
    const double a=cos(90.833*r)/(cos(lat*r)*cos(d))-tan(lat*r)*tan(d);
    if(a < -1) return -2;
    if(a > 1) return -1;
    const double half=4*acos(a)/r;
    const double t=fmod(1440+hour*60+minute+eq+4*lon,1440.0)-720;
    return fabs(t)>half ? -1 : (int)(half-t);
}

inline bool tripTurn(int light,int elapsed,int batteryMinutes) {
    // Assume same duration for the return, with an extra half hour.
    return (light!=-2 && light<=elapsed+30) ||
           (batteryMinutes>=0 && batteryMinutes<=elapsed+30);
}

struct TripImpact {
    bool watching=false;
    uint32_t previous=0, impact=0, quiet=0;
    float ax=0,ay=0,az=0;
    bool sample(uint32_t now,float x,float y,float z,bool enabled) {
        const float g=sqrtf(x*x+y*y+z*z);
        if(!enabled || !isfinite(g)) { watching=false; return false; }
        if(now-previous>500) watching=false;
        previous=now;
        if(g>=18.0f) { watching=true; impact=quiet=now; }
        if(fabsf(g-9.81f)>1.1f || fabsf(x-ax)+fabsf(y-ay)+fabsf(z-az)>1.4f) quiet=now;
        ax=x;ay=y;az=z;
        if(now-impact>30000) watching=false;
        if(!watching || now-quiet<15000) return false;
        watching=false;
        return true;
    }
};
