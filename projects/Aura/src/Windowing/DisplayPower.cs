// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Runtime.InteropServices;

namespace DroidNet.Aura.Windowing;

/// <summary>
///     Asks displays whether somebody can see them.
/// </summary>
/// <remarks>
///     Windows keeps a display that is switched off as a part of the desktop, and does not say that nobody can see it. The
///     display itself does, over its cable (DDC/CI). Not every display answers.
/// </remarks>
internal static unsafe partial class DisplayPower
{
    // The feature of a display that tells its power mode, and the modes in which people have switched it off. The modes before
    // them are those of a display that sleeps, and wakes when it is needed.
    private const byte PowerModeFeature = 0xD6;
    private const uint OffMode = 4;
    private const uint SwitchedOffMode = 5;

    /// <summary>
    ///     Tells whether a display says that it is switched off. It takes a display about a tenth of a second to answer, so
    ///     this is not for the UI thread.
    /// </summary>
    /// <param name="monitor">The handle of the display.</param>
    /// <returns>
    ///     <see langword="true"/> when it says so, and <see langword="false"/> when it is on or does not answer. When Windows
    ///     shows one picture on several displays, all of them have to be off.
    /// </returns>
    public static bool IsOff(nint monitor)
    {
        if (!GetNumberOfPhysicalMonitorsFromHMONITOR(monitor, out var count) || count == 0)
        {
            return false;
        }

        var displays = new PhysicalMonitor[count];
        fixed (PhysicalMonitor* first = displays)
        {
            if (!GetPhysicalMonitorsFromHMONITOR(monitor, count, first))
            {
                return false;
            }

            try
            {
                return Array.TrueForAll(
                    displays,
                    display => GetVCPFeatureAndVCPFeatureReply(display.Handle, PowerModeFeature, 0, out var mode, out _)
                        && mode is OffMode or SwitchedOffMode);
            }
            finally
            {
                _ = DestroyPhysicalMonitors(count, first);
            }
        }
    }

    [LibraryImport("dxva2.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static partial bool GetNumberOfPhysicalMonitorsFromHMONITOR(nint monitor, out uint count);

    [LibraryImport("dxva2.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static partial bool GetPhysicalMonitorsFromHMONITOR(nint monitor, uint count, PhysicalMonitor* displays);

    [LibraryImport("dxva2.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static partial bool DestroyPhysicalMonitors(uint count, PhysicalMonitor* displays);

    [LibraryImport("dxva2.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static partial bool GetVCPFeatureAndVCPFeatureReply(nint display, byte feature, nint type, out uint current, out uint maximum);

    // Windows packs it without gaps.
    [StructLayout(LayoutKind.Sequential, Pack = 1)]
    private struct PhysicalMonitor
    {
        public nint Handle;
        public fixed ushort Description[128];
    }
}
