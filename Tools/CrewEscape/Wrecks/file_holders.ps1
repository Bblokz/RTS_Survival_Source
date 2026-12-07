# Usage: powershell -File file_holders.ps1 <path>  -> prints "none" or "pid:app, ..." (Windows Restart Manager).
# Used before a headless save: a -game test run elsewhere keeps loaded packages open, so their save fails with
# "MoveFile was unable to move".
param([string]$Path)
$code = @'
using System; using System.Runtime.InteropServices; using System.Collections.Generic;
public static class RmHold {
 [StructLayout(LayoutKind.Sequential)] struct RM_UNIQUE_PROCESS { public int dwProcessId; public System.Runtime.InteropServices.ComTypes.FILETIME ProcessStartTime; }
 [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] struct RM_PROCESS_INFO { public RM_UNIQUE_PROCESS Process; [MarshalAs(UnmanagedType.ByValTStr, SizeConst=256)] public string strAppName; [MarshalAs(UnmanagedType.ByValTStr, SizeConst=64)] public string strServiceShortName; public int ApplicationType; public uint AppStatus; public uint TSSessionId; [MarshalAs(UnmanagedType.Bool)] public bool bRestartable; }
 [DllImport("rstrtmgr.dll", CharSet=CharSet.Unicode)] static extern int RmRegisterResources(uint h, uint n, string[] f, uint a, RM_UNIQUE_PROCESS[] p, uint s, string[] sv);
 [DllImport("rstrtmgr.dll", CharSet=CharSet.Unicode)] static extern int RmStartSession(out uint h, int f, string k);
 [DllImport("rstrtmgr.dll")] static extern int RmEndSession(uint h);
 [DllImport("rstrtmgr.dll")] static extern int RmGetList(uint h, out uint need, ref uint n, [In, Out] RM_PROCESS_INFO[] info, ref uint reasons);
 public static string Who(string path) {
  uint h; RmStartSession(out h, 0, Guid.NewGuid().ToString());
  try { RmRegisterResources(h, 1, new string[]{path}, 0, null, 0, null); uint need=0, n=0, r=0; RmGetList(h, out need, ref n, null, ref r);
   if (need==0) return "none"; var info = new RM_PROCESS_INFO[need]; n=need; RmGetList(h, out need, ref n, info, ref r);
   var s = new List<string>(); foreach (var i in info) s.Add(i.Process.dwProcessId + ":" + i.strAppName); return string.Join(", ", s); }
  finally { RmEndSession(h); } } }
'@
Add-Type -TypeDefinition $code
[RmHold]::Who($Path)
