"""Original, non-verbal pixel voices for the VR prologue. No recordings.
sound.py integration: import story_audio; EFFECTS += story_audio.extra_cues(Cue)
before CUES is built; return story_audio.samples(cue) first in sound(cue) when
cue.name in story_audio.KEYS. The command-line path renders these five only.
"""
from pathlib import Path
import argparse
import sys
import numpy as np

RATE=44100
TAU=2*np.pi
KEYS=("StoryConnect","StorySiris","StoryAnka","StoryNext","StoryEnd")


def extra_cues(Cue):
    return [
        Cue("StoryConnect","连接头显",.425,-21,.23,.31,"低处一声轻扣，三枚亮音向上依次点亮。"),
        Cue("StorySiris","瑟瑞斯开口",.265,-22,.24,.30,"两颗圆润的短音，低起、略带疑问地收尾。每句一次。"),
        Cue("StoryAnka","安卡希雅开口",.294,-22,.22,.28,"三颗明亮的短音错开，末尾轻轻跳起。每句一次。"),
        Cue("StoryNext","推进对话",.072,-25,.13,.19,"两下很近的轻触，给下一句留空间。"),
        Cue("StoryEnd","对话结束",.385,-21,.21,.28,"连接时的三个音回落到稳定的主音。"),
    ]


def samples(cue):
    out=np.zeros(cue.frames,dtype=float)
    rng=np.random.default_rng(734+KEYS.index(cue.name)*97)
    def layer(at,span,attack,release,decay,signal,gain):
        pos=round(RATE*at)
        length=min(round(RATE*span),len(out)-pos)
        t=np.arange(length)/RATE
        x=np.clip(t/attack,0,1); y=np.clip((t[-1]-t)/release,0,1)
        env=(.5-.5*np.cos(np.pi*x))*(.5-.5*np.cos(np.pi*y))*np.exp(-decay*t/span)
        out[pos:pos+length]+=signal(t)*env*gain

    def reed(at,span,low,high,level,formants,wobble=0.):
        # Soft pulse with rounded formants. These short, wordless chirps do
        # not encode speech and need no language-dependent timing.
        def osc(t):
            u=t/span
            f=low+(high-low)*(u*(2-u))+wobble*np.sin(TAU*u)
            phase=np.cumsum(f)*TAU/RATE
            result=np.zeros_like(t)
            for n in range(1,12):
                w=.24/n
                for centre,band,amp in formants:
                    w+=amp*np.exp(-.5*((f*n-centre)/band)**2)/np.sqrt(n)
                result+=w*np.sin(n*phase+.17*n)
            return result
        layer(at,span,.007,.019,.48,osc,level)

    def bell(at,span,freq,gain,decay=3):
        def tone(t):
            p=TAU*freq*t
            return np.sin(p)+.18*np.sin(2*p+.07)*np.exp(-7*t)+.105*np.sin(3.01*p)*np.exp(-19*t)
        layer(at,span,.0035,.025,decay,tone,gain)

    def tap(at,freq,level):
        def tap_wave(t):
            p=TAU*(freq*t+freq*.0019*(1-np.exp(-t/.004)))
            return np.sin(p)+.39*np.sin(1.77*p)+.18*np.sin(2.8*p)
        layer(at,.046,.0009,.008,4.7,tap_wave,level)
        def chip(t):
            n=rng.normal(size=len(t)+7)
            return np.convolve(n,np.array([.07,.22,.28,.15,-.15,-.28,-.22,-.07]),mode='valid')
        layer(at,.023,.001,.006,4,chip,level*.24)

    name=cue.name
    if name=="StoryConnect":
        tap(0,265,.5)
        bell(.003,.232,164.814,.37,3.9)
        bell(.011,.189,493.883,.62,3.5)
        bell(.058,.186,659.255,.44)
        bell(.116,.303,987.767,.27,4.7)
        bell(.124,.300,1318.51,.15,4.1)
        bell(.19,.212,493.883,.14,3.1)
    elif name=="StorySiris":
        reed(.004,.107,289,236,.66,[(550,185,.94),(1130,243,.62),(2300,310,.22)],10)
        reed(.120,.140,256,318,.56,[(412,144,.83),(1798,251,.5),(2300,279,.17)],-6)
        bell(.132,.124,622.254,.063,3.4)
    elif name=="StoryAnka":
        reed(.003,.087,351,428,.56,[(744,182,.92),(1550,236,.64),(2700,306,.24)],8)
        reed(.097,.070,410,333,.44,[(545,178,.87),(1150,221,.54),(2111,302,.26)],-6)
        reed(.171,.119,362,483,.515,[(513,167,.9),(2130,272,.54),(2790,298,.20)],12)
        bell(.186,.097,1174.66,.056)
    elif name=="StoryNext":
        tap(.001,540,.54)
        bell(.014,.055,988,.21,3.1)
    elif name=="StoryEnd":
        tap(.001,363,.28)
        bell(.001,.176,987.767,.4)
        bell(.055,.17,739.989,.35)
        bell(.109,.275,659.255,.58,2.7)
        bell(.112,.271,329.628,.40,3.)
        bell(.135,.232,493.883,.18,3.3)
    else:
        raise KeyError(name)
    return out


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--out',type=Path)
    parser.add_argument('--check',action='store_true')
    opts=parser.parse_args()
    here=Path(__file__).resolve().parent
    synth=next(parent/'Tools/PixelShift' for parent in here.parents if (parent/'Tools/PixelShift/sound.py').exists())
    sys.path.insert(0,str(synth))
    import sound
    assert sound.SR==RATE
    sound.SOUNDS=opts.out.resolve() if opts.out else (sound.SOUNDS if synth==here else here/'Sound')
    if not opts.check: sound.SOUNDS.mkdir(exist_ok=True,parents=True)
    sound.sound=samples
    for cue in extra_cues(sound.Cue):
        data=sound.render(cue)
        if not opts.check: sound.write(cue,data)
        sound.audit(cue,sound.read(cue,data))
