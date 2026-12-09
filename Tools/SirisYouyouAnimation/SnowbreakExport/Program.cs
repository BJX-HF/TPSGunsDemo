using System.Text.RegularExpressions;
using CUE4Parse;
using CUE4Parse.Encryption.Aes;
using CUE4Parse.FileProvider;
using CUE4Parse.MappingsProvider.Usmap;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Assets.Exports.Engine;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Objects.Engine;
using CUE4Parse.UE4.Versions;
using CUE4Parse_Conversion;
using CUE4Parse_Conversion.Options;
using Newtonsoft.Json;
using Serilog;

if (args.Length == 0 || args.Contains("--help"))
{
    Console.WriteLine("""
    SnowbreakExport --paks <directory> --out <directory> [--match <regex>]
      [--mode inventory|metadata|raw|export] [--format ActorX|UEFormat]
      [--keys <json-file>] [--mappings <usmap-file>]
    Always selects GAME_Snowbreak (UE4.26 custom serialization/encryption).
    Optional AES: SNOWBREAK_AES environment variable or keys JSON {"GUID":"0xKEY"}.
    inventory reads archive indices only; export requires an explicit --match.
    Export also saves properties JSON. ActorX exports skeletal animation as PSA.
    Cooked packages, animation blueprints and physics are not converted to editable UE assets.
    Exit codes: 0 success, 1 failed package/export, 2 missing/unmounted input, 3 invalid arguments.
    """);
    return 0;
}

try
{
    var options = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
    for (var i = 0; i < args.Length; i += 2)
    {
        if (i + 1 >= args.Length || !args[i].StartsWith("--")) throw new ArgumentException("Expected --name value pairs.");
        options.Add(args[i][2..], args[i + 1]);
    }
    var input = options.GetValueOrDefault("paks") ?? throw new ArgumentException("--paks is required.");
    var output = Path.GetFullPath(options.GetValueOrDefault("out") ?? throw new ArgumentException("--out is required."));
    var mode = options.GetValueOrDefault("mode", "inventory").ToLowerInvariant();
    if (mode is not ("inventory" or "metadata" or "raw" or "export")) throw new ArgumentException("Invalid --mode.");
    if (mode != "inventory" && !options.ContainsKey("match")) throw new ArgumentException("Parsing/export requires explicit --match.");
    var match = new Regex(options.GetValueOrDefault("match", "."), RegexOptions.IgnoreCase, TimeSpan.FromSeconds(5));
    var format = Enum.Parse<EMeshFormat>(options.GetValueOrDefault("format", "ActorX"), true);
    if (format is not (EMeshFormat.ActorX or EMeshFormat.UEFormat)) throw new ArgumentException("Use ActorX or UEFormat.");
    if (!Directory.Exists(input)) { Console.Error.WriteLine("Input directory does not exist."); return 2; }
    Directory.CreateDirectory(output);
    var runDirectory = Path.Combine(output, "runs", DateTime.UtcNow.ToString("yyyyMMddTHHmmssfffZ"));
    Directory.CreateDirectory(runDirectory);
    Log.Logger = new LoggerConfiguration().MinimumLevel.Information().WriteTo.Console().CreateLogger();
    CUE4ParseLog.UseLogger(Log.Logger);
    using var provider = new DefaultFileProvider(input, SearchOption.AllDirectories,
        new VersionContainer(EGame.GAME_Snowbreak), StringComparer.OrdinalIgnoreCase);
    if (options.TryGetValue("mappings", out var mappings)) provider.MappingsContainer = new FileUsmapTypeMappingsProvider(mappings);
    provider.Initialize();
    if (Environment.GetEnvironmentVariable("SNOWBREAK_AES") is { Length: > 0 } aes)
        provider.SubmitKey(new FGuid(), new FAesKey(aes));
    if (options.TryGetValue("keys", out var keysFile))
    {
        var keys = JsonConvert.DeserializeObject<Dictionary<string, string>>(File.ReadAllText(keysFile)) ?? [];
        foreach (var (guid, key) in keys) provider.SubmitKey(new FGuid(guid), new FAesKey(key));
    }
    provider.Mount();
    var selected = provider.Files.Where(x => match.IsMatch(x.Key)).OrderBy(x => x.Key).ToArray();
    var manifest = new
    {
        utc = DateTime.UtcNow, game = "GAME_Snowbreak", cue4parseCommit = "990d4d7d4e0340a75a14323436d55568f1415e00",
        input = Path.GetFullPath(input), mode, format = format.ToString(), filter = match.ToString(),
        mounted = provider.MountedVfs.Select(x => x.Name).ToArray(),
        unmounted = provider.UnloadedVfs.Select(x => x.Name).ToArray(),
        requiredKeyGuids = provider.RequiredKeys.Select(x => x.ToString()).ToArray(),
        indexedFiles = provider.Files.Count, selectedFiles = selected.Select(x => x.Key).ToArray()
    };
    var inventoryJson = JsonConvert.SerializeObject(manifest, Formatting.Indented);
    File.WriteAllText(Path.Combine(output, "inventory.json"), inventoryJson);
    File.WriteAllText(Path.Combine(runDirectory, "inventory.json"), inventoryJson);
    Console.WriteLine($"Mounted {provider.MountedVfs.Count}; unmounted {provider.UnloadedVfs.Count}; indexed {provider.Files.Count}; selected {selected.Length}.");
    if (provider.Files.Count == 0 || selected.Length == 0) return 2;
    if (mode == "inventory") return 0;
    var failures = new List<object>();
    var successes = new List<object>();
    var packages = selected.Where(x => mode == "raw" || x.Key.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase)).ToArray();
    if (packages.Length == 0) { Console.Error.WriteLine("No .uasset packages selected for parsing."); return 2; }
    foreach (var (path, file) in packages)
    {
        try
        {
            if (mode == "raw")
            {
                foreach (var (rawPath, data) in provider.SavePackage(path))
                {
                    var destination = SafeOutput(rawPath);
                    Directory.CreateDirectory(Path.GetDirectoryName(destination)!);
                    File.WriteAllBytes(destination, data);
                }
                successes.Add(new { path, raw = true });
                continue;
            }
            var exports = provider.LoadPackage(file).GetExports().ToArray();
            var jsonPath = SafeOutput(path + ".json");
            Directory.CreateDirectory(Path.GetDirectoryName(jsonPath)!);
            File.WriteAllText(jsonPath, JsonConvert.SerializeObject(exports, Formatting.Indented));
            foreach (var skeleton in exports.OfType<USkeleton>())
                File.WriteAllText(SafeOutput(path + ".bones.json"), JsonConvert.SerializeObject(skeleton.ReferenceSkeleton, Formatting.Indented));
            if (mode == "metadata") { successes.Add(new { path, types = exports.Select(x => x.ExportType).ToArray() }); continue; }
            var session = new ExportSession { MaxDegreeOfParallelism = 1 };
            foreach (var export in exports)
            {
                if (export is UAnimationAsset or USkinnedAsset or USkeleton) session.Add(export);
                if (export is UAnimationAsset animation && animation.Skeleton is not null &&
                    animation.Skeleton.TryLoad<USkeleton>(out var referencedSkeleton))
                {
                    session.Add(referencedSkeleton);
                    File.WriteAllText(SafeOutput(path + "." + animation.Name + ".skeleton.json"),
                        JsonConvert.SerializeObject(referencedSkeleton, Formatting.Indented));
                }
            }
            var results = await session.RunAsync(output, new ExportOptions(meshFormat: format, exportMaterials: false));
            foreach (var result in results)
            {
                if (result.Success) successes.Add(new { path = result.ObjectPath, files = result.DiskFilePaths });
                else failures.Add(new { path = result.ObjectPath, error = result.Error?.ToString() });
            }
            if (results.Count == 0) successes.Add(new { path, metadataOnly = true, types = exports.Select(x => x.ExportType).ToArray() });
        }
        catch (Exception ex) { failures.Add(new { path, error = ex.ToString() }); Console.Error.WriteLine($"FAILED {path}: {ex.Message}"); }
    }
    var resultsJson = JsonConvert.SerializeObject(new { successes, failures }, Formatting.Indented);
    File.WriteAllText(Path.Combine(output, "results.json"), resultsJson);
    File.WriteAllText(Path.Combine(runDirectory, "results.json"), resultsJson);
    Console.WriteLine($"Completed {successes.Count}; failed {failures.Count}.");
    return failures.Count == 0 ? 0 : 1;

    string SafeOutput(string relative)
    {
        var destination = Path.GetFullPath(Path.Combine(output, relative.TrimStart('/', '\\')));
        if (!destination.StartsWith(output + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Asset output escaped the output directory.");
        return destination;
    }
}
catch (Exception ex) { Console.Error.WriteLine(ex); return 3; }
