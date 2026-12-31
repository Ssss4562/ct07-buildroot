"""Generate a small, dependency-free RGBA sprite and glyph atlas for fbdev."""
import argparse
import io
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

END = b"/* CT07 artwork complete */\n"


def current(target):
    try:
        with target.open("rb") as f:
            stat = os.fstat(f.fileno())
            if stat.st_size < len(END) or stat.st_mtime_ns < Path(__file__).stat().st_mtime_ns:
                return False
            f.seek(-len(END), os.SEEK_END)
            return f.read() == END
    except FileNotFoundError:
        return False


defs=''
for name,colors in dict(blue='ccfaff 53c7fe 1475d9 042781',gold='ffffa8 ffd633 ed8d00 995000',metal='ffffff f3fcff b4c9d9 597193',green='daff92 9fea36 43bb03 148631',red='fff0a0 ff7536 e3370e 9d1425',glass='ffffff 91e8ff 4089e8 2245aa',dark='6c95cc 3e5b91 1a3466 0c1030').items():
    defs+=f'<linearGradient id="{name}" x1="0" y1="0" x2="0.85" y2="1">'+''.join(f'<stop offset="{i/3}" stop-color="#{v}"/>' for i,v in enumerate(colors.split()))+'</linearGradient>'
def path(d,f,s='#fff',w=1):
    if f.isalpha() and f!='none': f='url(#'+f+')'
    return f'<path d="{d}" fill="{f}" stroke="{s}" stroke-width="{w}" stroke-linejoin="round"/>'
def circle(x,y,r,f,s='#fff'):
    return f'<circle cx="{x}" cy="{y}" r="{r}" fill="url(#{f})" stroke="{s}"/>'
def tilted(p,deg=-9):return f'<g transform="rotate({deg} 32 32)">{p}</g>'
def rect(x,y,w,h,r,f):return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="url(#{f})" stroke="#f6feff"/>'
# Draw each pose from its component parts. The light source and shadow stay fixed.
def move(s,x,y):
    return f'<g transform="translate({x} {y})">{s}</g>'
def wrench(t):
    shape='M8 6L20 18L27 11L19 3Q40 3 35 24L59 48Q62 55 54 59Q49 62 45 57L23 32Q1 35 8 6Z'
    tool=(path(shape,'metal','#456aa7',2)+path(shape,'metal')+
          path('M24 24L54 54','none','#fff',2)+circle(52,52,3,'dark'))
    return tilted(tool,23*t) if t else tool

def pose(i,t):
    if i==0:  # The letter rises behind the envelope pocket.
        y=34-32*t
        flap=f'M6 13L32 {y}L57 17Z'
        return (path('M6 13L57 17V54L6 46Z','gold')+path(flap,'gold')+
                move(rect(11,17,41,26,2,'metal')+path('M16 22H45M16 26H39','none','#5583b7'),0,-10*t)+
                path('M6 13L32 34L57 17V54L6 46Z','gold')+
                path('M7 45L32 31L56 53','gold','#ad6802')+
                (path(flap,'gold') if y>=15 else ''))
    if i==1:
        return (path('M17 7L50 10Q54 11 54 15V54L48 58L14 54Q10 53 10 49V12Z','metal')+path('M15 11L47 14V58L14 54Q10 54 10 49V16Q10 12 15 11','blue')+path('M16 12V54','none','#95f3ff')+
                tilted(path('M23 43Q16 29 32 22L37 27L33 30L30 28Q24 31 25 37L28 38L27 43Z','metal'),-22*t)+
                move(path('M49 20L54 19V28L49 29Z','red'),5*t,0)+
                move(path('M49 32L54 31V40L49 41Z','green'),3*t,0))
    if i==2:
        return (move(path('M14 37L39 12L38 4L59 24L52 24L52 39L41 40L42 28L25 46Z','blue'),2*t,-3*t)+
                move(path('M42 35L23 57L4 36H13V24L25 25V35Z','green'),-2*t,4*t))
    if i==3:return wrench(t)
    if i==4:
        return (path('M5 8L44 12V51L5 46Z','dark')+path('M12 12L37 14V47L12 44Z','glass')+''.join(path(f'M{x} {y}h3v4h-3Z','#e7faff','none') for x in [7,39] for y in range(14,44,7))+
                f'<g transform="rotate({11*t} 39 48)">'+path('M45 3V45C34 39 22 48 27 56C32 64 50 58 50 50V22Q62 24 56 36Q66 28 56 16Z','red','#fff',1.2)+'</g>')
    if i==5:
        top=path('M5 12L57 8V18L5 22Z','dark')+''.join(path(f'M{x} {12-(x-5)/13}l6 -.5l-6 10l-6 .5Z','#fff','none') for x in (14,26,38,50))
        return tilted(rect(6,19,51,36,5,'metal')+circle(18,39,7,'gold')+circle(43,39,7,'red')+
                      path('M28 34V46L37 40Z','blue')+f'<g transform="rotate({-10*t} 6 22)">{top}</g>',5)
    if i==6:
        r=15*t
        return tilted(rect(9,11,45,46,3,'metal')+rect(9,11,45,13,2,'red')+''.join(rect(i,6,3,11,1,'dark') for i in range(15,51,7))+'<text x="13" y="49" font-family="DejaVu Sans" font-size="25" font-weight="bold" fill="#1151a4">30</text>'+path(f'M54 {57-r}L{54-r} 57H54Z','#4d658a','none')+path(f'M54 {57-r}L{54-r} 57V{57-r}Z','metal','none'),8)
    if i==7:
        return ''.join(move(path(f'M{x} {y}l6 -4l18 2v19l-5 5l-19 -2Z',f)+path(f'M{x} {y}l19 2v20l-19 -2Z',f),
                            (-3 if x<30 else 3)*t,(-3 if y<30 else 3)*t)
                       for x,y,f in [(6,11,'blue'),(33,14,'glass'),(6,36,'glass'),(33,39,'blue')])
    if i==8:
        land=path('M9 22L15 14L30 8L34 16L26 21L26 26L21 28L26 33L37 37L36 42L26 54L24 42L19 35L19 30Z M39 12L50 18L56 26L49 32L47 46L42 48L38 38L33 31L40 25L47 26L42 21Z','green','#cbffb6')
        return (circle(32,32,26,'blue')+'<clipPath id="globe"><circle cx="32" cy="32" r="25.5"/></clipPath>'+
                '<g clip-path="url(#globe)">'+move(land,-16*t,0)+move(land,53-16*t,0)+'</g>'+
                '<ellipse cx="26" cy="18" rx="15" ry="7" fill="white" opacity=".34" transform="rotate(-22 26 18)"/>')
    if i==9:
        return tilted(rect(6,19,52,34,5,'blue')+rect(12,14,16,6,2,'metal')+rect(10,23,11,6,1,'metal')+circle(39,37,17,'metal')+circle(39,37,13,'dark')+circle(39,37,9-5*t,'glass')+circle(39,37,6-4*t,'dark')+circle(36,33,3,'metal')+f'<path fill="white" opacity="{t**4}" d="M15 11L17 23L27 26L17 28L15 39L13 28L4 26L13 23Z"/>',8)
    if i==10:
        return tilted(rect(5,17,54,34,3,'metal')+move(path('M15 24L45 35L15 44Z','green'),8*t,0),6)
    if i==11:
        return tilted(path('M5 18H27L33 24H59V54H5Z','gold')+rect(8,21,30,22,2,'blue')+
                      move(rect(18,19,25,23,1,'green'),0,-12*t)+
                      path(f'M{5-3*t} {29+9*t}H{59+3*t}L55 55H9Z','gold'),9)
    if i==12:
        return tilted(rect(7,22,50,31,5,'dark')+path('M13 21L52 4','none','#f8faff',2)+circle(21,38,11,'metal')+circle(21,38,8-2*t,'dark')+rect(35,28,17,7,1,'gold')+circle(44,43,5,'metal')+path(f'M{37+12*t} 29v5','none','#974608',2),-6)
    if i==13:
        return tilted(rect(15,9,36,47,3,'red')+rect(20,7,32,45,2,'metal')+
                      rect(19,5,32-18*t,45,2,'red')+path('M24 7V48','none','#b51027',2),23)
    if i==14:return tilted(rect(11,10,42,45,3,'dark')+rect(16,14,32,17,1,'glass')+''.join(rect(i,j,7,5,1,'metal') for i in [17,28,39] for j in [35,44]),-6)
    if i==15:
        return tilted(path('M9 10Q19 2 28 10L25 22H19Q19 37 40 44L43 37L56 40Q61 56 48 58Q5 51 9 10Z','green'),-15+16*t)
icons=[pose(i,0) for i in range(16)]
icons.extend([
 tilted(circle(32,34,23,'metal')+circle(32,34,19,'glass')+path('M32 20V35L43 39','none','#0f2654',4)+path('M8 16Q12 1 25 6L23 10L10 22ZM39 6Q53 1 57 16L53 22L39 10Z','gold')+path('M17 51L12 58M47 51L52 58','none','#f8faff',4),-7),
 tilted(rect(10,9,44,47,5,'metal')+rect(14,14,36,26,2,'glass')+path('M21 45H43V51H21Z','green'),-6),
 tilted(path('M8 21H18L33 8V56L18 43H8Z','blue')+path('M40 19Q54 31 40 45 M47 11Q69 32 47 53','none','#d2f6ff',5),-7),
 tilted(rect(12,6,40,52,4,'gold')+''.join(path(f'M18 {y}h27','none','#865016',2) for y in range(18,50,8)),-6),
 tilted(path('M7 48L20 37H44L57 48V54H7Z','dark')+rect(22,4,20,36,9,'metal')+path('M16 21V27Q16 45 32 45Q48 45 48 27V21','none','#00cfff',4)+circle(32,15,5,'red'),-5),
])
def sprite(s,w,h):
    from PIL import Image
    svg=f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 64 64"><defs>{defs}</defs><ellipse cx="33" cy="58" rx="24" ry="3" fill="#102663" opacity=".22"/>{s}</svg>'
    return Image.open(io.BytesIO(subprocess.check_output(['rsvg-convert'],input=svg.encode()))).convert('RGBA').tobytes()
# Each frame is a list of changed RGBA spans relative to the resting pose.
# This also permits random access when a slow redraw skips a frame.
def icon_spans(base,frame):
    data=bytearray()
    start=0
    while start<4096:
        if base[4*start:4*start+4]==frame[4*start:4*start+4]:
            start+=1
            continue
        end=start+1
        while end<4096 and end-start<255 and base[4*end:4*end+4]!=frame[4*end:4*end+4]:
            end+=1
        data.extend([start&255,start>>8,end-start])
        data.extend(frame[start*4:end*4])
        start=end
    return data+b'\0\0\0'

def generate(out):
    from PIL import Image, ImageFont

    def array(name,b):
        print('static const unsigned char '+name+'[] = {',file=out)
        for i in range(0,len(b),40): print(','.join(map(str,b[i:i+40]))+',',file=out)
        print('};',file=out)
    # Fonts use a shared baseline. UTF-8 is decoded by the renderer.
    letters=''.join(chr(c) for c in range(32,127))+''.join(chr(c) for c in range(1040,1104))+'Ёё…×÷−←→°↑↓·ЄєІіЇїҐґ’—«»'
    fontdir = Path(os.environ.get("FONTS", "/usr/share/fonts/TTF"))
    if "FONTS" not in os.environ and not (fontdir / "DejaVuSansCondensed.ttf").is_file():
        fontdir = Path("/usr/share/fonts/truetype/dejavu")
    bits=bytearray()
    print('static const struct glyph { int start,w,h,y,advance; } atlas[][%d] = {'%len(letters),file=out)
    for variant,(size,bold) in enumerate([(14,0),(17,0),(18,1),(21,1),(29,1),(13,0),(16,0),(17,0),(19,1),(27,0)]):
        f=ImageFont.truetype(str(fontdir/('DejaVuSansCondensed'+('-Bold' if bold else '')+'.ttf')),size)
        print('{',file=out)
        fallback = f
        if variant<5 and Path(os.environ.get('NOKIA_FONT','private/nokia.ttf')).is_file():
            f=ImageFont.truetype(os.environ.get('NOKIA_FONT','private/nokia.ttf'),size)
        for ch in letters:
            face = fallback if ch in "ЄєІіЇїҐґ’—«»" else f
            mask,(x,y)=face.getmask2(ch,mode='L',anchor='ls')
            print('{%d,%d,%d,%d,%d},'%(len(bits),*mask.size,y,round(face.getlength(ch))),file=out)
            bits.extend(bytes(min(255,round(v*1.52)) for v in bytes(mask)) if variant<5 and bold else bytes(mask))
        print('},',file=out)
    print('};',file=out)
    array('glyphs',bits)
    for n in [28,54,64]: array('icons%d'%n,b''.join(sprite(s,n,n) for s in icons))

    poses=bytearray()
    print('static const unsigned icon_pose[16][10]={',file=out)
    for i in range(16):
        base=sprite(icons[i],64,64)
        offsets=[]
        for j in range(1,11):
            offsets.append(len(poses))
            poses+=icon_spans(base,sprite(pose(i,j/10),64,64))
        print('{'+','.join(map(str,offsets))+'},',file=out)
    print('};',file=out)
    print('static const unsigned char icon_spans[] =',file=out)
    for i in range(0,len(poses),64):
        print('"'+''.join('\\%03o'%x for x in poses[i:i+64])+'"',file=out)
    print(';',file=out)

    # Status artwork uses optical sizes. Rasterize the curves only at build time.
    def status(name, size, shapes):
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{size*8}" height="{size*8}" '
               f'viewBox="0 0 {size} {size}"><defs>{defs}</defs>{shapes}</svg>')
        png = subprocess.check_output(['rsvg-convert'], input=svg.encode())
        image = Image.open(io.BytesIO(png)).convert('RGBA')
        array(name, image.resize((size, size), Image.Resampling.LANCZOS).tobytes())

    status('status_bolt', 13, '''
        <path d="M9.4 1.6 2.4 7.35H6.3L3.7 11.4 10.6 5.65H6.7Z"
              fill="#fffef0" stroke="#103354" stroke-width="1.5" stroke-linejoin="round"/>
        <path d="M9.4 1.6 2.4 7.35H6.3L3.7 11.4 10.6 5.65H6.7Z"
              fill="#fffbd2" stroke="#fffbd2" stroke-width=".55" stroke-linejoin="round"/>''')
    status('status_alarm', 17, '''
        <path d="M4.6 13.6 3.3 16M12.4 13.6 13.7 16" stroke="#fff" stroke-width="1.7" stroke-linecap="round"/>
        <path d="M1 6.3A3.5 3.5 0 0 1 6.3 1.8ZM16 6.3A3.5 3.5 0 0 0 10.7 1.8Z" fill="#ffed96"/>
        <circle cx="8.5" cy="9.2" r="6.3" fill="url(#metal)" stroke="#fff" stroke-width=".55"/>
        <path d="M8.5 5.2V9.4L11.3 11" fill="none" stroke="#102748" stroke-width="1.65" stroke-linecap="round"/>''')
    status('status_timer', 17, '''
        <path d="M3.7 2C3.7 7 7.3 6.9 7.3 8.5S3.7 10 3.7 15H13.3C13.3 10 9.7 10 9.7 8.5S13.3 7 13.3 2Z"
              fill="#133962" stroke="#ecfbff" stroke-width="1.35"/>
        <path d="M6 4H11L8.5 7ZM5.2 14L8.5 10 11.8 14Z" fill="#ffe67d"/>
        <path d="M3 1.6H14M3 15.4H14" stroke="#fff" stroke-width="1.9" stroke-linecap="round"/>''')
    status('status_bt', 17, '''
        <rect x="2" y=".5" width="13" height="16" rx="6" fill="#0062ca" stroke="#bceaff" stroke-width=".8"/>
        <path d="M5 5.2 12 11.6 8.1 14.6V2.4L12 5.4 5 11.8" fill="none" stroke="#fff"
              stroke-width="1.45" stroke-linecap="round" stroke-linejoin="round"/>''')
    status('status_mark', 17, '''
        <circle cx="8.5" cy="8.5" r="7.5" fill="#08774b" stroke="#fff" stroke-width="1.4"/>
        <path d="M4.6 8.8 7.3 11.5 12.5 5.8" fill="none" stroke="#fff"
              stroke-width="2.1" stroke-linecap="round" stroke-linejoin="round"/>''')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--if-needed", action="store_true")
    args = parser.parse_args()
    target = Path(os.environ.get("CT07_ART", "work/art.h"))
    if args.if_needed and current(target):
        return
    if not shutil.which("rsvg-convert"):
        raise SystemExit("Missing rsvg-convert. Install librsvg (Arch) or librsvg2-bin (Debian/Ubuntu).")
    target.parent.mkdir(parents=True, exist_ok=True)
    # Keep both files on one filesystem. A failed render or close leaves the old atlas intact.
    tmp = tempfile.NamedTemporaryFile(mode="w", encoding="ascii", dir=target.parent,
                                      prefix=f".{target.name}.", delete=False)
    try:
        with tmp:
            generate(tmp)
            tmp.write(END.decode("ascii"))
        os.replace(tmp.name, target)
    finally:
        Path(tmp.name).unlink(missing_ok=True)


if __name__ == "__main__":
    main()
