"""Tabla para empezar en un area (avance 101).

Lee lo que escribe `punisher_host` con PUNISHER_WAVE_OUT en una partida completa: el gestor de oleadas (FF7656)
y los limites de camara (FF73B4) en el momento en que el director del nivel (FF7716) da por terminada cada area. Escribe una cabecera C comun a
PC y Saturn: el paso del director que termina cada area y los 32 primeros bytes del gestor de oleadas."""
import argparse
STEP=[[2,6],[8,0xe],[8,0xa],[2,6,0xa,0xc],[2,4,6,8],[6,0xa,0xe,0x12]]
AREAS=[3,3,3,4,4,5]
SLIDE=[(2,1),(3,1),(3,2),(5,2)]
SETTLE=[(5,2,20)]  # hacia donde mira el jugador al terminar el area (FF8E87): el paseo del guion sigue esa direccion
def main():
    p=argparse.ArgumentParser();p.add_argument('log');p.add_argument('--out',required=True);a=p.parse_args()
    seen={};cam={};end={}
    for l in open(a.log):
        if l.startswith('E'):
            _,s,ar,ph,irq,c,pl=l.split();k=(int(s),int(ar)-1)
            if ar==ph and k not in end:end[k]=(bytes.fromhex(c),bytes.fromhex(pl))
            continue
        s,ar,ph,irq,h,c,pl=l.split();s=int(s);ar=int(ar)
        if s<6 and ar==int(ph) and (s,ar) not in seen:
            cam[(s,ar)]=(bytes.fromhex(c),bytes.fromhex(pl))
            seen[(s,ar)]=bytes.fromhex(h)[:0x20]+bytes.fromhex(c)[0x74:0x7a]
    out=['/* Generado por tools/area_table.py: no editar. */','#ifndef PUNISHER_AREA_DATA_H','#define PUNISHER_AREA_DATA_H','#ifndef PUNISHER_AREA_ATTR','#define PUNISHER_AREA_ATTR','#endif',
         'static const unsigned char punisher_area_count[6]={%s};'%','.join(map(str,AREAS)),
         '/* Paso del director (FF771E) que da por terminada el area [nivel][area]. */',
         'static const unsigned char punisher_area_step[6][4]={%s};'%','.join('{%s}'%','.join(map(str,r)) for r in STEP),
         '/* Al terminar el area [nivel][area]: gestor de oleadas (FF7656, 32 bytes) y limites de camara (FF73B4, 6 bytes). */',
         'static const unsigned char punisher_area_wave[6][4][38] PUNISHER_AREA_ATTR={']
    for s in range(6):
        rows=[]
        for ar in range(4):
            if ar<AREAS[s]-1:
                assert (s,ar) in seen,(s,ar);rows.append('{%s}'%','.join(str(x) for x in seen[(s,ar)]))
            else:rows.append('{0}')
        out.append('{'+',\n '.join(rows)+'},')
    out+=['};','/* Cambios de area sin fundido (el guion no recoloca la camara): camara (FF7340, 512 bytes) y X, Y, orientacion, paseo dado por hecho y altura del jugador, todo como queda al terminar el cambio. */',
          'static const unsigned char punisher_area_slide[%d][2]={%s};'%(len(SLIDE),','.join('{%d,%d}'%k for k in SLIDE)),
          'static const unsigned short punisher_area_place[%d][5]={%s};'%(len(SLIDE),','.join('{%d,%d,%d,%d,%d}'%(int.from_bytes(end[k][1][0:2],'big'),int.from_bytes(end[k][1][8:10],'big'),end[k][1][12],1,int.from_bytes(end[k][1][4:6],'big')) for k in SLIDE)),
          'static const unsigned char punisher_area_camera[%d][512] PUNISHER_AREA_ATTR={'%len(SLIDE)]+['{%s},'%','.join(str(x) for x in end[k][0]) for k in SLIDE]
    out+=['};','/* Donde esta el primer jugador al terminar el area [nivel][area] en una partida: X, Y, altura. El guion de salida lo lleva andando desde donde este. */',
          'static const unsigned short punisher_area_from[6][4][3]={%s};'%','.join('{%s}'%','.join('{%d,%d,%d}'%((int.from_bytes(cam[(s,ar)][1][0:2],'big'),int.from_bytes(cam[(s,ar)][1][8:10],'big'),int.from_bytes(cam[(s,ar)][1][4:6],'big')) if (s,ar) in cam and ar<AREAS[s]-1 else (0,0,0)) for ar in range(4)) for s in range(6))]
    hops=[(s,ar) for s in range(6) for ar in range(AREAS[s]-1) if (s,ar) not in SLIDE]
    out+=['/* La camara (FF7340, 512 bytes) al terminar el area [nivel][area] en una partida: fila de punisher_area_cam0 (255: no hay, cambio sin fundido). */',
          'static const unsigned char punisher_area_cam0_at[6][4]={%s};'%','.join('{%s}'%','.join(str(hops.index((s,ar)) if (s,ar) in hops else 255) for ar in range(4)) for s in range(6)),
          'static const unsigned char punisher_area_cam0[%d][512] PUNISHER_AREA_ATTR={'%len(hops)]+['{%s},'%','.join(str(x) for x in cam[k][0]) for k in hops]+['};']
    out+=['/* Areas cuyo decorado (puertas) hace falta para salir de ellas: [nivel, area, fotogramas que se dejan correr]. */',
          'static const unsigned char punisher_area_settle[%d][3]={%s};'%(len(SETTLE),','.join('{%d,%d,%d}'%k for k in SETTLE)),'#endif','']
    open(a.out,'w',newline='\n').write('\n'.join(out))
main()
