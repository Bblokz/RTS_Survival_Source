# held.ps1: names the programs that hold one of the files that install.sh writes over (a game or an editor with Ger_Velbert open); nothing = free to save. Same idea as decoy/held.ps1.
Add-Type -TypeDefinition @"
using System; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class RM {
 [StructLayout(LayoutKind.Sequential)] public struct UP { public int pid; public System.Runtime.InteropServices.ComTypes.FILETIME t; }
 [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] public struct PI { public UP p; [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string app; [MarshalAs(UnmanagedType.ByValTStr,SizeConst=64)] public string svc; public int type; public uint status; public uint sess; [MarshalAs(UnmanagedType.Bool)] public bool rs; }
 [DllImport("rstrtmgr.dll",CharSet=CharSet.Unicode)] static extern int RmStartSession(out uint h,int f,string k);
 [DllImport("rstrtmgr.dll")] static extern int RmEndSession(uint h);
 [DllImport("rstrtmgr.dll",CharSet=CharSet.Unicode)] static extern int RmRegisterResources(uint h,uint n,string[] f,uint a,IntPtr b,uint c,string[] d);
 [DllImport("rstrtmgr.dll")] static extern int RmGetList(uint h,out uint need,ref uint n,[In,Out] PI[] l,ref uint r);
 public static List<int> Who(string[] f){ uint h; RmStartSession(out h,0,Guid.NewGuid().ToString("N")); RmRegisterResources(h,(uint)f.Length,f,0,IntPtr.Zero,0,null); uint need=0,n=20,r=0; var l=new PI[20]; RmGetList(h,out need,ref n,l,ref r); RmEndSession(h); var o=new List<int>(); for(int i=0;i<n;i++)o.Add(l[i].p.pid); return o; } }
"@
$d = 'D:\UE5Projects\RTS_Survival\Content\RTS_Survival\Blueprints\Environment\Velbert\Bridges'
$f = @(Get-ChildItem $d -Recurse -Filter *.uasset | Where-Object { $_.Name -match '_Deck\.uasset$|SettsRoad|RoadMud' } | ForEach-Object { $_.FullName })
if ($f.Count) { foreach ($p in [RM]::Who($f)) { $q = Get-CimInstance Win32_Process -Filter "ProcessId=$p"; $m = [regex]::Match($q.CommandLine, 'RR_Velbert/([a-z]+)/'); "$p $($q.Name) $($m.Groups[1].Value)" } }
