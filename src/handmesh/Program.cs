// Exports the VR hand mesh (Kerfur Omega Kel-skin, the mesh votv_hands.lua shows as the player's hands) from the
// game's paks to glTF, with its skeleton, for the Blender add-on (src/blender-hand-poses). Materials are skipped.
// Usage: handmesh <Paks dir> <out dir>. Writes <out dir>\kerfur_hands.glb. Game data: never commit the output.
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Versions;
using CUE4Parse.UE4.Assets.Exports.SkeletalMesh;
using CUE4Parse_Conversion;
using CUE4Parse_Conversion.Meshes;

const string MeshPath = "VotV/Content/meshes/kerfurAnthro/sk/kerfurOmega_KelSkin.kerfurOmega_KelSkin";
var provider = new DefaultFileProvider(args[0], SearchOption.TopDirectoryOnly, new VersionContainer(EGame.GAME_UE4_27));
provider.Initialize();
provider.Mount();
var mesh = provider.LoadPackageObject<USkeletalMesh>(MeshPath);
var options = new ExporterOptions { MeshFormat = EMeshFormat.Gltf2, LodFormat = ELodFormat.FirstLod, ExportMaterials = false };
var tmp = Directory.CreateDirectory(Path.Combine(args[1], "_export"));
if (!new MeshExporter(mesh, options).TryWriteToDir(tmp, out _, out var saved) || !File.Exists(saved))
    throw new Exception("glTF export failed for " + MeshPath);
var dst = Path.Combine(args[1], "kerfur_hands.glb");
File.Copy(saved, dst, true);
Directory.Delete(tmp.FullName, true);
Console.WriteLine($"wrote {dst} ({mesh.ReferenceSkeleton.FinalRefBoneInfo.Length} bones)");
