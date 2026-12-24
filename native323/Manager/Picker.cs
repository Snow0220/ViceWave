using System;
using System.Runtime.InteropServices;
using System.Windows.Interop;
sealed partial class Manager {
 // Native IFileDialog slots through GetResult; no shell objects are executed.
 [ComImport,Guid("42f85136-db7e-439c-85f1-e4075d135fc8"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
 interface FileDialog {
  [PreserveSig]int Show(IntPtr owner);
  void SetFileTypes(uint count,IntPtr types);void SetFileTypeIndex(uint i);void GetFileTypeIndex(out uint i);
  void Advise(IntPtr client,out uint cookie);void Unadvise(uint cookie);
  void SetOptions(uint flags);void GetOptions(out uint flags);
  void SetDefaultFolder(IntPtr f);void SetFolder(IntPtr f);void GetFolder(out IntPtr f);
  void GetCurrentSelection(out IntPtr item);void SetFileName([MarshalAs(UnmanagedType.LPWStr)]string s);
  void GetFileName(out IntPtr s);void SetTitle([MarshalAs(UnmanagedType.LPWStr)]string s);
  void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)]string s);void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)]string s);
  void GetResult([MarshalAs(UnmanagedType.Interface)]out ShellItem item);
 }
 [ComImport,Guid("43826d1e-e718-42ee-bc55-a1e261c37bfe"),InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
 interface ShellItem{
  void BindToHandler(IntPtr c,IntPtr b,IntPtr i,out IntPtr o);void GetParent(out IntPtr p);
  void GetDisplayName(uint type,out IntPtr name);
 }
 static string Browse(System.Windows.Window owner){
  var d=(FileDialog)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("DC1C5A9C-E88A-4DDE-A5A1-60F82A20AEF7")));
  ShellItem item=null;IntPtr text=IntPtr.Zero;
  try{
   uint options;d.GetOptions(out options);d.SetOptions(options|0x20u|0x40u|0x800u|0x8u);
   d.SetTitle("选择启动器文件夹");d.SetOkButtonLabel("选择此目录");
   int hr=d.Show(new WindowInteropHelper(owner).Handle);if(hr==unchecked((int)0x800704C7))return null;
   Marshal.ThrowExceptionForHR(hr);d.GetResult(out item);item.GetDisplayName(0x80058000u,out text);return Marshal.PtrToStringUni(text);
  }finally{if(text!=IntPtr.Zero)Marshal.FreeCoTaskMem(text);if(item!=null)Marshal.ReleaseComObject(item);Marshal.ReleaseComObject(d);}
 }
}
