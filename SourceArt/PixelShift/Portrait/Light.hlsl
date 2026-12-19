// PixelShift portrait material. UE Custom node body, additive light in linear RGB.
// The lit base still receives the actual harbour lights, shadows and reflections.
// A/B: shade and key multipliers, terminator and half width in remapped N.L.
// C: coloured edge and soft fabric sheen. D: hair, face, iris, hardware.
float3 paint = saturate(Albedo.rgb);
float3 nrm = N * rsqrt(max(dot(N,N), 1e-6));
float3 eyeDir = V * rsqrt(max(dot(V,V), 1e-6));
float facing = saturate(dot(nrm,eyeDir));
float value = dot(paint,float3(.2126,.7152,.0722));

// The key follows the existing moon (-46 degrees, yaw 38). A broad camera
// fill keeps the character legible when facing the opposite bank of lights.
float3 moonDir = float3(-.5474,-.4277,.7193);
float3 keyDir = normalize(moonDir + eyeDir*.38);
float3 halfDir = normalize(eyeDir + keyDir*.83);
float key = saturate(.5 + .5*dot(nrm,keyDir));
float sky = saturate(.53 + .47*nrm.z);
float width = max(StyleB.w,.025);
float band = smoothstep(StyleA.w-width,StyleA.w+width,key);
float lightMix = .82*band + .18*sky;

// Keep the face as one broad plane. Use the original face atlas for the
// fringe, cheeks and jaw. No projecting a moving light across the nose.
if (StyleD.y > .5)
{
    float2 faceUV = UV.xy - floor(UV.xy);
    float side = abs(faceUV.x-.505);
    float fringe = smoothstep(.155,.332,faceUV.y - .17*side);
    float jaw = 1.-smoothstep(.605,.795,faceUV.y + .13*side);
    float oval = 1.-smoothstep(.235,.450,side);
    float facePlane = fringe * jaw * (.58+.42*oval);
    lightMix = saturate(.12 + .62*facePlane + .26*lightMix);
    float2 blush = float2((side-.224)*9.3,(faceUV.y-.471)*14.);
    float rose = saturate(1.-dot(blush,blush));
    paint *= 1. + float3(.046,-.032,-.017)*rose*rose;
}

float3 fill = paint * lerp(StyleA.rgb,StyleB.rgb,lightMix);

// A narrow reflected colour inside the silhouette. Keep the very outer
// edge dark, and break the rim on downward-facing folds and line art.
float rim = smoothstep(.016,.148,facing) * (1.-smoothstep(.192,.49,facing));
float shoulder = smoothstep(.12,.68,sky);
float pigment = smoothstep(.003,.065,value);
float3 reflected = StyleC.rgb * rim * (.22+.78*shoulder)
                 * (.32+.68*(1.-key)) * pigment;

if (StyleD.x > .5)
{
    // The supplied locks lie along UV V. A strand and its mirrored twin
    // share a highlight. Keep grazing cards and degenerate tangents quiet.
    float3 along = Strand - dot(Strand,nrm)*nrm;
    float lenSq = dot(along,along);
    float sweep = abs(dot(along,halfDir))*rsqrt(max(lenSq,1e-5));
    float litLocks = smoothstep(.017,.135,value);
    float broad = 1.-smoothstep(.078,.218,sweep);
    float glint = 1.-smoothstep(.022,.087,sweep);
    float silk = 1.-smoothstep(.023,.095,abs(sweep-.306));
    float weight = smoothstep(.08,.54,lenSq) * smoothstep(.08,.48,facing)
                 * smoothstep(.29,.85,dot(nrm,halfDir));
    // Preserve the painted silver strands. Dark brown catches a cool violet
    // band, with a second, fainter warm break below it.
    float strength = (.22+.78*litLocks)*(1.-.56*smoothstep(.28,.72,value));
    float3 stripe = float3(.074,.093,.147)*broad + float3(.051,.054,.068)*glint
                  + float3(.032,.022,.026)*silk;
    fill += stripe * (weight*strength*StyleD.x);
}
else if (StyleD.z > .5)
{
    // Enhance only the amber paint and original white catchlight. The
    // pupil, lid line and eye whites should never acquire a second dot.
    float amber = smoothstep(.045,.29,paint.g-paint.b)*smoothstep(.08,.5,paint.r);
    float glint = smoothstep(.69,.98,min(paint.r,min(paint.g,paint.b)));
    fill += float3(.125,.082,.011)*amber + float3(.32,.34,.37)*glint;
}
else
{
    // Soft folds roll into the light, polished fittings have a distinct cut.
    float gloss = saturate(dot(nrm,halfDir));
    float satin = smoothstep(.65,.945,gloss) * StyleC.w;
    float nick = smoothstep(.930,.982,gloss) * StyleD.w;
    float3 sheen = float3(.64,.76,1.)*satin + float3(.94,.95,1.)*nick;
    fill += sheen * (.18+.82*pigment) * smoothstep(.05,.42,facing);
}
return max(fill + reflected,0.);
