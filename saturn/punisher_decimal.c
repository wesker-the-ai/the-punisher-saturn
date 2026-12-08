#include "punisher_decimal.h"
uint32_t punisher_abcd(uint32_t destination,uint32_t source,int *extend)
{
    unsigned d=destination&255u,s=source&255u,x=extend&&*extend!=0;
    unsigned value=d+s+x,carry;
    if((d&15u)+(s&15u)+x>9u)value+=6;
    carry=value>0x99u;if(carry)value+=0x60;
    if(extend)*extend=(int)carry;
    return (uint8_t)value;
}
uint32_t punisher_sbcd(uint32_t destination,uint32_t source,int *extend)
{
    unsigned d=destination&255u,s=source&255u;
    int x=extend && *extend!=0;
    int low=(int)(d&15u)-(int)(s&15u)-x;
    int value=(int)d-(int)s-x,borrow;
    if(low<0)value-=6;
    borrow=value<0;
    if(borrow)value-=0x60;
    if(extend)*extend=borrow;
    return (uint8_t)value;
}
