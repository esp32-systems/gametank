# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      run.py
#       Purpose :   Check the memory, blitter, picture, both processors, pads, and what cartridges save
#       Date :      26th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 run.py              It needs nothing else : its programs are here, and assembled by assembler.py.
#       python3 run.py <directory>  Then run every cartridge there too, and see that each draws something.
#
# *******************************************************************************************
# *******************************************************************************************

import glob,os,re,socket,struct,subprocess,sys,tempfile,time
from assembler import Assemble,Cartridge

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = os.path.join(HERE,"../../../build/gametank")
sys.path.insert(0,os.path.join(HERE,"../../scripts"))
CLOCK = 3579545
FRAME = 227 * 262
wrong = 0

def Check(name,ok,why = ""):
    global wrong
    wrong += not ok
    print("{0:<56} {1} {2}".format(name,"ok" if ok else "WRONG","" if ok else why))

def Run(work,cartridge,frames,*options,name = "t.gtr"):
    dump,shot,sound = [ os.path.join(work,n) for n in ("dump","shot","sound") ]
    if cartridge is not None: open(os.path.join(work,name),"wb").write(cartridge)
    subprocess.run([PROGRAM,"-storage",work,"-headless","-speed","0","-frames",str(frames),"-start","/" + name,"-dump",dump,"-screenshot",shot,"-samples",sound,*options],
                   check = True,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    data = open(shot,"rb").read()
    return open(dump,"rb").read(),data[data.index(b"255\n") + 4:],open(sound,"rb").read()

def Hertz(sound,skip = 0.5):
    left = struct.unpack("<{0}h".format(len(sound) // 2),sound)[::2][int(skip * 48000):]
    middle = (max(left) + min(left)) / 2
    ups = [ i for i in range(1,len(left)) if left[i - 1] < middle <= left[i] ]
    return 48000 * (len(ups) - 1) / (ups[-1] - ups[0]) if len(ups) > 1 else 0

def Palette():
    text = open(os.path.join(HERE,"../../components/gametank/src/gametank_palette.c")).read()
    return [ bytes(int(v,16) for v in c) for c in re.findall(r"\{ 0x(..),0x(..),0x(..) \}",text) ]

def Pixel(picture,x,y,scale = 5):
    left,top = (1280 - 128 * scale) // 2,(720 - (128 if scale == 5 else 100) * scale) // 2
    return picture[((top + y * scale + scale // 2) * 1280 + left + x * scale + scale // 2) * 3:][:3]

# *******************************************************************************************
#
#                                   Memory, and the cartridge
#
# *******************************************************************************************

def Memory(work):
    code = "\n".join("lda #${0:x} : sta $2005 : lda #{1} : sta $1234".format(b << 6,b + 10) for b in range(4))
    code += "\n" + "\n".join("lda #${0:x} : sta $2005 : lda $1234 : stz $2005 : sta $1000+{1}".format(b << 6,b) for b in range(4))
    code += "\n stz $2005"
    for i,(flags,banks) in enumerate(((0x20,0),(0x20,8),(0,0),(0,1),(0,7))):                 # Two pages of picture, three of sprites
        code += "\n lda #{0} : sta $2007 : lda #{1} : sta $2005 : lda #{2} : sta $4567 : sta $7fff".format(flags,banks,i + 50)
    for i,(flags,banks) in enumerate(((0x20,0),(0x20,8),(0,0),(0,1),(0,7))):
        code += "\n lda #{0} : sta $2007 : lda #{1} : sta $2005 : lda $4567 : ldx $7fff : stz $2005 : sta $1010+{2} : stx $1018+{2}".format(flags,banks,i)
    code += "\n lda #$c0 : sta $2715 : stz $2005 : lda $1234 : sta $1005"                    # The registers are there many times
    dump = Run(work,Cartridge(code),3)[0]
    Check("Four banks of RAM",dump[0x1000:0x1004] == bytes([ 10,11,12,13 ]),dump[0x1000:0x1004].hex())
    Check("The framebuffer's pages, and the sprites'",dump[0x1010:0x1015] == dump[0x1018:0x101D] == bytes(range(50,55)),dump[0x1010:0x1020].hex())
    Check("The registers again, higher up",dump[0x1005] == 10,hex(dump[0x1005]))

def Sizes(work):
    for size,copies in ((0x2000,(0x8000,0xA000,0xC000)),(0x4000,(0x8000,)),(0x8000,())):
        code = "lda mark : sta $1000\n" + "\n".join("lda mark-{0} : sta $1001+{1}".format(0xE000 - a if size == 0x2000 else 0x4000,i) for i,a in enumerate(copies))
        dump = Run(work,Cartridge(code + "\n bra stop\nmark: .byte $5a\n",size),3)[0]
        Check("A cartridge of {0}K".format(size // 1024),dump[0x1000:0x1001 + len(copies)] == b"\x5A" * (1 + len(copies)),dump[0x1000:0x1005].hex())
    with open(os.path.join(work,"bad.gtr"),"wb") as f: f.write(bytes(1000))
    r = subprocess.run([PROGRAM,"-storage",work,"-headless","-speed","0","-frames","2","-start","/bad.gtr"],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    Check("One of any other size isn't used",r.returncode == 1,str(r.returncode))

# *******************************************************************************************
#
#                                          The blitter
#
# *******************************************************************************************

BLIT = "\n".join("lda {0}+{1},x : sta $4000+{1}".format("params",i) for i in (0,1,2,3,4,5,7)) + "\n lda #1 : sta $4006"

def Shape(x,y): return ((x * 7) ^ (y * 13) ^ (y >> 3)) & 0xFF if (x + y) % 5 else 0           # Some of it can be seen through

#
#       What the blitter should draw, one pixel at a time.
#
def Model(blits):
    frame = bytearray(128 * 128)
    for flags,banks,vx,vy,gx,gy,w,h,colour in blits:
        for j in range(h & 127):
            for i in range(w & 127):
                x,y = (vx + i) & 255,(vy + j) & 255
                if (x > 127 and banks & 16) or (y > 127 and banks & 32): continue
                sx,sy = gx + i,gy + j
                if not flags & 16: sx,sy = (gx & 0xF0) | (sx & 15),(gy & 0xF0) | (sy & 15)
                sx,sy = (sx ^ (255 if w & 128 else 0)) & 255,(sy ^ (255 if h & 128 else 0)) & 255
                c = colour if flags & 8 else Shape(sx,sy)
                if c or flags & 128: frame[(y & 127) * 128 + (x & 127)] = c
    return frame

#
#       A program that fills a page of sprites with Shape(), then does the blits, waiting for each. The sprites are in a flash cartridge.
#
def BlitterProgram(blits):
    code = ""
    for quarter in range(4):                                                                # The CPU sees the quarter that was last used
        code += "lda #$91 : sta $2007 : stz $4000 : stz $4001 : lda #{0} : sta $4002 : lda #{1} : sta $4003 : lda #1 : sta $4004 : sta $4005 : sta $4006\n nop : nop\n".format((quarter & 1) * 128,(quarter >> 1) * 128)
        code += "stz $2007 : lda #{0} : jsr setbank : jsr copy\n".format(quarter)
    code += "lda #$20 : sta $2007 : jsr clear\n"                                            # Nothing in the picture
    code += "ldx #0\nnext: lda params+7,x : ora #1 : sta $2007 : lda params+8,x : sta $2005\n" + BLIT.replace("params+7","params+6")
    code += "\n ldy #70\nwait: phx : ldx #0\nwait2: dex : bne wait2 : plx : dey : bne wait\n"
    code += "txa : clc : adc #9 : tax : cpx #{0} : beq shown : jmp next\nshown: lda #$20 : sta $2007 : lda #1 : sta $1000 : bra stop\n".format(9 * len(blits))
    code += """
setbank: ldy #7 : ldx #7 : stx $2803 : tax
bit: txa : asl : tax : lda #0 : bcc zero : lda #2
zero: sta $2801 : ora #1 : sta $2801 : dey : bpl bit : lda #4 : sta $2801 : rts
copy: stz $10 : stz $12 : lda #$80 : sta $11 : lda #$40 : sta $13 : ldy #0
more: lda ($10),y : sta ($12),y : iny : bne more : inc $11 : inc $13 : bpl more : rts
clear: stz $12 : lda #$40 : sta $13 : ldy #0 : tya
again: sta ($12),y : iny : bne again : inc $13 : bpl again : rts
params:"""
    for flags,banks,vx,vy,gx,gy,w,h,colour in blits: code += "\n .byte " + ",".join(str(v) for v in (vx,vy,gx,gy,w,h,colour ^ 255,flags,banks))
    data = bytearray(Cartridge(code,0x200000))
    for y in range(256):
        for x in range(256): data[((y >> 7) * 2 + (x >> 7)) * 0x4000 + (y & 127) * 128 + (x & 127)] = Shape(x,y)
    return bytes(data)

def Blitter(work):
    tests = (
        ("A sprite, that can be seen through",[ (0x10,0,5,7,20,30,50,40,0) ]),
        ("and that can't",[ (0x90,0,5,7,20,30,50,40,0) ]),
        ("From another quarter",[ (0x90,0,1,2,140,150,101,99,0) ]),
        ("Across all four",[ (0x10,0,0,0,100,90,127,127,0) ]),
        ("Turned across",[ (0x10,0,9,9,255 - 60,20,0x80 | 33,21,0) ]),
        ("down",[ (0x90,0,9,9,60,255 - 70,33,0x80 | 45,0) ]),
        ("and both, across quarters",[ (0x90,0,3,3,255 - 170,255 - 160,0x80 | 90,0x80 | 80,0) ]),
        ("Repeated every 16",[ (0x80,0,10,12,0x35,0x4B,60,50,0) ]),
        ("A colour",[ (0x08,0,30,40,0,0,17,19,0x5C) ]),
        ("Colour 0 can be drawn",[ (0x18,0,0,0,0,0,127,127,3),(0x98,0,30,40,0,0,17,19,0) ]),
        ("or not",[ (0x18,0,0,0,0,0,127,127,3),(0x18,0,30,40,0,0,17,19,0) ]),
        ("Off the right, and on again at the left",[ (0x90,0,100,110,0,0,60,40,0) ]),
        ("Cut off at the right",[ (0x90,0x10,100,110,0,0,60,40,0) ]),
        ("at the bottom",[ (0x90,0x20,100,110,0,0,60,40,0) ]),
        ("and at the left and top",[ (0x90,0x30,250,240,3,4,60,40,0) ]))
    for name,blits in tests:
        dump = Run(work,BlitterProgram(blits),45)[0]
        want = Model(blits)
        bad = [ i for i in range(0x4000) if dump[0x4000 + i] != want[i] ]
        Check("Blitter : " + name,dump[0x1000] == 1 and not bad,"{0} pixels, the first at {1},{2}".format(len(bad),bad[0] & 127,bad[0] >> 7) if bad else "it didn't finish")

def BlitterTime(work):
    start = "lda #$59 : sta $2007 : stz $4000 : stz $4001 : lda #{0} : sta $4004 : lda #{1} : sta $4005 : lda #1\n"
    count = "sta $4006\nloop: inx : bne loop : iny : bra loop\n irq: stz $4006 : stx $1000 : sty $1001 : lda #1 : sta $1002\nhere: bra here"
    for w,h in ((100,50),(127,127),(1,40)):
        dump = Run(work,Cartridge(start.format(w,h) + "ldx #0 : ldy #0 : cli\n" + count,irq = "irq"),4)[0]
        cycles = dump[0x1001] * (256 * 5 + 4) + dump[0x1000] * 5                            # INX, BNE taken : 5. INY, BRA : 5, and one less at the end
        Check("It interrupts after {0} cycles".format(w * h),dump[0x1002] == 1 and abs(cycles - w * h) <= 12,"{0}".format(cycles))
    code = "lda #$09 : sta $2007 : stz $4000 : stz $4001 : lda #100 : sta $4004 : lda #1 : sta $4005 : lda #$aa : sta $4007 : lda #1 : sta $4006\n"
    dump = Run(work,Cartridge(code + "nop : " * 20 + "lda #$20 : sta $2007 : nop : lda $4020 : sta $1000 : ldx $4060 : stx $1001\n"),4)[0]
    Check("It stops drawing when it is turned off",dump[0x1000] == 0x55 and dump[0x1001] == 0,dump[0x1000:0x1002].hex())
    code = "lda #$49 : sta $2007 : lda #1 : sta $4004 : sta $4005 : sta $4006 : nop : nop : cli : nop : lda #$09 : sta $2007 : nop : lda #$49 : sta $2007 : nop : bra stop\nirq: inc $1000 : ldx #$09 : stx $2007 : rti"
    dump = Run(work,Cartridge(code,irq = "irq"),4)[0]
    Check("Its interrupt waits until it is wanted",dump[0x1000] == 2,str(dump[0x1000]))

# *******************************************************************************************
#
#                               The frame, the picture, and the VIA
#
# *******************************************************************************************

def Frames(work):
    code = "lda #4 : sta $2007\nloop: inx : bne loop : iny : bne loop : inc $10 : bra loop\nnmi: inc $1000 : lda $1000 : cmp #5 : bne no : ldx #0 : ldy #0 : stz $10\nno: cmp #15 : bne out : stx $1001 : sty $1002 : lda $10 : sta $1003\nout: rti"
    dump = Run(work,Cartridge(code,nmi = "nmi"),30)[0]
    cycles = dump[0x1001] * 5 + dump[0x1002] * 1284 + dump[0x1003] * (256 * 1284 + 7)
    Check("There is an NMI every {0} cycles".format(FRAME),dump[0x1000] in (30,31) and abs(cycles + 10 * 35 - 10 * FRAME) < 400,"{0}, {1}".format(cycles / 10,dump[0x1000]))
    code = "stz $280b : lda #$c0 : sta $280e : lda #$40 : sta $280b : lda #$1e : sta $2804 : lda #$4e : sta $2805 : cli : bra stop\nirq: inc $1000 : bne ok : inc $1001\nok: lda $2804 : rti"
    dump = Run(work,Cartridge(code,irq = "irq"),101)[0]
    n = dump[0x1000] + dump[0x1001] * 256
    Check("The VIA's timer interrupts it",abs(n - 102 * FRAME / 20000) <= 2,str(n))

def Picture(work):
    colours = Palette()
    code = "lda #$20 : sta $2007 : stz $10 : lda #$40 : sta $11 : ldy #0 : ldx #0\nmore: txa : sta ($10),y : inx : iny : bne more : inc $11 : ldx $11 : txa : asl : asl : asl : tax : lda $11 : bpl more : bra stop"
    dump,picture,_ = Run(work,Cartridge(code),10)
    for scale,first,last in ((5,0,128),(7,14,114)):
        if scale == 7: picture = Run(work,None,10,"-television")[1]
        bad = sum(Pixel(picture,x,y - first,scale) != colours[dump[0x4000 + y * 128 + x]] for y in range(first,last) for x in range(128))
        sides = sum(picture[((720 - (last - first) * scale) // 2 + (y - first) * scale) * 1280 * 3 + x * 3:][:3] != colours[dump[0x407F + y * 128]] for y in range(first,last)
                    for x in ((1280 - 128 * scale) // 2 - 1,(1280 + 128 * scale) // 2,(1280 + 128 * scale) // 2 + 100))
        Check("The picture, {0} x {0}, and its sides".format(scale),bad == sides == 0,"{0} pixels, {1} sides".format(bad,sides))
    code = "lda #$20 : sta $2007 : lda #9 : sta $4000 : lda #8 : sta $2005 : lda #10 : sta $4000 : lda #$22 : sta $2007"
    Check("The second page can be shown",Pixel(Run(work,Cartridge(code),10)[1],0,0) == colours[10])

# *******************************************************************************************
#
#                                      The sound processor
#
# *******************************************************************************************

def Sound(sound,main = "",then = ""):                                                       # Send it a program, and start it
    data = bytearray(4096)
    data[0x200:0x200 + len(sound[0])] = sound[0]
    data[0xFFA:0x1000] = struct.pack("<3H",sound[1],0x200,sound[2])
    code = "stz $2006 : lda #<sound : sta $10 : lda #>sound : sta $11 : stz $12 : lda #$30 : sta $13 : ldy #0 : ldx #16\n"
    code += "send: lda ($10),y : sta ($12),y : iny : bne send : inc $11 : inc $13 : dex : bne send\n"
    code += "sta $2000\n" + main + "\n" + then + "\n jmp stop\nsound:"
    return Cartridge(code + "\n".join(" .byte " + ",".join(str(b) for b in data[i:i + 32]) for i in range(0,4096,32)))

def SoundProcessor(work):
    square = Assemble("cli\nloop: wai : bra loop\nirq: dec $20 : bne out : lda #14 : sta $20 : lda $21 : eor #$ff : sta $21 : sta $8000\nout: rti",0x200)
    at = 0x200 + square.index(b"\xC6\x20")
    for rate,period in ((0xFF,256),(0xA8,81),(0xC7,144)):
        sound = Run(work,Sound((square,at,at),"lda #{0} : sta $2006".format(rate)),200)[2]
        want = CLOCK / period / 28
        Check("Sound : a tone, at a rate of {0:02X}".format(rate),abs(Hertz(sound) - want) < want * 0.003,"{0:.1f}Hz, not {1:.1f}".format(Hertz(sound),want))
    level = max(abs(v) for v in struct.unpack("<{0}h".format(len(sound) // 2),sound)[48000:])
    Check("which is loud, and not too loud",15000 < level < 32000,str(level))
    #
    #       It counts, 12 of its cycles each time, for 100000 of the main one's.
    #
    counts = Assemble("stz $20 : stz $21 : stz $22\nloop: inc $20 : bne loop : inc $21 : bne loop : inc $22 : bra loop\nnmi: lda $20 : sta $30 : lda $21 : sta $31 : lda $22 : sta $32 : lda #1 : sta $33\nhere: bra here",0x200)
    at = 0x200 + counts.index(b"\xA5\x20")
    wait = "ldy #78\nw: ldx #0\nw2: dex : bne w2 : dey : bne w : sta $2001 : ldx #50\nw3: dex : bne w3\n ldx #3\nget: lda $3030,x : sta $1000,x : dex : bpl get"
    dump = Run(work,Sound((counts,at,at),"lda #$ff : sta $2006",wait),10)[0]
    n = dump[0x1000] + dump[0x1001] * 256 + dump[0x1002] * 65536
    cycles = 8 * n + 7 * (n >> 8)
    want = (78 * (256 * 5 + 6) - 256) * 4                                                   # (It starts a tick later)
    Check("Sound : it runs four times as fast",dump[0x1003] == 1 and abs(cycles - want) < 400,"{0}, not {1}".format(cycles,want))
    masked = Assemble("sei : lda #7 : sta $20 : wai : inc $20 : cli : ldx #20\nw: dex : bne w : sta $21 : sei\nhere: bra here\nirq: inc $22 : rti",0x200)
    at = 0x200 + masked.index(b"\xE6\x22")
    dump = Run(work,Sound((masked,at,at),"lda #$ff : sta $2006","ldy #20\nw: ldx #0\nw2: dex : bne w2 : dey : bne w : lda $3020 : sta $1000 : lda $3021 : sta $1001 : lda $3022 : sta $1002"),6)[0]
    Check("Sound : WAI ends, but a masked interrupt is lost",dump[0x1000:0x1003] == bytes([ 8,7,0 ]),dump[0x1000:0x1003].hex())
    dump = Run(work,Sound((counts,at,at),"lda #$7f : sta $2006",wait),10)[0]
    Check("Sound : it can be turned off",dump[0x1003] == 0 and dump[0x1000] == 0)

# *******************************************************************************************
#
#                                         What is saved
#
# *******************************************************************************************

UNLOCK = "lda #$aa : sta $8aaa : lda #$55 : sta $8555\n"
BANK = """
setbank: ldy #7 : ldx #7 : stx $2803 : tax
bit: txa : asl : tax : lda #0 : bcc zero : lda #2
zero: sta $2801 : ora #1 : sta $2801 : dey : bpl bit : lda #4 : sta $2801 : rts
"""

def Flash(work):
    code = "lda #5 : jsr setbank : lda $8000 : sta $1000 : lda #126 : jsr setbank : lda $8000 : sta $1001 : lda $bfff : sta $1002\n"
    code += UNLOCK + "lda #$a0 : sta $8aaa : lda #$0f : sta $8123 : lda $8123 : sta $1003\n"          # A byte
    code += "lda #$33 : sta $8124 : lda $8124 : sta $1004\n"                                          # Not one, as it is locked
    code += UNLOCK + "lda #$20 : sta $8aaa : lda #$a0 : sta $8000 : lda #$66 : sta $8125 : lda #$a0 : sta $8000 : lda #$3c : sta $8123 : lda #$90 : sta $8000 : stz $8000\n"
    code += "lda $8125 : sta $1005 : lda $8123 : sta $1006\n"                                         # Bypass. 0F and 3C are 0C
    inRAM = Assemble(UNLOCK + "lda #$90 : sta $8aaa : lda $8000 : sta $1007 : lda $8002 : sta $1008 : lda #$f0 : sta $8000 : lda $8123 : sta $1009 : rts",0x200)
    code += "ldx #0\ncopy: lda inram,x : sta $0200,x : inx : bne copy : jsr $0200\n"                    # None of it can be read while it says that.
    code += "lda #0 : jsr setbank\n" + UNLOCK + "lda #$80 : sta $8aaa\n" + UNLOCK + "lda #$30 : sta $8000 : lda $8000 : sta $100a : lda #3 : jsr setbank : lda $8000 : sta $100b : lda #4 : jsr setbank : lda $8000 : sta $100c\n"
    data = bytearray(Cartridge(code + "jmp stop\ninram: .byte " + ",".join(str(b) for b in inRAM) + "\n" + BANK,0x200000))
    for bank in range(127): data[bank * 0x4000] = bank
    data[126 * 0x4000 + 0x3FFF] = 99
    dump = Run(work,bytes(data),10)[0]
    got = dump[0x1000:0x100D]
    Check("Flash : its banks",got[:3] == bytes([ 5,126,99 ]),got.hex())
    Check("Flash : writing it",got[3:7] == bytes([ 0x0F,0xFF,0x66,0x0C ]),got.hex())
    Check("Flash : what it says it is",got[7:10] == bytes([ 0x01,0xD2,0x0C ]),got.hex())
    Check("Flash : erasing 64K, and no more",got[10:] == bytes([ 0xFF,0xFF,4 ]),got.hex())
    saved = os.path.join(work,"t.flash")
    size = os.path.getsize(saved) if os.path.exists(saved) else 0
    Check("Flash : what changed is saved",size == 12 + 17 * 4100,str(size))
    Check("Flash : and the cartridge's file isn't changed",open(os.path.join(work,"t.gtr"),"rb").read() == bytes(data))
    code = "lda #126 : jsr setbank : lda $8125 : sta $1000 : lda $8126 : sta $1001 : lda $8125 : cmp #$66 : beq done\n"
    code += UNLOCK + "lda #$a0 : sta $8aaa : lda #$66 : sta $8125\ndone: jmp stop\n" + BANK
    again = bytearray(Cartridge(code,0x200000))
    Run(work,bytes(again),10,name = "u.gtr")
    dump = Run(work,None,10,name = "u.gtr")[0]
    Check("Flash : it is there the next time",dump[0x1000:0x1002] == b"\x66\xFF",dump[0x1000:0x1002].hex())
    again[0x1000] ^= 1
    dump = Run(work,bytes(again),10,name = "u.gtr")[0]
    Check("Flash : but not for another version of it",dump[0x1000] == 0xFF,dump[0x1000:0x1002].hex())

def Battery(work):
    code = "lda #0 : jsr setbank : lda $8001 : sta $1000 : lda #$40 : jsr setbank : lda $8001 : sta $1001\n"
    code += "lda #$22 : sta $8001 : lda #0 : jsr setbank : lda #$11 : sta $8001 : lda $8001 : sta $1002 : lda #$83 : jsr setbank : lda $8001 : sta $1003 : bra stop\n"
    data = bytearray(Cartridge(code + BANK,0x200000))
    data[3 * 0x4000 + 1] = 77
    data[0x1FFFF0:0x1FFFF4] = b"SAVE"
    dump = Run(work,bytes(data),10)[0]
    Check("Battery : its RAM, and its flash",dump[0x1000:0x1004] == bytes([ 0,0,0x11,77 ]),dump[0x1000:0x1004].hex())
    saved = open(os.path.join(work,"t.sav"),"rb").read()
    Check("Battery : it is saved",len(saved) == 0x8000 and saved[1] == 0x11 and saved[0x4001] == 0x22)
    dump = Run(work,None,10)[0]
    Check("Battery : and is there the next time",dump[0x1000:0x1002] == bytes([ 0x11,0x22 ]),dump[0x1000:0x1004].hex())

# *******************************************************************************************
#
#                                       Pads, and control.py
#
# *******************************************************************************************

def Pads(work):
    code = "loop: lda $2008 : ldx $2008 : sta $1000 : stx $1001 : lda $2009 : ldx $2009 : sta $1002 : stx $1003 : lda $2008 : lda $2009 : lda $2008 : sta $1004 : lda $2009 : bra loop"
    for name,press,want in (("nothing","-",(0x7C,0xFF)),("left","l",(0x7C,0xFD)),("right","r",(0x7C,0xFE)),("up","u",(0x74,0xF7)),("down","d",(0x78,0xFB)),
                            ("A","a",(0x6C,0xFF)),("B","b",(0x7C,0xEF)),("C","c",(0x7C,0xDF)),("start","s",(0x5C,0xFF)),("several","ruas",(0x44,0xF6))):
        dump = Run(work,Cartridge(code),20,"-press","5:{0}/- 12:{0}/{0}".format(press))[0]
        Check("Pads : " + name,tuple(dump[0x1000:0x1002]) == tuple(dump[0x1002:0x1004]) == want and dump[0x1004] == want[0],dump[0x1000:0x1005].hex())
    dump = Run(work,Cartridge(code),20,"-press","5:a/b 10:a")[0]
    Check("Pads : they are let go",tuple(dump[0x1000:0x1004]) == (0x6C,0xFF,0x7C,0xFF),dump[0x1000:0x1004].hex())

def Control(work):
    import control
    open(os.path.join(work,"t.gtr"),"wb").write(Cartridge("loop: lda $2008 : ldx $2008 : sta $1000 : stx $1001 : bra loop"))
    with socket.socket() as s: s.bind(("127.0.0.1",0));port = str(s.getsockname()[1])
    p = subprocess.Popen([PROGRAM,"-storage",work,"-headless","-control",port],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    try:
        time.sleep(1.0)
        link = control.Link("tcp:127.0.0.1:" + port)
        link.Command("CART","/t.gtr".encode().hex())
        link.Command("RESUME")
        for keys,want in (("52",(0x74,0xF7)),("1D",(0x6C,0xFF)),("28",(0x5C,0xFF)),("4F",(0x7C,0xFE)),("",(0x7C,0xFF))):   # Up, Z, return, right, none
            link.Command("KEYS","0",*([ keys ] if keys else []));time.sleep(0.15)
            seen = tuple(control.ReadMemory(link,0x1000,2))
            Check("Key {0}, through control.py".format(keys or "none"),seen == want,str(seen))
        answer = link.Command("CART").split(" ")
        Check("The cartridge that is in",bytes.fromhex(answer[-1]) == b"/t.gtr",str(answer))
    finally: p.terminate();p.wait()

def Games(where):
    for name in sorted(glob.glob(os.path.join(where,"*.gtr"))):
        with tempfile.TemporaryDirectory() as work:
            shot = os.path.join(work,"shot")
            r = subprocess.run([PROGRAM,"-storage",work,"-headless","-speed","0","-frames","400","-load",name,"-screenshot",shot],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
            data = open(shot,"rb").read()[15:] if r.returncode == 0 else b""
            colours = len({ data[i:i + 3] for i in range(0,len(data),3 * 5) })
            Check(os.path.basename(name),r.returncode == 0 and colours > 2,"{0} colours".format(colours))

if __name__ == "__main__":
    os.environ.update(SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
    for part in (Memory,Sizes,Blitter,BlitterTime,Frames,Picture,SoundProcessor,Flash,Battery,Pads,Control):
        with tempfile.TemporaryDirectory() as work: part(work)
    if len(sys.argv) > 1: Games(sys.argv[1])
    print("{0} wrong".format(wrong))
    sys.exit(wrong != 0)
