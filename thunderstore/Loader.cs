// Starts sotf-complete in a game that runs with BepInEx, as it does when it was
// installed with r2modman or the Thunderstore app.
//
// The mod itself is the same hid.dll as in the other packages, under another name. It
// needs nothing from BepInEx: once it is loaded, it finds its own way into the game.
// This is C# only because BepInEx starts nothing else.
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using BepInEx;
using BepInEx.Unity.IL2CPP;

namespace SotfComplete;

[BepInPlugin("flopsy2iq.sotf-complete", "SOTF Complete", ThisAssembly.Version)]
[BepInProcess("SonsOfTheForest.exe")]
public sealed class Loader : BasePlugin
{
    public override void Load()
    {
        // The setup program puts the mod into the game folder as hid.dll, and the game
        // has loaded that one already. Two of them would do everything twice.
        string installed = Path.Combine(Paths.GameRootPath, "hid.dll");
        if (File.Exists(installed) && FileVersionInfo.GetVersionInfo(installed).ProductName == "sotf-complete")
        {
            Log.LogWarning("sotf-complete is already installed in the game folder, so this copy stays out. "
                + "To use this one, uninstall the other with sotf-complete\\sotf-complete-setup.exe.");
            return;
        }
        string folder = Path.GetDirectoryName(typeof(Loader).Assembly.Location) ?? "";
        NativeLibrary.Load(Path.Combine(folder, "sotf-complete.dll"));
        Log.LogInfo("sotf-complete is loaded. Its settings and its log are in the game folder, in sotf-complete.");
    }
}
