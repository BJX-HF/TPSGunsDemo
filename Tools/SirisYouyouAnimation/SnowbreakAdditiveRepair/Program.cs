// Independent repair experiment. Never writes the input pak, original archive or Content.
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using CUE4Parse.Encryption.Aes;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Versions;
using CUE4Parse_Conversion.Animations;
using CUE4Parse_Conversion.Writers;
using CUE4Parse_Conversion.Writers.ActorX.Structs.Animations;

var argsMap = new Dictionary<string, string>();
for (int i = 0; i < args.Length; i += 2) argsMap.Add(args[i].TrimStart('-'), args[i+1]);
if (!argsMap.ContainsKey("paks") || !argsMap.ContainsKey("out") || !argsMap.ContainsKey("keys"))
    throw new ArgumentException("--paks <dir> --out <new-dir> --keys <json> [--match <regex>]");
var output = Path.GetFullPath(argsMap["out"]);
if (Directory.Exists(output)) throw new IOException("Output must be a new directory to preserve experiment provenance");
if (output.Contains(Path.DirectorySeparatorChar+"Content"+Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase) ||
    output.Contains("ExtractedAnimations", StringComparison.OrdinalIgnoreCase)) throw new IOException("Output cannot be Content or original archive");
Directory.CreateDirectory(output);
var filter = new Regex(argsMap.GetValueOrDefault("match", @"characters/girl/girl013b/anim/wp04a/[^/]+\.uasset$"), RegexOptions.IgnoreCase);
using var provider = new DefaultFileProvider(argsMap["paks"], SearchOption.AllDirectories, new VersionContainer(EGame.GAME_Snowbreak), StringComparer.OrdinalIgnoreCase);
provider.Initialize();
foreach (var entry in JsonSerializer.Deserialize<Dictionary<string,string>>(File.ReadAllText(argsMap["keys"]))!)
    provider.SubmitKey(new FGuid(entry.Key), new FAesKey(entry.Value));
provider.Mount();
var results = new List<object>();
var failures = new List<object>();
foreach (var (path, file) in provider.Files.Where(x => filter.IsMatch(x.Key)).OrderBy(x => x.Key))
{
    foreach (var original in provider.LoadPackage(file).GetExports().OfType<UAnimSequence>())
    {
        if (original.AdditiveAnimType == EAdditiveAnimationType.AAT_None) continue;
        try
        {
            if(original.CompressedCurveData?.FloatCurves is {Length:>0})
                throw new NotSupportedException("Curve-bearing additive clips require explicit curve serialization; refusing silent curve loss");
            var skeleton = original.Skeleton!.Load<USkeleton>() ?? throw new InvalidDataException("Missing source skeleton");
            var raw = DecodeWithoutAdditive(original, skeleton);
            var type = original.AdditiveAnimType;
            var baseType = original.RefPoseType;
            var baseAsset = original.RefPoseSeq?.Load<UAnimSequence>();
            string? reason = null;
            if (baseAsset == original || baseAsset?.Name == original.Name) reason = "Self-referenced base does not establish an absolute reference pose";
            else if (baseAsset != null && baseAsset.AdditiveAnimType != EAdditiveAnimationType.AAT_None) reason = "Reference sequence is itself additive; recursive base semantics are not established";
            else if (baseType is not (EAdditiveBasePoseType.ABPT_AnimScaled or EAdditiveBasePoseType.ABPT_AnimFrame or EAdditiveBasePoseType.ABPT_RefPose)) reason = "Unsupported reference type";
            var directory = Path.Combine(output, original.Name);
            Directory.CreateDirectory(directory);
            var rawPoses = Enumerable.Range(0, raw.NumFrames).Select(frame => Pose(raw, skeleton, frame, true)).ToArray();
            WriteUEAnim(Path.Combine(directory, original.Name+".raw-delta.ueanim"), original, skeleton, rawPoses, true);
            if (reason != null)
            {
                results.Add(new {name=original.Name, status="raw_delta_only", reason, source=path, additiveType=type.ToString(), baseType=baseType.ToString(), baseAsset=baseAsset?.GetPathName()});
                continue;
            }
            var baseSequence = baseAsset != null ? DecodeWithoutAdditive(baseAsset, skeleton) : null;
            var baked = new FTransform[raw.NumFrames][];
            double maxPositionRoundtrip=0, maxScaleRoundtrip=0, maxRotationRoundtrip=0;
            for (int frame = 0; frame < raw.NumFrames; frame++)
            {
                float referenceFrame = baseType switch
                {
                    EAdditiveBasePoseType.ABPT_AnimScaled => raw.NumFrames > 1 ? (float)frame/(raw.NumFrames-1)*(baseSequence!.NumFrames-1) : 0,
                    EAdditiveBasePoseType.ABPT_AnimFrame => Math.Clamp(original.RefFrameIndex, 0, baseSequence!.NumFrames-1),
                    _ => 0
                };
                var reference = baseSequence != null ? Pose(baseSequence, skeleton, referenceFrame, false) : skeleton.ReferenceSkeleton.FinalRefBonePose.Select(x => (FTransform)x.Clone()).ToArray();
                var baseMeshRotations = MeshRotations(reference, skeleton);
                var accumulatedMeshRotations = new FQuat[reference.Length];
                baked[frame] = new FTransform[reference.Length];
                for (int bone=0;bone<reference.Length;bone++)
                {
                    var delta = rawPoses[frame][bone];
                    var basis = reference[bone];
                    var rotation = Multiply(delta.Rotation, type == EAdditiveAnimationType.AAT_RotationOffsetMeshSpace ? baseMeshRotations[bone] : basis.Rotation);
                    accumulatedMeshRotations[bone] = rotation;
                    baked[frame][bone] = new FTransform(rotation, basis.Translation+delta.Translation, basis.Scale3D*(FVector.OneVector+delta.Scale3D));
                }
                if (type == EAdditiveAnimationType.AAT_RotationOffsetMeshSpace)
                    for(int bone=reference.Length-1;bone>0;bone--)
                    {
                        int parent=skeleton.ReferenceSkeleton.FinalRefBoneInfo[bone].ParentIndex;
                        if(parent>=0) baked[frame][bone].Rotation=Multiply(Inverse(accumulatedMeshRotations[parent]),accumulatedMeshRotations[bone]);
                    }
                var bakedMeshRotations=MeshRotations(baked[frame],skeleton);
                for(int bone=0;bone<reference.Length;bone++)
                {
                    var recoveredRotation = Multiply(type == EAdditiveAnimationType.AAT_RotationOffsetMeshSpace ? bakedMeshRotations[bone] : baked[frame][bone].Rotation,
                        Inverse(type == EAdditiveAnimationType.AAT_RotationOffsetMeshSpace ? baseMeshRotations[bone] : reference[bone].Rotation));
                    var expected=rawPoses[frame][bone];
                    var dot=Math.Abs(recoveredRotation.X*expected.Rotation.X+recoveredRotation.Y*expected.Rotation.Y+recoveredRotation.Z*expected.Rotation.Z+recoveredRotation.W*expected.Rotation.W);
                    maxRotationRoundtrip=Math.Max(maxRotationRoundtrip,2*Math.Acos(Math.Clamp(dot,0,1))*180/Math.PI);
                    maxPositionRoundtrip=Math.Max(maxPositionRoundtrip,(baked[frame][bone].Translation-reference[bone].Translation-expected.Translation).Size());
                    var recoveredScale=baked[frame][bone].Scale3D.RelativeTo(reference[bone].Scale3D)-FVector.OneVector;
                    maxScaleRoundtrip=Math.Max(maxScaleRoundtrip,(recoveredScale-expected.Scale3D).Size());
                }
            }
            if(baked.SelectMany(x=>x).Any(x=>!new[]{x.Translation.X,x.Translation.Y,x.Translation.Z,x.Scale3D.X,x.Scale3D.Y,x.Scale3D.Z}.All(float.IsFinite)))
                throw new InvalidDataException("Nonfinite reconstructed translation or scale");
            var minimumAbsoluteScale=baked.SelectMany(x=>x).Min(x=>Math.Min(Math.Abs(x.Scale3D.X),Math.Min(Math.Abs(x.Scale3D.Y),Math.Abs(x.Scale3D.Z))));
            if(minimumAbsoluteScale<0.00001 || maxPositionRoundtrip>0.001 || maxScaleRoundtrip>0.001 || maxRotationRoundtrip>0.15)
                throw new InvalidDataException($"Reconstruction validation failed absScale={minimumAbsoluteScale}, roundtrip={maxPositionRoundtrip}/{maxScaleRoundtrip}/{maxRotationRoundtrip}");
            WriteUEAnim(Path.Combine(directory,original.Name+".reference-reconstructed.ueanim"), original,skeleton,baked,false);
            results.Add(new {name=original.Name,status="reference_reconstructed",source=path,additiveType=type.ToString(),baseType=baseType.ToString(),baseAsset=baseAsset?.GetPathName(),frames=raw.NumFrames,duration=original.SequenceLength,minimumAbsoluteScale,maxPositionRoundtrip,maxScaleRoundtrip,maxRotationRoundtrip,
                limitations="Reference-pose reconstruction, not a replacement for runtime additive blending. Numerical inverse check is not visual validation."});
        }
        catch(Exception error) { failures.Add(new {name=original.Name,error=error.ToString()}); }
    }
}
File.WriteAllText(Path.Combine(output,"repair-report.json"),JsonSerializer.Serialize(new {cue4parseCommit="990d4d7d4e0340a75a14323436d55568f1415e00",sourcePaks=Path.GetFullPath(argsMap["paks"]),unmodifiedOriginalArchive=true,results,failures},new JsonSerializerOptions{WriteIndented=true}));
Console.WriteLine($"Additive clips={results.Count}, failures={failures.Count}; {output}");
return failures.Count==0?0:1;

static CAnimSequence DecodeWithoutAdditive(UAnimSequence original,USkeleton skeleton)
{
    // This bypass is safe only for the audited UE per-track codec. ACL chooses its
    // scale identity from additive validity and must not use this technique.
    if(original.CompressedDataStructure?.GetType().Name!="FUECompressedAnimData")
        throw new NotSupportedException("Only audited FUECompressedAnimData is supported; do not alter ACL defaults");
    var saved=original.AdditiveAnimType;
    try { original.AdditiveAnimType=EAdditiveAnimationType.AAT_None; return skeleton.ConvertAnims(original).Sequences[0]; }
    finally { original.AdditiveAnimType=saved; }
}

static FTransform[] Pose(CAnimSequence sequence,USkeleton skeleton,float frame,bool delta)
{
    var transforms=new FTransform[skeleton.BoneCount];
    for(int bone=0;bone<transforms.Length;bone++)
    {
        var rest=skeleton.ReferenceSkeleton.FinalRefBonePose[bone];
        var rotation=delta?FQuat.Identity:rest.Rotation;
        var translation=delta?FVector.ZeroVector:rest.Translation;
        var scale=delta?FVector.ZeroVector:rest.Scale3D;
        sequence.Tracks[bone].GetBoneTransform(frame,sequence.NumFrames,ref rotation,ref translation,ref scale);
        rotation=Normalize(rotation);
        transforms[bone]=new FTransform(rotation,translation,scale);
    }
    return transforms;
}

static FQuat[] MeshRotations(FTransform[] pose,USkeleton skeleton)
{
    var result=new FQuat[pose.Length];
    for(int bone=0;bone<pose.Length;bone++)
    {
        int parent=skeleton.ReferenceSkeleton.FinalRefBoneInfo[bone].ParentIndex;
        result[bone]=parent<0?Normalize(pose[bone].Rotation):Multiply(result[parent],pose[bone].Rotation);
    }
    return result;
}

static FQuat Normalize(FQuat q)
{
    double norm=Math.Sqrt((double)q.X*q.X+(double)q.Y*q.Y+(double)q.Z*q.Z+(double)q.W*q.W);
    if(!double.IsFinite(norm)||norm<1e-12)throw new InvalidDataException("Nonfinite/zero quaternion");
    return new FQuat((float)(q.X/norm),(float)(q.Y/norm),(float)(q.Z/norm),(float)(q.W/norm));
}

static FQuat Inverse(FQuat q) {q=Normalize(q);return new FQuat(-q.X,-q.Y,-q.Z,q.W);}

static FQuat Multiply(FQuat a,FQuat b) => Normalize(new FQuat(
    a.W*b.X+a.X*b.W+a.Y*b.Z-a.Z*b.Y,
    a.W*b.Y-a.X*b.Z+a.Y*b.W+a.Z*b.X,
    a.W*b.Z+a.X*b.Y-a.Y*b.X+a.Z*b.W,
    a.W*b.W-a.X*b.X-a.Y*b.Y-a.Z*b.Z));

static void FString(BinaryWriter writer,string value)
{
    var bytes=Encoding.UTF8.GetBytes(value); writer.Write(bytes.Length+1); writer.Write(bytes);writer.Write((byte)0);
}

static void WriteUEAnim(string path,UAnimSequence original,USkeleton skeleton,FTransform[][] poses,bool delta)
{
    using var stream=File.Create(path);using var writer=new BinaryWriter(stream);
    writer.Write(Encoding.ASCII.GetBytes("UEFORMAT"));FString(writer,"UEANIM");writer.Write((byte)10);
    FString(writer,Path.GetFileNameWithoutExtension(path));FString(writer,original.GetPathName());writer.Write(false);
    var metadata=new MemoryStream();using(var attr=new BinaryWriter(metadata,Encoding.UTF8,true))
    {
        attr.Write(poses.Length);attr.Write(poses.Length>1?(poses.Length-1)/original.SequenceLength:1/original.SequenceLength);
        FString(attr,delta?original.RefPoseSeq?.GetPathName()??"":"");
        attr.Write(delta?(byte)original.AdditiveAnimType:(byte)0);attr.Write(delta?(byte)original.RefPoseType:(byte)0);attr.Write(delta?original.RefFrameIndex:0);
    }
    var tracks=new MemoryStream();using(var attr=new BinaryWriter(tracks,Encoding.UTF8,true))
    {
        attr.Write(skeleton.BoneCount);
        var parentScales=skeleton.ReferenceSkeleton.GetParentScales(skeleton.ReferenceSkeleton.FinalRefBonePose);
        for(int bone=0;bone<skeleton.BoneCount;bone++)
        {
            FString(attr,skeleton.ReferenceSkeleton.FinalRefBoneInfo[bone].Name.Text);
            foreach(int channel in new[]{0,1,2})
            {
                attr.Write(poses.Length);
                for(int frame=0;frame<poses.Length;frame++)
                {
                    attr.Write(frame);var transform=poses[frame][bone];
                    if(channel==1) {attr.Write(transform.Rotation.X);attr.Write(transform.Rotation.Y);attr.Write(transform.Rotation.Z);attr.Write(transform.Rotation.W);}
                    else
                    {
                        var value=channel==0?(delta?transform.Translation:transform.Translation*parentScales[bone]):
                            (delta?transform.Scale3D:transform.Scale3D.RelativeTo(skeleton.ReferenceSkeleton.FinalRefBonePose[bone].Scale3D));
                        attr.Write(value.X);attr.Write(value.Y);attr.Write(value.Z);
                    }
                }
            }
        }
    }
    writer.Write(2);FString(writer,"METADATA");writer.Write((int)metadata.Length);writer.Write(metadata.ToArray());
    FString(writer,"TRACKS");writer.Write((int)tracks.Length);writer.Write(tracks.ToArray());
}
