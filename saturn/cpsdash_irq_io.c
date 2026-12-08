#include "cpsdash_irq_io.h"
static int index_of(uint32_t address)
{
    if(address<0x800100u||address>=0x800180u||(address&1))return -1;
    return (int)((address-0x800100u)/2);
}
void cpsdash_irq_io_latch(CpsDashIrqIo *io,uint8_t system,uint16_t players,uint8_t status,uint8_t ready)
{
    if(!io)return;
    punisher_inputs_latch(&io->inputs,system,players);io->video_status=status;io->qsound_ready=ready;
}
void cpsdash_irq_io_init(CpsDashIrqIo *io,uint8_t system,uint16_t players,uint8_t status,uint8_t ready)
{
    unsigned i;if(!io)return;
    cpsdash_irq_io_latch(io,system,players,status,ready);
    for(i=0;i<64;i++)io->registers[i]=0;
    io->registers_seeded=0;io->palette=0;io->video=0;
    io->written[0]=io->written[1]=0;io->coin_control=0;io->qsound_written=0;
    for(i=0;i<32;i++)io->qsound_mailbox[i]=0;
}
int cpsdash_irq_io_read8(const CpsDashIrqIo *io,uint32_t address,uint8_t *value)
{
    if(!io||!value)return -1;
    if(address==0xf1801fu){*value=io->qsound_ready;return 0;}
    if(address==0x80001eu){*value=io->video_status;return 0;}
    return punisher_inputs_read8(&io->inputs,address,value);
}
int cpsdash_irq_io_read16(const CpsDashIrqIo *io,uint32_t address,uint16_t *value)
{
    if(!io||!value)return -1;
    return punisher_inputs_read16(&io->inputs,address,value);
}
int cpsdash_irq_io_write8(CpsDashIrqIo *io,uint32_t address,uint8_t value)
{
    if(!io)return -1;
    if(address>=0xf18000u&&address<0xf18020u){
        unsigned offset=address-0xf18000u;io->qsound_mailbox[offset]=value;io->qsound_written|=1u<<offset;
        if(offset==31)io->qsound_ready=value;
        return 0;
    }
    if(address!=0x800030u)return -1;
    io->coin_control=value;return 0;
}
int cpsdash_irq_io_write16(CpsDashIrqIo *io,uint32_t address,uint16_t value)
{
    int index=index_of(address);if(!io||index<0)return -1;
    io->registers[index]=value;io->written[index/32]|=1u<<(index%32);
    if(address==0x80010au&&io->palette)
        return cpsdash_palette_latch_transfer(io->palette,io->video,io->registers[0x4c/2],value);
    return 0;
}
int cpsdash_irq_io_register(const CpsDashIrqIo *io,uint32_t address,uint16_t *value)
{
    int index=index_of(address);if(!io||!value||index<0)return -1;
    if(!io->registers_seeded&&!(io->written[index/32]&(1u<<(index%32))))return 0;
    *value=io->registers[index];return 1;
}

int cpsdash_irq_io_seed_registers(CpsDashIrqIo *io,const uint8_t *data,size_t bytes)
{
    unsigned i;if(!io||!data||bytes!=128)return -1;
    for(i=0;i<64;i++)io->registers[i]=(uint16_t)(((unsigned)data[i*2]<<8)|data[i*2+1]);
    io->registers_seeded=1;return 0;
}
int cpsdash_irq_io_bind_palette(CpsDashIrqIo *io,CpsDashPaletteLatch *palette,const CpsDashVideoRam *video)
{
    if(!io||!palette||!video)return -1;
    io->palette=palette;io->video=video;return 0;
}
