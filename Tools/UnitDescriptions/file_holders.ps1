# Prints which programs (process ids) have each given file open.
param([Parameter(ValueFromRemainingArguments)][string[]]$Files)
$code=@'
using System;using System.Runtime.InteropServices;using System.Text;
public static class RmQ{
[StructLayout(LayoutKind.Sequential)]public struct UP{public int pid;public System.Runtime.InteropServices.ComTypes.FILETIME t;}
[StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]public struct PI{public UP p;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)]public string app;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=64)]public string svc;public int type;public uint st;public uint ts;[MarshalAs(UnmanagedType.Bool)]public bool r;}
[DllImport("rstrtmgr.dll",CharSet=CharSet.Unicode)]static extern int RmStartSession(out uint h,int f,StringBuilder k);
[DllImport("rstrtmgr.dll")]static extern int RmEndSession(uint h);
[DllImport("rstrtmgr.dll",CharSet=CharSet.Unicode)]static extern int RmRegisterResources(uint h,uint n,string[] f,uint a,IntPtr b,uint c,string[] d);
[DllImport("rstrtmgr.dll")]static extern int RmGetList(uint h,out uint need,ref uint n,[In,Out]PI[] a,ref uint r);
public static string Q(string f){uint h;var k=new StringBuilder(64);RmStartSession(out h,0,k);RmRegisterResources(h,1,new[]{f},0,IntPtr.Zero,0,null);uint need,n=30,r=0;var a=new PI[30];int e=RmGetList(h,out need,ref n,a,ref r);var s=e==0?"":"rc"+e+" ";for(int i=0;i<n;i++)s+=a[i].p.pid+" ";RmEndSession(h);return s.Trim();}}
'@
Add-Type $code
foreach($f in $Files){ "$(Split-Path $f -Leaf): $([RmQ]::Q($f))" }
