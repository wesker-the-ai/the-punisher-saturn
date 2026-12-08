"""Independent pixel mapping for compact 352-wide 1P/2P HUD."""
def source(x,y):
    if y<8:
        if 8<=x<72:return x+104,y+16
        if 280<=x<344:return x+32,y+16
        return x+16,y
    if 160<=x<192:return x+16,y
    if x<152:
        if 16<=y<24:
            if x>=112:return None
        if 24<=y<32 and x>=32:return 32+((x-32)*143+59)//119,y
        return x,y
    if 200<=x<344:
        if 16<=y<24 and x>=304:return None
        if 24<=y<32 and x>=224:return 232+((x-224)*143+59)//119,y
        return x+(32 if y>=200 else 8),y
    if y>=200 and 344<=x<352:return x+32,y
    return None

def compact_rows(frame):
    rows=[list(frame.scroll_line(0,y)) for y in range(224)]
    return [[(15,0,0) if source(x,y) is None else rows[source(x,y)[1]][source(x,y)[0]]
             for x in range(352)] for y in range(224)]

def verify_palettes(rows):
    mixed=[]
    for y in range(0,224,8):
        for x in range(0,352,8):
            palettes={rows[yy][xx][1]//16 for yy in range(y,y+8) for xx in range(x,x+8) if rows[yy][xx][0]!=15}
            if len(palettes)>1:mixed.append([x,y,sorted(palettes)])
    return mixed

def uncovered_unscaled_pixels(frame):
    covered={source(x,y) for y in range(224) for x in range(352)}
    lost=[]
    for y in range(224):
        for x,(pen,index,group) in enumerate(frame.scroll_line(0,y)):
            if pen==15 or (24<=y<32 and (32<=x<176 or 232<=x<376)):continue
            if (x,y) not in covered:lost.append((x,y))
    return lost
