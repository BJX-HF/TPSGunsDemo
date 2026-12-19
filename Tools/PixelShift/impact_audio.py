"""Original dry, single-event clips. All partials are synthesised from scratch."""
import numpy as np

KEYS = ("Staple","Launch","Puff","Hit","GeminiImpact","TideImpact","Core","Pop","Arc","InterceptSnap")

def extra_cues(Cue):
    return [
        Cue("GeminiImpact","双曜直击",.205,-17,.32,.40,"一记低撞接两层长短不一的金属颤音。"),
        Cue("TideImpact","潮汐首次接触",.170,-17,.31,.39,"一声拍水之后，水珠向两侧散开。"),
        Cue("InterceptSnap","拦截碎裂",.076,-22,.13,.20,"来弹碎裂的轻响。没有重击尾音。"),
    ]


def strike(name,put,air,sweep,block,chime,flurry,time,shape):
    # The phases are set independently of clip length. A short inharmonic
    # vibration identifies the material after the leading transient.
    def modes(start,length,root,partials,level,loss=4,attack=.00075):
        t=time(length)
        waves=np.zeros_like(t)
        for i,(multiple,weight) in enumerate(partials):
            phase=(2*np.pi*root*multiple)*t + .21*np.sin((41+i*17)*t)
            waves+=weight*np.sin(phase)*shape(t,attack,length*.16,loss*(1+i*.19))
        put(start,waves,level)

    metal=((1.,1.),(1.014,.47),(2.78,.53),(4.32,.38),(6.03,.26),(8.18,.15))
    shell=((1.,1.),(1.76,.54),(2.65,.32),(3.72,.21))
    glass=((1.,1.),(2.02,.31),(3.26,.20),(4.81,.091))

    if name=='Staple':
        # Clipped double reed and a much shorter high air cut.
        sweep(0,.072,467,121,.96,4.3,.33,.00085)
        modes(.0004,.039,561,shell,.46)
        air(0,.042,1020,3520,.29,.0009,4.8)
        sweep(.012,.050,1390,565,.33,3.6,.13,.0009)
        block(.035,354,.25,.052)
    elif name=='Launch':
        sweep(.0004,.175,242,72,1.02,4.7,.42,.0012)
        modes(0,.134,248,metal,.36,5.3)
        air(.001,.069,430,2620,.32,.0007,5.)
        for i,at in enumerate((.019,.047,.081,.122,.170)):
            sweep(at,.078,670-42*i,917-66*i,.32-i*.051,3.9,.08,.0018)
            air(at,.056,990,3720,.102-i*.018,.002,3.)
        modes(.061,.192,399,metal,.15,3.)
    elif name=='Puff':
        sweep(0,.185,316,64,.97,4.8,.34,.0014)
        air(0,.122,289,2570,.33,.001,4.2)
        air(.008,.279,97,1080,.34,.009,3.1)
        for j,at in enumerate((.011,.034,.068,.116,.168)):
            sweep(at,.094,344+j*73,563+j*141,.28-j*.034,3.4,.11,.001)
            air(at,.109,1050,2700,.094-j*.012,.008,3.5)
    elif name=='Hit':
        modes(0,.046,622,shell,.62,4.8)
        air(0,.031,1290,4460,.37,.00065,4.)
        sweep(.001,.086,353,94,1.08,3.35,.41,.0008)
        modes(.004,.063,233,shell,.43,3.5)
        air(.008,.055,355,2100,.19,.001,4.3)
        block(.019,938,.19,.032)
    elif name=='GeminiImpact':
        modes(0,.146,355,metal,.48,5.45)
        air(.0004,.042,830,3770,.29,.0007,4.6)
        sweep(.001,.164,266,60,1.09,3.85,.38,.00095)
        modes(.003,.122,164,shell,.49,4.1)
        modes(.012,.187,482,metal,.225,3.5)
        block(.031,1150,.18,.036)
        block(.058,694,.11,.043)
    elif name=='TideImpact':
        # A short splash followed by climbing bubbles.
        air(.0003,.082,426,3540,.45,.0009,4.)
        sweep(0,.118,262,78,1.02,3.62,.34,.0013)
        air(.002,.13,142,849,.37,.0014,3.7)
        for i,at in enumerate((.005,.016,.023,.041,.059,.084)):
            f=(468,802,329,636,910,538)[i]
            sweep(at,.061,f,f*1.79,.35-.039*i,3.8,.12,.00095)
            air(at,.059,1370,3510,.11-.014*i,.002,4.1)
    elif name=='Core':
        modes(0,.073,681,shell,.54,4.5)
        sweep(.0004,.138,407,78,1.12,3.85,.38,.00085)
        air(.0002,.052,1500,4740,.39,.0007,4.6)
        modes(.004,.114,934,glass,.40,3.85)
        modes(.029,.114,1402,glass,.29,3.6)
        block(.009,271,.53,.067)
    elif name=='Pop':
        # The body gives out; pitched fragments lift above the main contact.
        air(0,.048,612,3500,.32,.0008,4.6)
        sweep(.0007,.124,411,83,.9,4.55,.32,.001)
        modes(.008,.076,251,shell,.54,3.9)
        flurry(.013,[(0,517,.81),(.019,790,.68),(.043,935,.60),
                      (.069,1255,.46),(.112,577,.30),(.15,360,.25)],.57)
        air(.018,.172,181,1490,.22,.004,3.3)
    elif name=='Arc':
        # One electrical run, even when a single linkage feeds several targets.
        for i,at in enumerate((0.,.012,.036,.066,.112,.137)):
            amp=(.96,.46,.72,.59,.51,.31)[i]
            sweep(at,.05,2030-110*i,410+70*i,.68*amp,3.95,.11,.0008,73)
            air(at,.047,1331,4280,.35*amp,.0007,4.)
        sweep(.003,.105,860,245,.49,3.2,.24,.0009,67)
        sweep(.073,.137,331,1130,.32,3.,.14,.002,46)
    elif name=='InterceptSnap':
        modes(0,.051,1170,glass,.37,4.)
        air(.0004,.044,1850,4450,.18,.0008,4.)
        sweep(.013,.057,1300,565,.27,4.,.09,.001)
    else:
        raise KeyError(name)


if __name__=="__main__":
    import sound
    from pathlib import Path
    assert Path(sound.__file__).resolve().parent==Path(__file__).resolve().parent
    sound.SOUNDS.mkdir(parents=True,exist_ok=True)
    table={c.name:c for c in sound.EFFECTS}
    for key in KEYS:
        cue=table[key]
        data=sound.render(cue)
        sound.write(cue,data)
        sound.audit(cue,sound.read(cue,data))
