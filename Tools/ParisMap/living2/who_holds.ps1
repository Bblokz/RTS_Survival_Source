# who_holds.ps1 <file>...   names the programs that hold a file open (Windows Restart Manager, only reads)
Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class RM {
 [StructLayout(LayoutKind.Sequential)] public struct UP { public int pid; public System.Runtime.InteropServices.ComTypes.FILETIME t; }
 [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] public struct PI { public UP p; [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string app; [MarshalAs(UnmanagedType.ByValTStr,SizeConst=64)] public string svc; public int type; public uint status; public uint ts; [MarshalAs(UnmanagedType.Bool)] public bool r; }
 [DllImport("rstrtmgr.dll",CharSet=CharSet.Unicode)] static extern int RmStartSession(out uint h,int f,string k);
 [DllImport("rstrtmgr.dll")] static extern int RmEndSession(uint h);
 [DllImport("rstrtmgr.dll",CharSet=CharSet.Unicode)] static extern int RmRegisterResources(uint h,uint n,string[] f,uint a,UP[] ap,uint s,string[] sv);
 [DllImport("rstrtmgr.dll")] static extern int RmGetList(uint h,out uint need,ref uint n,[In,Out] PI[] a,ref uint why);
 public static List<int> Who(string f){ uint h; var o=new List<int>(); if(RmStartSession(out h,0,Guid.NewGuid().ToString("N"))!=0) return o; try{ RmRegisterResources(h,1,new[]{f},0,null,0,null); uint need=0,n=20,w=0; var a=new PI[20]; if(RmGetList(h,out need,ref n,a,ref w)==0) for(int i=0;i<n;i++) o.Add(a[i].p.pid);} finally{RmEndSession(h);} return o; }
}
'@
foreach ($f in $args) { $ids = [RM]::Who((Resolve-Path $f).Path); if (-not $ids.Count) { "$(Split-Path $f -Leaf): nobody" }
  foreach ($i in $ids) { $p = Get-CimInstance Win32_Process -Filter "ProcessId=$i"; $c = "$($p.CommandLine)"; "$(Split-Path $f -Leaf): $i $($p.Name) since $($p.CreationDate) parent $($p.ParentProcessId) | $($c.Substring(0,[Math]::Min(900,$c.Length)))" } }
