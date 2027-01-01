// SPDX-License-Identifier: GPL-3.0-or-later
// Tiny pure-IL .NET 4.x payload invoked by clr_probe.asi inside GTA5.exe.
// Compile as a class library targeting net48 / .NET Framework 4.8:
//   csc /target:library /out:clr_probe_payload.dll clr_probe_payload.cs
// or with Mono:
//   mcs -target:library -out:clr_probe_payload.dll clr_probe_payload.cs

using System;
using System.Diagnostics;
using System.IO;

namespace ClrProbe
{
    public static class Entry
    {
        public static int Run(string arg)
        {
            string logPath = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "clr_probe_managed.log");
            string line = string.Format(
                "OK managed CLR executed! arg={0} runtime={1} pid={2} proc={3} bits={4}{5}",
                arg ?? "(null)",
                Environment.Version,
                Process.GetCurrentProcess().Id,
                Process.GetCurrentProcess().ProcessName,
                IntPtr.Size * 8,
                Environment.NewLine);
            File.AppendAllText(logPath, line);
            return 42;
        }
    }
}
