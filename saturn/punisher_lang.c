#include "punisher_lang.h"
#include "punisher_lang_data.h"
#include "punisher_textfit_data.h"
#include "punisher_langsite_data.h"

void punisher_lang_apply(uint8_t *program,int language,int fit)
{
    unsigned i,k;
    if(language<0||language>=PUNISHER_LANGS)language=PUNISHER_LANG_ENGLISH;
    for(i=0;i<sizeof punisher_lang_patch/sizeof punisher_lang_patch[0];i++){
        const unsigned char *from=punisher_lang_patch[i].text[language];
        uint8_t *to=program+punisher_lang_patch[i].at;
        for(k=0;k<punisher_lang_patch[i].bytes;k++)to[k]=from[k];
    }
    /* The places of the common code that ask for the region because of the text shown ask for the language byte
     * (the entry above that writes PUNISHER_LANG_AT): for the interpreter; the translated code has them changed when
     * it is generated (tools/punisher_lang_sites.py). cmpi.b #n,$ada75.l: the address is its last four bytes. */
    for(i=0;i<sizeof punisher_lang_site/sizeof punisher_lang_site[0];i++){
        uint8_t *to=program+punisher_lang_site[i]+4u;
        to[0]=(uint8_t)(PUNISHER_LANG_AT>>24);to[1]=(uint8_t)(PUNISHER_LANG_AT>>16);to[2]=(uint8_t)(PUNISHER_LANG_AT>>8);to[3]=(uint8_t)PUNISHER_LANG_AT;
    }
    /* The texts that do not fit in 352 pixels, moved in (tools/text_fit.py); the rolling text of the ending is
     * placed by its routine (punisher_lang_code.h). */
    punisher_lang_fit=(unsigned char)(fit!=0);
    if(fit)for(i=0;i<sizeof punisher_textfit_patch/sizeof punisher_textfit_patch[0];i++){
        const unsigned char *from=punisher_textfit_patch[i].text[language];
        uint8_t *to=program+punisher_textfit_patch[i].at;
        for(k=0;k<punisher_textfit_patch[i].bytes;k++)to[k]=from[k];
    }
}
/* REGION. The file (tools/region_table.py, from the programs the user has): "PREG", regions, patches, the region
 * byte of each region (the World's first), then for each patch its address (four bytes, high first), its length and
 * its bytes for each region in that order. */
unsigned punisher_region_count(const uint8_t *file){return file&&file[0]=='P'&&file[1]=='R'&&file[2]=='E'&&file[3]=='G'?file[4]:0u;}
unsigned punisher_region_id(const uint8_t *file,unsigned index){return index<punisher_region_count(file)?file[6u+index]:PUNISHER_REGION_WORLD;}
void punisher_region_apply(uint8_t *program,const uint8_t *file,unsigned region)
{
    unsigned regions=punisher_region_count(file),patches,column=0,i,k;const uint8_t *p;
    if(!regions)return;
    patches=file[5];
    for(i=0;i<regions;i++)if(file[6u+i]==region)column=i;    /* one the file does not have: the World's own bytes */
    p=file+6u+regions;
    for(i=0;i<patches;i++){
        uint32_t at=(uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];unsigned bytes=p[4];
        p+=5;
        for(k=0;k<bytes;k++)program[at+k]=p[column*bytes+k];
        p+=regions*bytes;
    }
}
