#include "punisher_coroutine.h"

extern void punisher_coroutine_start(void);
typedef char context_layout_must_be_36_bytes[sizeof(PunisherCoroutine)==36?1:-1];
int punisher_coroutine_init(PunisherCoroutine *context,void *stack,size_t bytes,
    PunisherCoroutineEntry entry,void *argument,PunisherCoroutineFinish finish)
{
    uintptr_t base=(uintptr_t)stack,top;
    unsigned i;
    if(!context || !stack || !entry || !finish || bytes<128 ||
       base>UINTPTR_MAX-bytes)return -1;
    top=(base+bytes)&~(uintptr_t)7;
    if(top-base<128)return -1;
    for(i=0;i<8;i++)context->r[i]=0;
    context->r[0]=(uint32_t)(uintptr_t)entry; /* r8 */
    context->r[1]=(uint32_t)(uintptr_t)argument; /* r9 */
    context->r[2]=(uint32_t)(uintptr_t)finish; /* r10 */
    context->r[7]=(uint32_t)top; /* r15 */
    context->pr=(uint32_t)(uintptr_t)punisher_coroutine_start;
    return 0;
}
