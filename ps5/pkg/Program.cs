// Keisho's PS5 title folder -> an installable fake package (fPKG).
//
// The whole folder goes in (eboot.bin, sce_module, sce_sys, games.xml, lang,
// systems), unlike LibProsperoPkg's homebrew packager, which keeps only the
// module and sce_sys. The modules are already fake-signed by link-title.sh,
// so they are packed as they are. The package is license free: its mount key
// derives from the content id and the debug passcode, so no rif is needed.
//
// Usage: KeishoPkg <title folder> <output folder>

using System.Text.Json.Nodes;
using LibProsperoPkg;
using LibProsperoPkg.Content;

if (args.Length != 2)
{
    Console.Error.WriteLine("usage: KeishoPkg <title folder> <output folder>");
    return 2;
}
string source = Path.GetFullPath(args[0]);
string output = Path.GetFullPath(args[1]);
string paramPath = Path.Combine(source, "sce_sys", "param.json");
if (!File.Exists(paramPath))
{
    Console.Error.WriteLine($"no {paramPath}");
    return 1;
}
JsonNode param = JsonNode.Parse(File.ReadAllText(paramPath))!;
string contentId = (string?)param["contentId"] ?? "";
string titleId = (string?)param["titleId"] ?? "";
string title = (string?)param["localizedParameters"]?["en-US"]?["titleName"] ?? titleId;
string version = (string?)param["masterVersion"] ?? "01.00";
Directory.CreateDirectory(output);

ProsperoBuildResult result = ProsperoPackageBuilder.Build(new ProsperoBuildOptions
{
    Mode = ProsperoPackageMode.Homebrew,
    OutputFormat = ProsperoOutputFormat.DebugImage,
    SourceFolder = source,
    OutputFolder = output,
    ContentId = contentId,
    TitleId = titleId,
    Title = title,
    Version = version,
    LicenseFree = true,
    GenerateParamJsonIfMissing = false,
}, Console.WriteLine);

foreach (string warning in result.Warnings)
    Console.WriteLine($"warning: {warning}");

ProsperoLaunchReadinessReport readiness = ProsperoLaunchReadiness.InspectAppRoot(source);
Console.WriteLine($"launch ready: {readiness.IsLaunchReady}");
foreach (var issue in readiness.Issues)
    Console.WriteLine($"  issue: {issue}");
Console.WriteLine($"==> {result.OutputPath}");
return readiness.IsLaunchReady ? 0 : 1;
