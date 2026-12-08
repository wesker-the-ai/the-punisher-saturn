#include "punisher_decimal.h"
volatile unsigned decimal_test_result,decimal_test_cases;
void decimal_test(void)
{
    unsigned a,b,x;decimal_test_result=0;decimal_test_cases=0;
    for(a=0;a<100;a++)for(b=0;b<100;b++)for(x=0;x<2;x++){
        unsigned pa=((a/10)<<4)|(a%10),pb=((b/10)<<4)|(b%10);
        int delta=(int)a-(int)b-(int)x,borrow=delta<0,extend=(int)x;
        unsigned value=(unsigned)(delta<0?delta+100:delta);
        unsigned expected=((value/10)<<4)|(value%10);
        if(punisher_sbcd(pa,pb,&extend)!=expected || extend!=borrow){decimal_test_result=0xbad;return;}
        decimal_test_cases++;
    }
    for(a=0;a<100;a++)for(b=0;b<100;b++)for(x=0;x<2;x++){
        unsigned pa=((a/10)<<4)|(a%10),pb=((b/10)<<4)|(b%10),sum=a+b+x;
        unsigned expected=(((sum%100)/10)<<4)|(sum%10);int extend=(int)x;
        if(punisher_abcd(pa,pb,&extend)!=expected || extend!=(int)(sum>=100)){decimal_test_result=0xbad;return;}
        decimal_test_cases++;
    }
    decimal_test_result=0x600d;
}
