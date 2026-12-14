"""Night Dispatch. Three original fantasy pulse props with readable rear silhouettes.
The emitter, travelling graphic and display use the same Blender scene axes.
Start via mascot_art.py.
"""
from vox import panel


def make_kit(part,b,rect,turn,disc,stamp,post):
    sides=(-1,1)
    ink,jet,iron,edge,steel='0B1022','172339','263452','435577','8598AE'
    pearl,bone,snow='D4E2E6','A7BAD1','FFF9DF'
    red,coral,claret,rose='D92440','FF483A','811834','FF7958'
    gold,sun,rust,lemon='FA9A1D','FFC638','AC431E','FFF197'
    sea,teal,aqua,foam='178EA2','00546E','34ECD9','ADFFF2'
    cyan,ice,glow='11CDFF','AEFDFF','F8FFFF'
    def p(a,b0,z,c,d,zz,y,depth,tint,g=.018):
        panel((a,b0,z),(c,d,zz),y,depth,tint,g)

    def jewel(x,y,z,c=steel,scale=1):
        b(x,y,z,1.34*scale,.41*scale,1.34*scale,ink)
        b(x,y,z,.83*scale,.5*scale,.83*scale,c)
        b(x,y,z,.56*scale,.54*scale,.2*scale,iron)

    def stripe(x,y,z,height,shift,w,c,g=.02):
        p(x,x+w,z,x+shift,x+shift+w,z+height,y,.55,c,g)

    def handle(s, trim, dark):
        # Shared graphic language at the character's palm and the open arch.
        p(-5,1,-10,-2.6,4.7,6,0,4.5,ink)
        p(-4.5,.9,-9,-2.3,4,3.7,0,5,iron)
        p(-6,1.8,-11.3,-5.4,2.15,-8.35,0,6.2,jet)
        b(-1.95,0,-8.9,7.65,6.26,.84,trim)
        p(-7,8,3.8,-8,12,7,0,7.9,jet)
        p(1.2,10.6,-5.3,1.35,11.4,-4.28,0,3.3,edge)
        p(10,11.6,-5.3,14.5,16.6,4.4,0,3.3,iron)
        p(12.4,14.3,-1.6,15,17.1,4.5,0,3.8,dark)
        # Luminous control lozenge in the palm's negative space.
        p(5.6,7.1,-1.8,7.1,9.2,4.24,0,2.45,trim,.15)
        b(6.1,0,-1.28,1.63,2.5,.75,snow,.17)
        for side in sides:
            for i in range(5):
                b(-1.4+.32*i,side*2.53,-7+i*1.66,4,.39,.74,jet)
            b(1.1,2.64*side,.66,1.4,.49,1.5,s)
        # An angled underbody tray puts the supporting hand under the prop.
        p(18,34,-1.9,14.8,40,5.7,0,7.2,jet)
        p(19,33,-2.55,18,34,-.5,0,7.6,iron)
        for i in range(5):
            p(18.55+3*i,20.16+3*i,-1.3,20.7+3*i,22.31+3*i,4.45,0,7.58,edge)
        for side in sides:
            stripe(34,side*3.85,-1,5,3,1.1,trim,.12)

    def annulus(x,y,z,r,band,depth,n,c,g=.026,offset=0):
        # Build an actual open polygonal rim rather than a painted circle.
        from math import tan,pi
        for k in range(n):
            with turn((x,y,z),rx=(k+offset)*360/n):
                b(x,y,z+r,depth,2*(r+band*.48)*tan(pi/n),band,c,g)

    def sun_coin(x=0,y=0,z=0):
        disc(x,y,z,1.6,3.91,rust,steps=3)
        disc(x,y,z,1.42,4.15,sun,g=.19,steps=3)
        for s in sides:
            disc(x+.82*s,y,z,.36,3.65,gold,g=.07,steps=3)
            disc(x+1.06*s,y,z,.16,3.12,rust,g=.06)
            # The same dark, double-width fold must survive a bright sky,
            # oblique viewing and the moving coin's tiny screen footprint.
            stamp(x+1.23*s,y,z,(
                'WWWWWWWWW',
                'HHWWWWWHH',
                'WHHWWWHHW',
                'WWHHWHHWW',
                'WWWHHHWWW',
                'WWWWHWWWW',
                'WWWWWWWWW'),
                {'W':('FFF1A7',.136),'H':('662529',.008)},.566,.304)
        for k in range(8):
            with turn((x,y,z),rx=k*45):
                b(x,y,z+3.93,1.76,.98,.36,lemon if k%2 else snow,.38)

    def tail_plate(x,z):
        rect(x,0,z,.94,8.2,6.6,iron,1.3)
        rect(x-.5,0,z,.6,7.2,5.5,ink,1.14)

    def dart():
        # Silhouette I — swept crimson fin over a negative-space teal core.
        part('Falcon')
        handle(coral,cyan,claret)
        # A small offset cheek hugs the shoulder without passing through the head.
        p(-21,-11,2.5,-20,1,14.8,0,6.6,ink)
        p(-21,-11,5.6,-21,5.4,11.3,0,7.65,iron)
        p(-21,-17,1.5,-21,-16.4,13.4,0,8.6,jet)
        rect(-21.1,0,7.8,2,9,12.7,ink,1.6)
        p(-17,-4.7,7.8,-17,4,13.5,0,8.3,red)
        p(-17,1,12,-16,-1.3,15.8,0,7.8,coral)
        p(-11,5.5,5,-8.2,6,8,0,7.95,edge)
        for s in sides:
            p(-19,-13,4.8,-19,-10.2,6.8,s*4.1,.7,pearl)
            stripe(-11.8,s*4.3,8.8,4,3.4,1.22,snow)
            stripe(-9.4,s*4.3,8.8,4,3.4,1.22,snow)
        tail_plate(-22.13,9.4)
        # Layered midsection and angular white armour.
        p(-7,18,4,-3,22,16,0,10.5,jet)
        rect(15.4,0,10.4,34,11.8,12.1,iron,2.03)
        p(5.6,18,5.8,1,22.3,17.45,0,12.35,claret)
        p(13,42,4,10,47,11.9,0,10.3,ink)
        p(14.2,43,5,12,46.8,10,0,11.4,pearl)
        p(38,60,2.6,35.6,61.3,6,0,7,jet)
        p(50.8,65.5,4,48.5,69,7,0,7.5,coral)
        # Long split nose and the ion ribbon framed in open air.
        rect(50.7,0,10.4,33.8,5.5,5.6,ink,.8)
        rect(51.8,0,10.55,36.1,4.32,2.53,cyan,.8,g=.43)
        for s in sides:
            y=s*5.95
            p(-6,9,5.2,-4,15,15.8,y,.83,jet)
            p(-4,11,6.53,-2,14,14.5,s*6.43,.54,red)
            p(-1.25,11,6.26,.8,9.5,8.75,s*6.82,.38,coral)
            jewel(-2.36,s*6.86,11.66)
            p(13,28.6,5.14,18.9,32.5,14.1,s*6.2,.89,pearl)
            p(24,44.6,5.18,28,48.45,9.54,s*6.16,.56,bone)
            p(17,29,7,19.8,31.86,11.58,s*6.72,.45,jet)
            stripe(16.95,s*7.02,7.45,3.62,2.33,6.3,cyan,.42)
            for i in range(3):
                stripe(24+2*i,s*7.02,7.45,3.62,2.33,1,edge)
            jewel(33,s*6.54,7.4)
            p(37,59,3.65,39.5,62,6.6,s*4.3,.62,claret)
            p(42,57.6,4.65,44.1,60,6.8,s*4.71,.35,red)
            b(50,s*2.9,10.37,22,.84,1.53,ice,.46)
            for x in [47,58.8]:
                rect(x,s*3.7,9.7,2.25,2,7,iron,.5,1)
                b(x,s*4.8,10.37,1.34,.53,2,sky_blue,.22)
        rect(66.1,0,10.5,7,9,8.7,edge,1.61)
        rect(69.9,0,10.5,3.2,10.7,9.9,jet,1.98)
        rect(70.47,0,10.5,.93,10.85,10,pearl,2)
        # A horizontal line of light is the only opening in the red nose.
        rect(72.48,0,10.5,3.2,11.32,8.93,ink,1.69)
        for z in (7.78,13.22):
            rect(74.1,0,z,2.33,10.68,2.47,iron,.71)
            b(75.14,0,z,.63,8.89,.82,pearl)
        for s in sides:
            b(74.92,s*5.1,10.5,2.46,1.19,3.66,red)
        b(74.27,0,10.5,.46,8.29,2.48,teal,.17)
        b(74.88,0,10.5,.92,7.21,1.53,teal,.1)

        for s in sides:
            p(63.6,74,12.1,66,77.4,15.4,s*4.85,1.64,red)
            p(69.9,77.2,15.4,72.9,76.85,16.25,s*4.85,1.42,coral)
            p(64,76.55,5.36,62,73.5,8,s*4.85,1.54,pearl)
        # Upper fin slides above the white lower frame when a return is posted.
        part('Falcon_Crest',(21,0,14))
        p(-5,38,13.5,.5,33.5,19.56,0,9.9,red)
        p(-4,38,14.26,-1,31.1,17.86,0,12.95,coral)
        p(21.4,64.4,12.8,27,58,16.15,0,8.3,red)
        p(25.7,62,15,32,55,17.56,0,7.5,coral)
        b(44.45,0,17.61,19.72,2.7,.3,claret)
        b(44.1,0,17.82,17.8,1.1,.19,rose)
        for s in sides:
            p(-3.3,12,13.24,.9,17.65,18.86,s*6.88,.62,red)
            p(13.5,24.15,13.18,18.6,28.7,18.7,s*6.84,.75,pearl)
            p(19.1,22.31,13.1,24.23,27.35,18.75,s*7.31,.3,coral)
            p(28.3,52.8,13.4,31.5,47.1,16.4,s*4.35,.65,claret)
            p(30.9,49.2,14.52,32.6,47.1,15.67,s*4.7,.35,rose,.16)
            for x in [30,33.2,36.4]: stripe(x,s*5.22,13.35,3,2.3,1.62,jet)
            p(54,63.45,12.8,56.3,61.4,15,s*4.53,.55,pearl)
        # Two raised split planes make the silhouette legible from behind.
        p(2,17,19.1,5,13,22.4,0,6.6,ink)
        p(3.5,17,19.5,6.4,13.5,22.13,0,7.3,edge)
        # Folded paper wings move with the crest. Seen from behind they
        # echo the narrow coral / ice stamp as the tag leaves the slot.
        p(4.03,14.98,20.72,5.12,11.91,24.83,0,7.75,jet)
        rect(4.18,0,22.65,1.49,9.35,5.41,ink,.93)
        stamp(3.29,0,22.7,('WW.....WW','WWW...WWW','.WWW.WWW.',
                             '...WIW...','....I....'),
            {'W':(snow,.14),'I':(cyan,.36)},.86,.41)
        for s in sides:
            p(4.82,14.53,21.48,5.04,11.68,24.79,s*3.78,.43,pearl)
            p(5.89,14.4,21.52,6.52,11.72,23.67,s*4.01,.31,coral)
        b(8.42,0,24.88,6.99,2.61,.40,claret)
        b(7.31,0,25.12,4.24,1.16,.23,cyan,.19)
        rect(23.85,0,19.61,19.32,7.3,1.38,jet,.6,2)
        for i in range(6):
            b(16.6+2.87*i,0,20.32,1.98,5.98,.31,edge)
        for i in range(6):
            part('Falcon_Bank'+str(i),(21,0,14))
            b(16.6+2.87*i,0,20.58,1.97,5.87,.46,ice,.32)
        part('Falcon_Signal',(-23.07,0,9.4))
        b(-23.07,0,9.4,.56,6.11,1.74,cyan,.37)
        b(-23.39,0,9.4,.12,4.71,.52,ice,.45)
        part('Falcon_Port',(75.57,0,10.5))
        b(75.51,0,10.5,.49,7.94,1.72,cyan,.3)
        b(75.83,0,10.5,.2,5.68,.54,ice,.43)
        b(75.82,0,11.09,.29,5.47,.39,sky_blue,.07)
        # The streak is flat in flight and reads as a forward-pointing arrow above.
        part('Tag')
        b(-4,0,0,8,7.44,1.28,cyan,.59)
        b(-4.8,0,.07,7.1,5.6,1.32,glow,.54)
        for s in sides:
            b(-8.4,s*3,0,3.58,1.36,1.04,ice,.4)
            with turn((-3.91,s*1.6,0),rz=-s*33):
                b(-3.91,s*1.6,0,4.22,1.32,1.6,sky_blue,.14)

    sky_blue='4796FD'

    def binary():
        # Silhouette II — a pair of sun-shaped luminous seals, heavy pearl crown.
        part('Gemini')
        handle(gold,sun,rust)
        p(-18,-12,3.2,-17,8,13.3,0,7.7,jet)
        p(-16.7,-8.2,7.6,-16,6.3,15.6,0,8.86,gold)
        rect(-17.65,0,9,4,10.2,13,ink,2.08)
        p(-9.6,10.5,5.2,-4,7.2,11.06,0,8.4,edge)
        for s in sides:
            stripe(-16.3,s*4.5,9,5.3,3,2.74,pearl)
            stripe(-11.87,s*4.5,9,5.3,3,1.35,rust)
        tail_plate(-19.67,11)
        rect(8,0,11,22.43,13.3,13.63,iron,2)
        p(-4.2,15,5,-1.2,18,17,0,14.84,jet)
        p(-3.1,17,7.2,.72,21.2,17.88,0,15.53,gold)
        rect(23.6,0,10.1,23,15,16.7,rust,3.47)
        p(16.44,40,.36,12.79,44.68,7.46,0,14,iron)
        p(20,41,-.34,18,45,3.57,0,12.85,ink)
        for s in sides:
            y=s*7.87
            p(-1.7,13.7,8.16,.5,11.65,15.92,y,.71,sun)
            stripe(12.22,s*8.32,8.36,7.1,2.75,1.85,snow)
            p(21,38,1.83,19.8,40,6.36,s*7.58,1.22,pearl)
            p(30.9,44.5,-.25,27.15,40.75,3.5,s*6.71,.68,edge)
            for x in (32,35,38.2):
                stripe(x,s*7.12,.06,2.93,-2,1.51,jet)
            # Negative space between the central sun and nose.
            disc(22.73,s*7.41,10.64,3.58,9.46,ink,axis=1,steps=3)
            disc(22.73,s*9.3,10.64,1.5,8.22,pearl,axis=1,steps=3)
            disc(22.73,s*10.12,10.64,1.06,6.92,iron,axis=1,steps=3)
            disc(22.73,s*10.75,10.64,.91,5.27,rust,axis=1,steps=3)
            disc(22.73,s*11.24,10.64,.43,4.27,gold,axis=1,g=.19)
            post(22.73,s*11.61,10.64,.82,1,lemon,rust,.17)
            for i in range(8):
                with turn((22.73,s*10.94,10.64),ry=i*45):
                    b(22.73,s*10.88,16.6,1.4,.56,.89,sun,.19)
            # Deep amber tiled front, segmented with navy seams.
            rect(45,s*6.37,10,27,11.93,14.3,jet,2.5)
            rect(44,s*6.37,10,20,12.36,13.32,rust,2.03)
            p(31.15,52,6.07,36.1,50.39,16.14,s*11.64,2.68,gold)
            p(34.24,51.8,6.24,39.5,48.78,14.24,s*13,.72,sun)
            for i in range(3):
                stripe(35.3+i*3.5,s*13.47,7.5,5.19,3.12,1.4,rust)
            stripe(45.67,s*13.58,7.5,5.19,3.12,1.43,pearl)
            jewel(31.72,s*11.5,9.89)
            # Two concentric open frames. Each receives exactly the same
            # golden stamp as the one that spins in the flight animation.
            disc(54.33,s*6.39,10,6.16,6.27,iron,steps=3)
            disc(56.71,s*6.39,10,3.22,6.15,ink,steps=3)
            # A vacant socket is a dark recess. The sun and paper pattern
            # exist exclusively on the coin, never on this backing.
            disc(58.26,s*6.39,10,.18,4.34,'101B31',g=.008,steps=3)
            annulus(58.34,s*6.39,10,3.50,.40,.13,12,'29425B',.012)
            annulus(57.05,s*6.39,10,6.11,1.09,2.33,12,pearl)
            annulus(59.27,s*6.39,10,5.39,1.97,3.32,12,jet)
            annulus(60.95,s*6.39,10,5.69,1.34,1.23,12,gold)
            annulus(61.13,s*6.39,10,4.68,.45,.7,12,steel)
            b(54.9,s*12.58,10,3.5,.93,3.51,gold)
        # Shoulders remain in place when each lamp goes out.
        for s in sides:
            rect(42.4,s*6.15,16.61,18,9.64,6.52,ink,1.31)
            p(32.59,51.03,17.43,35.92,48.31,22.27,s*6.15,9.4,gold)
            p(34.89,49.06,20.03,36.56,47.73,22.89,s*6.15,7.4,sun)
            p(35.39,48.54,22.21,36.5,47.52,23.21,s*6.15,4.61,iron)
            rect(33.41,s*6.15,19.01,1.63,7.2,4.26,ink,.86)
            rect(32.55,s*6.15,19.01,.20,5.53,3.13,'102038',.51)
            stripe(36.2,s*10.94,17.38,4.09,2.62,3.16,snow)
            stripe(43.12,s*10.94,17.38,4.09,2.62,2.64,rust)
        # High arch with open centre above the broad two-lane body.
        for s in sides:
            p(2,6.11,16.4,5.57,9.5,22.03,s*4.4,2.13,jet)
            p(19.6,23.65,16.2,15.38,19,22,s*4.4,2.13,jet)
            p(5.4,19.55,21.35,6.65,18,23,s*4.4,2.66,pearl)
            b(11.96,4.41*s,23.07,7.82,2.69,.2,sun)
        b(11.98,0,22.51,12.2,7.39,1.26,edge)
        b(11.74,0,23.31,10.5,3.1,.36,ink)
        b(10.8,0,23.52,7,1.8,.32,sun,.26)
        rect(28,0,18.03,7.4,12.46,3.67,gold,1.2)
        for x in (25,28,31):
            b(x,0,20.02,1.08,8.4,.4,iron)
        # The empty slot forms a new glyph while the tray is lowered.
        part('Gemini_Return',(31.6,0,7.6))
        p(29.82,51,2.11,32.14,48,5.72,0,21.64,jet)
        for s in sides:
            p(31.47,47.2,1.66,33.72,48.22,5.55,s*10.9,2.56,pearl)
            p(35,43.72,2.28,36.51,45.11,4.65,s*12.22,.64,iron)
            b(39.75,s*12.68,3.5,5.25,.46,1.04,sun,.4)
        for s,slot in [(-1,'L'),(1,'R')]:
            part('Gemini_Sun'+slot,(59.94,6.39*s,10))
            sun_coin(59.94,6.39*s,10)
            part('Gemini_Lamp'+slot,(41.8,6.15*s,21.24))
            b(41.88,s*6.15,23.44,9.09,2.57,.76,lemon,.5)
            b(32.42,s*6.15,19.02,.62,4.94,2.77,sun,.55)
            b(32.07,s*6.15,19.02,.14,2.96,1.36,lemon,.72)
            b(31.85,s*6.15,19.02,.38,3.18,2.5,lemon,.43)
            disc(-20.65,s*1.75,11,.47,1.37,sun,g=.43)
            b(-20.91,s*1.75,11,.12,1.29,1.29,lemon,.57)
        part('Coin')
        sun_coin()

    def surf():
        # Silhouette III — split shell around a rotating sea-glass halo.
        part('Tide')
        handle(teal,aqua,teal)
        rect(-14,0,9.5,9.3,10,12.1,ink,2.14)
        p(-18,9.47,10,-16.41,6.68,15.95,0,10.27,teal)
        p(-13.85,6.34,15.12,-9.43,2,17.41,0,8.93,sea)
        p(-14.44,4.41,5.24,-17,6.47,8.51,0,7.75,iron)
        tail_plate(-18.73,10.02)
        for s in sides:
            p(-17,-14,5,-15,-12,14,s*5.14,.62,bone)
            p(-10.5,8,8.04,-9.36,7,14.12,s*4.66,1.42,jet)
            for k in range(3):
                stripe(-9.45+k*3.65,5.49*s,9.47,3.39,1.52,1.74,aqua,.24)
        p(-3,26,3.52,3,31,17.96,0,11.7,jet)
        p(1.7,27,4.37,5.15,30.8,16.41,0,13.25,teal)
        p(5.9,23.7,15.89,10.1,20.68,20.8,0,9.36,iron)
        p(12.2,33,13.05,15.51,31.64,18.47,0,15.05,pearl)
        for s in sides:
            p(1.12,14,6.11,4.22,17.09,15.8,s*7.05,1.29,sea)
            p(14.51,16.31,6.44,17.92,19.72,16.93,s*7.84,.77,aqua,.33)
            stripe(17.96,s*7.95,6.44,10.49,3.41,2.25,pearl)
            p(21.6,29.47,7.11,23.5,31.14,13.71,s*7.24,1.54,edge)
            jewel(25.75,s*8.1,10.4,snow)
        b(19.03,0,19.72,9.81,6.8,2.07,teal)
        for s in sides:
            b(19.65,s*3.4,21.24,12.07,1.94,1.2,aqua,.28)
        disc(33.8,0,10.71,9,10.76,iron,steps=3)
        disc(35.7,0,10.71,2.7,11.2,ink,steps=3)
        disc(43,0,10.71,18.14,5.72,jet,steps=2)
        disc(43,0,10.71,12.76,6.22,aqua,g=.33,steps=3)
        # Four swept icebreaker fins have wide spaces between them.
        for s in sides:
            for v in sides:
                with turn((55.72,0,10.71),rx=v*(90-50*s)):
                    p(49.3,59.27,16.9,51.98,69.66,21.16,0,7.16,ink)
                    p(51.74,67.1,20.16,55.76,69.58,23.65,0,7.91,teal)
                    p(53.37,67.99,21.56,56.47,71.26,24.68,0,6.44,sea)
                    p(55.16,70.74,23.85,58.04,71.1,25.09,0,3.29,pearl)
                    p(65.8,68.29,22.13,69.37,71.24,24.67,0,8.04,aqua,.3)
                    b(61.11,0,19.96,8.43,3.02,1.44,aqua,.24)
        disc(53,0,10.71,5,9.7,jet,steps=3)
        disc(56.28,0,10.71,2.34,9.1,bone,steps=3)
        disc(57.52,0,10.71,.68,8.52,ink,steps=3)
        annulus(58.12,0,10.71,6.28,1.33,1.46,16,aqua,.45)
        annulus(60.5,0,10.71,8.28,1.56,6.67,16,teal)
        annulus(64.79,0,10.71,9.48,2.12,4.61,16,iron)
        annulus(67.38,0,10.71,9.67,1.95,1.42,16,pearl)
        annulus(69.15,0,10.71,10.17,1.83,3.24,16,jet)
        part('Tide_Port',(71.15,0,10.71))
        annulus(71.15,0,10.71,9.91,1.37,1.1,16,aqua,.39)
        for k in range(4):
            with turn((71.15,0,10.71),rx=k*90):
                b(71.62,0,20.61,1.2,2.84,1.76,foam,.47)
        part('Wavelet')
        annulus(0,0,0,9.91,1.03,.89,16,aqua,.52)
        for i in range(16):
            with turn((0,0,0),rx=i*22.5):
                b(-.36,0,9.91,1.77,1.33,1.07,foam,.76)
        # The open gaps let the player see the core move through the strobing halo.
        part('Tide_Halo',(43.24,0,10.71))
        for k in range(12):
            with turn((43.24,0,10.71),rx=30*k):
                b(43.4,0,23.81,10,7.1,3.25,jet)
                b(43.6,0,25.63,8.31,7.48,1.64,sea if k%3 else pearl)
                b(43.6,0,26.64,6.03,5.5,.87,teal if k%3 else snow)
                b(43.42,0,27.15,1.86,4.69,.45,iron)
                b(38.16,0,23.62,.75,5.68,1.35,teal,.04)
                b(48.74,0,23.62,.75,5.68,1.35,sea,.08)
                if k%2==0:
                    with turn((43.2,0,19.48),rx=-22):
                        b(43.2,0,19.48,4.7,2.15,6.14,iron)
                        b(43.2,0,19.48,5.01,.91,6.14,aqua,.16)
        for k in range(12):
            if k%2==0:
                part('Tide_Charge'+str(k//2),(43.24,0,10.71))
            with turn((43.24,0,10.71),rx=30*k):
                b(43.42,0,27.29,1.78,4.66,.42,aqua,.32)
                b(37.96,0,23.62,.77,5.64,1.31,aqua if k%3 else foam,.25)
        # The stationary tail is legible even when the front ring is spinning.
        # Back5 goes dark at twelve o'clock first. From the rear, the last
        # light is high on the right, clear of the character's hair and arm.
        centre=(-19.79,0,10.02)
        for i in range(6):
            part('Tide_Back'+str(i),centre)
            for j,side in enumerate(sides):
                with turn(centre,rx=(5-i)*60+side*12.75):
                    b(-19.74+j*.012,0,12.20,.56,1.11,.98,aqua,.36)
        # Rear saddle rolls away as the line recharges.
        part('Tide_Fin',(28,0,10))
        for s in sides:
            p(13.7,29,2.31,17.91,33.27,7.82,s*7.13,3.58,teal)
            p(16.75,28.52,3.27,19.91,32.12,7.01,s*9.13,1.55,sea)
            stripe(20.24,s*10,3.53,3.28,2.72,5.39,foam,.22)
            p(21.52,30.1,12.33,24.26,33.2,18.9,s*8.42,3.27,teal)
            p(23.77,29.12,13.65,26.53,32.63,18.47,s*10.08,.79,sea)
            stripe(24.18,s*10.56,14.1,3.8,2.48,3.73,foam,.22)
            # Two offset wave lips sit outside the moving saddle. The
            # brighter rear-facing cuts stay clear of the charge indicator.
            p(23.0,30.71,16.51,25.91,32.84,20.76,s*10.51,3.27,jet)
            p(23.30,31.68,17.87,26.15,32.52,21.20,s*11.38,2.24,sea)
            p(24.88,30.81,19.68,26.19,30.22,21.46,s*11.82,1.54,foam,.13)
            b(23.37,s*10.89,18.05,1.66,2.88,2.27,foam,.16)
            b(25.11,s*9.11,20.45,2.11,2.88,2.37,pearl)
            b(24.57,s*9.11,21.44,1.87,2.94,1.03,foam,.18)
        b(28,0,19.07,7.9,18.64,2.1,teal)
        b(28,0,20.35,4.59,14.81,.81,sea)

    dart()
    binary()
    surf()
