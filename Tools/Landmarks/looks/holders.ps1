param([string]$List,[int]$Ignore)
Add-Type -TypeDefinition @'
using System;using System.Runtime.InteropServices;using System.Collections.Generic;
public class RM{[StructLayout(LayoutKind.Sequential)]public struct U{public int pid;public System.Runtime.InteropServices.ComTypes.FILETIME t;}
[StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]public struct P{public U u;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)]public string n;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=64)]public string s;public int a;public uint st;public uint ts;[MarshalAs(UnmanagedType.Bool)]public bool r;}
[DllImport("rstrtmgr.dll",CharSet=CharSet.Unicode)]static extern int RmStartSession(out uint h,int f,string k);[DllImport("rstrtmgr.dll")]static extern int RmEndSession(uint h);
[DllImport("rstrtmgr.dll",CharSet=CharSet.Unicode)]static extern int RmRegisterResources(uint h,uint n,string[] f,uint a,IntPtr b,uint c,string[] d);
[DllImport("rstrtmgr.dll")]static extern int RmGetList(uint h,out uint need,ref uint n,[In,Out]P[] p,ref uint r);
public static List<int> Who(string f){uint h;RmStartSession(out h,0,Guid.NewGuid().ToString("N"));RmRegisterResources(h,1,new[]{f},0,IntPtr.Zero,0,null);uint need,n=20,r=0;var p=new P[20];RmGetList(h,out need,ref n,p,ref r);var l=new List<int>();for(int i=0;i<n;i++)l.Add(p[i].u.pid);RmEndSession(h);return l;}}
'@
foreach($f in Get-Content $List){ if(Test-Path $f){ foreach($q in [RM]::Who($f)){ if($q -ne $Ignore){ "HELD $([IO.Path]::GetFileName($f)) $q" } } } }
"HOLDERS CHECKED"
