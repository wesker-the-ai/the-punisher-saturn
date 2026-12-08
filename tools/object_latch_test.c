#include "cpsdash_object_latch.h"
CpsDashVideoRam object_video;
CpsDashObjectLatch object_latched;
uint32_t object_register,object_guards;
int object_return;
void object_test_init(void){cpsdash_object_latch_init(&object_latched);}
void object_test_capture(void)
{object_return=cpsdash_object_latch_capture(&object_latched,&object_video,(uint16_t)object_register);}
void object_test_guards(void)
{
    object_guards=0;
    if(cpsdash_object_latch_capture(&object_latched,0,0x9000)==-1)object_guards++;
    if(cpsdash_object_latch_capture(0,&object_video,0x9000)==-1)object_guards++;
    if(cpsdash_object_latch_capture(&object_latched,&object_video,0x92f9)==-1)object_guards++;
    if(cpsdash_object_latch_capture(&object_latched,&object_video,0x9300)==-1)object_guards++;
}
