using System.Runtime.InteropServices;
using System.IO;
namespace MagicCommunity;
internal static class LauncherCatalog
{
    internal static readonly StringComparer Names=StringComparer.Create(System.Globalization.CultureInfo.GetCultureInfo("zh-CN"),true);
    private static readonly string[] Starts="啊 芭 擦 搭 蛾 发 噶 哈 击 喀 垃 妈 拿 哦 啪 期 然 撒 塌 挖 昔 压 匝".Split(' ');
    internal static char Initial(string name){
        string n=name.TrimStart();
        if(n.Length==0)return '~';
        char c=char.ToUpperInvariant(n[0]);
        if(c is >= 'A' and <= 'Z')return c;
        if(c is < '\u3400' or > '\u9fff')return '~';
        for(int i=Starts.Length-1;i>=0;i--)if(Names.Compare(n[..1],Starts[i])>=0)return "ABCDEFGHJKLMNOPQRSTWXYZ"[i];
        return 'A';
    }
    private static readonly string[] BuiltIn={
        "Microsoft.Windows.","Microsoft.WindowsAlarms","Microsoft.WindowsCamera","Microsoft.WindowsCalculator","Microsoft.WindowsNotepad",
        "Microsoft.WindowsSoundRecorder","Microsoft.WindowsStore","Microsoft.WindowsFeedbackHub","Microsoft.WindowsTerminal","Microsoft.WindowsMaps",
        "Microsoft.WindowsScan","Microsoft.Windows.Photos","Microsoft.WindowsClock","Microsoft.Paint_","Microsoft.ScreenSketch","Microsoft.SecHealthUI",
        "Microsoft.Zune","Microsoft.YourPhone","Microsoft.Bing","Microsoft.Xbox","Microsoft.GamingApp","Microsoft.MicrosoftSolitaireCollection",
        "Microsoft.OutlookForWindows","Microsoft.GetHelp","Microsoft.Getstarted","Microsoft.MicrosoftOfficeHub","Microsoft.MicrosoftStickyNotes",
        "Microsoft.Todos_","Microsoft.SkyDrive.","Microsoft.PowerAutomateDesktop","Windows.","Microsoft.MSPaint","MicrosoftCorporationII.QuickAssist",
        "Clipchamp.Clipchamp","Microsoft.People_","Microsoft.Copilot_","Microsoft.MicrosoftEdge","MicrosoftTeams_","Microsoft.MixedReality."
    };
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
    private struct FileInfoIcon{
        public IntPtr icon;public int index;public uint attributes;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)]public string display;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=80)]public string type;
    }
    [DllImport("shell32.dll",CharSet=CharSet.Unicode,ExactSpelling=true)]
    private static extern IntPtr SHGetFileInfoW(string path,uint attrs,out FileInfoIcon info,uint size,uint flags);
    private static int IconIndex(string path,bool sample=false){
        return SHGetFileInfoW(path,0x80,out var info,(uint)Marshal.SizeOf<FileInfoIcon>(),0x4000u|(sample?0x10u:0u))==IntPtr.Zero?-1:info.index;
    }
    private static volatile HashSet<string> genericIcons=new();
    internal static void CheckIcons(IEnumerable<StartApplication> entries,CancellationToken cancellation){
        var generic=new HashSet<int>{IconIndex("generic.exe",true),IconIndex("generic.unknownmagic",true)};
        generic.Remove(-1);
        var hidden=new HashSet<string>();
        foreach(var item in entries){
            cancellation.ThrowIfCancellationRequested();
            var path=item.Target;
            if(string.IsNullOrWhiteSpace(path)||!Path.IsPathFullyQualified(path)||path.StartsWith(@"\\")||
                !(path.EndsWith(".exe",StringComparison.OrdinalIgnoreCase)||path.EndsWith(".lnk",StringComparison.OrdinalIgnoreCase)))continue;
            if(generic.Contains(IconIndex(path)))hidden.Add(item.Id);
        }
        genericIcons=hidden;
    }
    // Derive the package family from the full package directory, independent
    // of drive, architecture and version. Never merge unrelated namesakes.
    internal static string Family(StartApplication app){
        foreach(var path in new[]{app.ResolvedExecutable,app.Location,app.Target}){
            if(string.IsNullOrEmpty(path))continue;
            const string prefix=@"\WindowsApps\";
            int start=path.IndexOf(prefix,StringComparison.OrdinalIgnoreCase);
            if(start<0)continue;
            var parts=path[(start+prefix.Length)..].Split('\\',2)[0].Split('_');
            if(parts.Length==5&&Version.TryParse(parts[1],out _)&&parts[4].Length>0)
                return parts[0]+"_"+parts[4];
        }
        return "";
    }
    internal static StartApplication[] Unique(IEnumerable<StartApplication> source){
        var items=source.DistinctBy(a=>a.Id).ToArray();
        var packages=items.Where(a=>a.Aumid.IndexOf('!')>0&&string.IsNullOrEmpty(a.TileArguments))
            .ToLookup(a=>a.Aumid.Split('!')[0]+"\n"+a.Name.Trim(),StringComparer.OrdinalIgnoreCase);
        return items.Where(a=>{
            if(a.Aumid.Contains('!')||!string.IsNullOrEmpty(a.TileArguments))return true;
            string family=Family(a);
            return family.Length==0||packages[family+"\n"+a.Name.Trim()].Count()!=1;
        }).ToArray();
    }
    internal static bool Include(StartApplication app){
        if(!app.Available||app.Children is not null||genericIcons.Contains(app.Id))return false;
        if(System.Text.RegularExpressions.Regex.IsMatch(app.Name.Trim(),@"^(Microsoft\s+(Support and Recovery Assistant|Xbox 360 Accessories|Teams\b)|Check for updates$|单击以执行$|激活$|App Recovery$)|帮助页面|联机支持|参考文档|官网$|网站$|检查更新$|卸载$|兼容模式|^Documentation for |^Tools for ",System.Text.RegularExpressions.RegexOptions.IgnoreCase))return false;
        var id=app.Aumid??"";
        if(id.StartsWith("MSTeams_",StringComparison.OrdinalIgnoreCase)||id.StartsWith("https://",StringComparison.OrdinalIgnoreCase)||id.StartsWith("http://",StringComparison.OrdinalIgnoreCase))return false;
        if(id.Equals("MSEdge",StringComparison.OrdinalIgnoreCase)||BuiltIn.Any(x=>id.StartsWith(x,StringComparison.OrdinalIgnoreCase)))return false;
        foreach(var path in new[]{app.ResolvedExecutable,app.Target,id}){
            if(string.IsNullOrEmpty(path))continue;
            if(path.EndsWith(".url",StringComparison.OrdinalIgnoreCase)||path.EndsWith(".chm",StringComparison.OrdinalIgnoreCase)||path.EndsWith(".html",StringComparison.OrdinalIgnoreCase))return false;
            if(path.StartsWith(Environment.GetFolderPath(Environment.SpecialFolder.Windows)+@"\",StringComparison.OrdinalIgnoreCase)||
                path.StartsWith("{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}",StringComparison.OrdinalIgnoreCase)||
                path.Contains(@"\Microsoft\Edge\Application\msedge.exe",StringComparison.OrdinalIgnoreCase)||
                path.Contains(@"\Programs\Windows PowerShell\",StringComparison.OrdinalIgnoreCase)||
                path.Contains(@"\Programs\System Tools\",StringComparison.OrdinalIgnoreCase)||
                path.Contains(@"\Programs\Accessibility\",StringComparison.OrdinalIgnoreCase))return false;
        }
        if(app.Name is "此电脑" or "文件资源管理器" or "Windows 工具" or "Windows PowerShell" or "控制面板" or "Microsoft Edge" or "OneDrive")return false;
        return !System.Text.RegularExpressions.Regex.IsMatch(app.Name,@"^(卸载|Uninstall\b)|\.(pdf|txt|rtf|chm|html?)$",System.Text.RegularExpressions.RegexOptions.IgnoreCase);
    }
}
