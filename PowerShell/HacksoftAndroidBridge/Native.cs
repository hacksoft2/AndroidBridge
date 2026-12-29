using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
namespace Hacksoft.AndroidBridge.V171
{
    public enum Action { Devices, Profiles, Hotspot, Connect, Start, Stop, Recheck, Disconnect, Shortcuts, Tools, InstallAdb, InstallScrcpy, Mirrors, Phones, PairCode, RegisterPhone, Recovery, SetRecovery, UsbOn, UsbOff }

    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    public class Options
    {
        public int Mode, Flags, Rotation, MaxSize, MaxFps, WindowWidth, WindowHeight, TrimTop, TrimBottom;
        public string DeviceSerial="", DeviceModel="", Endpoint="", HotspotProfile="", Record="";
    }

    public static class Native
    {
        [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet=CharSet.Unicode)]
        private delegate void Emit(string value, string model, string transport, string message);
        private delegate int Invoke(Action action, [In] Options options, Emit emit);
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        private static extern IntPtr LoadLibraryExW(string path, IntPtr reserved, uint flags);
        private static Invoke invoke;

        public static void Initialize(string path)
        {
            if (invoke != null) return;
            if (!System.IO.Path.IsPathFullyQualified(path)) throw new ArgumentException("Use an absolute DLL path.");
            var module = LoadLibraryExW(path, IntPtr.Zero, 0x800); // LOAD_LIBRARY_SEARCH_SYSTEM32
            if (module == IntPtr.Zero) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
            invoke = Marshal.GetDelegateForFunctionPointer<Invoke>(NativeLibrary.GetExport(module, "HB_InvokeV1"));
        }
        public static string[][] Run(Action action, Options options)
        {
            var output = new List<string[]>();
            var code = invoke(action, options, (value, model, transport, message) =>
                output.Add(new string[] {value, model, transport, message}));
            if (code != 0) throw new InvalidOperationException(output.Count == 0 ? "Invalid Bridge request." : output[0][3]);
            return output.ToArray();
        }
    }
}
