// SPDX-License-Identifier: GPL-3.0-or-later
// Runs RAGEPluginHook.exe's own entry point inside GTA5.exe (rph_inside.c starts this): in an
// application domain of its own with its .config, as it would have in a process of its own.
// tools/rph-inside/build.sh builds it.
using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Runtime.Serialization.Formatters.Binary;
using System.Threading;

namespace RphInside
{
    internal static class Native
    {
        [DllImport("rph_inside.asi", CharSet = CharSet.Unicode, ExactSpelling = true)]
        internal static extern void rph_inside_log(string text);
        [DllImport("kernel32.dll")]
        internal static extern bool VirtualProtect(IntPtr at, IntPtr size, uint protection, out uint old);
        [DllImport("user32.dll")]
        internal static extern int GetMessageW(out Message message, IntPtr window, uint first, uint last);
        [DllImport("user32.dll")]
        internal static extern IntPtr DispatchMessageW(ref Message message);
        [StructLayout(LayoutKind.Sequential)]
        internal struct Message { public IntPtr window; public uint id; public IntPtr w, l; public uint time; public int x, y; public uint extra; }

        [StructLayout(LayoutKind.Sequential)]
        internal struct ThreadEntry { public uint size, usage, id, process; public int priority, change; public uint flags; }
        [DllImport("kernel32.dll", SetLastError = true)]
        internal static extern IntPtr CreateToolhelp32Snapshot(uint what, uint process);
        [DllImport("kernel32.dll")]
        internal static extern bool Thread32First(IntPtr snapshot, ref ThreadEntry entry);
        [DllImport("kernel32.dll")]
        internal static extern bool Thread32Next(IntPtr snapshot, ref ThreadEntry entry);
        [DllImport("kernel32.dll")]
        internal static extern IntPtr OpenThread(uint access, bool inherit, uint id);
        [DllImport("kernel32.dll")]
        internal static extern bool GetThreadTimes(IntPtr thread, out long created, out long ended, out long kernel, out long user);
        [DllImport("kernel32.dll")]
        internal static extern bool CloseHandle(IntPtr handle);

        internal delegate bool WindowSeen(IntPtr window, IntPtr unused);
        [DllImport("user32.dll")]
        internal static extern bool EnumWindows(WindowSeen seen, IntPtr unused);
        [DllImport("user32.dll")]
        internal static extern bool IsWindowVisible(IntPtr window);
        [DllImport("user32.dll")]
        internal static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
        [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "GetClassNameW")]
        internal static extern int GetClassName(IntPtr window, System.Text.StringBuilder name, int size);
        [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "FindWindowW")]
        internal static extern IntPtr FindWindow(string name, string title);
        [DllImport("user32.dll")]
        internal static extern bool ShowWindowAsync(IntPtr window, int how);
        [DllImport("user32.dll")]
        internal static extern bool IsIconic(IntPtr window);
        [DllImport("user32.dll")]
        internal static extern bool SetForegroundWindow(IntPtr window);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, EntryPoint = "GetPrivateProfileIntW")]
        internal static extern int Setting(string section, string key, int otherwise, string file);

        internal static void Say(string text) { try { rph_inside_log(text); } catch { } }
    }

    public static class Entry
    {
        public static int Run(string argument)
        {
            try
            {
                string[] parts = argument.Split(new[] { '|' }, 2);
                string folder = Path.GetDirectoryName(parts[0]);
                var setup = new AppDomainSetup { ApplicationBase = folder, ApplicationName = Path.GetFileName(parts[0]) };
                if (File.Exists(parts[0] + ".config")) setup.ConfigurationFile = parts[0] + ".config";
                AppDomain domain = AppDomain.CreateDomain(Path.GetFileName(parts[0]), null, setup);
                var runner = (Runner)domain.CreateInstanceFromAndUnwrap(typeof(Runner).Assembly.Location, typeof(Runner).FullName);
                runner.Start(parts[0], parts.Length > 1 ? parts[1] : "");
                keep = runner;
                return 1;
            }
            catch (Exception e) { Native.Say("ERROR: " + e); return 2; }
        }
        internal static object keep;
    }

    public class Runner : MarshalByRefObject
    {
        static int seen;

        public override object InitializeLifetimeService() { return null; }

        public void Start(string exe, string arguments)
        {
            AppDomain domain = AppDomain.CurrentDomain;
            domain.AssemblyLoad += (s, e) =>
            {
                try { Native.Say("LOADED " + e.LoadedAssembly.GetName().Name + " " + e.LoadedAssembly.GetName().Version); } catch { }
                if (e.LoadedAssembly.GetName().Name == "EasyHook") DirectInjection(e.LoadedAssembly);
            };
            domain.UnhandledException += (s, e) => Native.Say("UNHANDLED " + e.ExceptionObject);
            domain.FirstChanceException += (s, e) =>
            {
                if (Interlocked.Increment(ref seen) <= 80) Native.Say("EXCEPTION " + e.Exception.GetType().FullName + ": " + e.Exception.Message);
            };
            Directory.SetCurrentDirectory(Path.GetDirectoryName(exe));
            StopsHere(typeof(Environment).GetMethod("Exit", new[] { typeof(int) }), typeof(Runner).GetMethod("Exit"));
            StopsHere(typeof(Process).GetMethod("Kill", Type.EmptyTypes), typeof(Runner).GetMethod("Kill"));
            StopsHere(typeof(Process).GetProperty("Threads").GetGetMethod(), typeof(Runner).GetMethod("Threads"));
            foreach (string name in new[] { "Id", "BasePriority", "CurrentPriority", "StartTime", "PrivilegedProcessorTime", "UserProcessorTime", "TotalProcessorTime", "ThreadState" })
                StopsHere(typeof(ProcessThread).GetProperty(name).GetGetMethod(), typeof(Runner).GetMethod("Thread" + name));
            new Thread(() => Screens.Watch(Path.Combine(Path.GetDirectoryName(exe), "rph_inside.ini"))) { Name = "RPH's windows", IsBackground = true }.Start();
            var thread = new Thread(() => Run(exe, arguments)) { Name = "RPH start" };
            thread.SetApartmentState(ApartmentState.STA);
            thread.Start();
        }

        static void Run(string exe, string arguments)
        {
            try
            {
                Native.Say("RPH's own start runs");
                try
                {
                    var game = FileVersionInfo.GetVersionInfo(Process.GetCurrentProcess().MainModule.FileName);
                    Native.Say("the game is " + game.ProductName + " " + game.ProductVersion + "; RPH is " + FileVersionInfo.GetVersionInfo(exe).FileVersion);
                }
                catch (Exception e) { Native.Say("note: the game's version can't be read: " + e.Message); }
                string[] args = arguments.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
                int result = AppDomain.CurrentDomain.ExecuteAssembly(exe, args);
                Native.Say("RPH's own start returned " + result);
            }
            catch (ThreadAbortException) { Native.Say("RPH's own start was ended"); }
            catch (Exception e) { Native.Say("ERROR: RPH's own start failed: " + e); }
        }

        // RPH ending its own process would end the game: the thread that asks stays here instead,
        // answering its windows.
        public static void Exit(int code)
        {
            Native.Say("RPH asked to end its process (Environment.Exit " + code + "): the game goes on");
            Screens.Leave();
            Park();
        }

        public static void Kill(Process process)
        {
            int id = -1;
            try { id = process.Id; } catch { }
            Native.Say("RPH asked to end process " + id + " (Process.Kill)" + (id == Process.GetCurrentProcess().Id ? ": the game goes on" : ": left alone"));
            if (id == Process.GetCurrentProcess().Id) Park();
        }

        // Process.Threads: Wine Mono's has the right count of empty entries (ids of 0), so the system's
        // own list is given instead, oldest first as Windows has it.
        class ThreadFacts { public int id, priority; public long created, kernel, user; }
        static readonly ConditionalWeakTable<ProcessThread, ThreadFacts> facts = new ConditionalWeakTable<ProcessThread, ThreadFacts>();

        public static ProcessThreadCollection Threads(Process process)
        {
            var found = new System.Collections.Generic.List<ThreadFacts>();
            IntPtr snapshot = Native.CreateToolhelp32Snapshot(4, 0);
            if (snapshot != (IntPtr)(-1))
            {
                var entry = new Native.ThreadEntry { size = (uint)Marshal.SizeOf(typeof(Native.ThreadEntry)) };
                for (bool more = Native.Thread32First(snapshot, ref entry); more; more = Native.Thread32Next(snapshot, ref entry))
                {
                    if (entry.process != (uint)process.Id) continue;
                    var fact = new ThreadFacts { id = (int)entry.id, priority = entry.priority, created = long.MaxValue };
                    IntPtr handle = Native.OpenThread(0x0040, false, entry.id);
                    long ended;
                    if (handle != IntPtr.Zero)
                    {
                        if (!Native.GetThreadTimes(handle, out fact.created, out ended, out fact.kernel, out fact.user)) fact.created = long.MaxValue;
                        Native.CloseHandle(handle);
                    }
                    found.Add(fact);
                }
                Native.CloseHandle(snapshot);
            }
            var threads = new ProcessThread[found.Count];
            for (int i = 0; i < threads.Length; i++)
            {
                threads[i] = (ProcessThread)Activator.CreateInstance(typeof(ProcessThread), true);
                facts.Add(threads[i], found[i]);
            }
            Native.Say("the threads of process " + process.Id + ": " + threads.Length + (threads.Length > 0 ? ", the first is " + found[0].id : ""));
            return new ProcessThreadCollection(threads);
        }

        static ThreadFacts Facts(ProcessThread thread) { ThreadFacts fact; return facts.TryGetValue(thread, out fact) ? fact : new ThreadFacts(); }
        public static int ThreadId(ProcessThread thread) { return Facts(thread).id; }
        public static int ThreadBasePriority(ProcessThread thread) { return Facts(thread).priority; }
        public static int ThreadCurrentPriority(ProcessThread thread) { return Facts(thread).priority; }
        public static DateTime ThreadStartTime(ProcessThread thread)
        {
            long created = Facts(thread).created;
            if (created == long.MaxValue) throw new System.ComponentModel.Win32Exception(5);
            return DateTime.FromFileTime(created);
        }
        public static TimeSpan ThreadPrivilegedProcessorTime(ProcessThread thread) { return new TimeSpan(Facts(thread).kernel); }
        public static TimeSpan ThreadUserProcessorTime(ProcessThread thread) { return new TimeSpan(Facts(thread).user); }
        public static TimeSpan ThreadTotalProcessorTime(ProcessThread thread) { return new TimeSpan(Facts(thread).kernel + Facts(thread).user); }
        public static System.Diagnostics.ThreadState ThreadThreadState(ProcessThread thread) { return System.Diagnostics.ThreadState.Wait; }

        // EasyHook's injection of a .NET library, for the process it runs in: EasyHook refuses that,
        // and its connection between the two sides needs an IpcServerChannel constructor Wine Mono
        // doesn't have. What it does at the other end is done here directly: a domain of its own in
        // the game, the library loaded there, its IEntryPoint made and its Run() called.
        static void DirectInjection(Assembly easyhook)
        {
            try
            {
                MethodInfo inject = easyhook.GetType("EasyHook.RemoteHooking", true).GetMethod("InjectEx", BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public);
                if (inject == null || inject.GetParameters().Length != 10) { Native.Say("note: this EasyHook's injection isn't the one known here"); return; }
                StopsHere(inject, typeof(Runner).GetMethod("InjectEx"));
            }
            catch (Exception e) { Native.Say("note: EasyHook's injection isn't replaced: " + e.Message); }
        }

        public static void InjectEx(int host, int target, int wake, int options, string x86, string x64, bool wow64, bool service, bool strong, object[] arguments)
        {
            string library = Path.GetFullPath(x64 ?? x86);
            Native.Say("INJECT " + library + " into process " + target + ", " + (arguments == null ? 0 : arguments.Length) + " arguments");
            if (target != Process.GetCurrentProcess().Id) throw new NotSupportedException("STATUS_NOT_SUPPORTED: only the game itself");
            var packed = new byte[arguments == null ? 0 : arguments.Length][];
            for (int i = 0; i < packed.Length; i++)
                using (var stream = new MemoryStream()) { new BinaryFormatter().Serialize(stream, arguments[i]); packed[i] = stream.ToArray(); }
            AppDomain domain = AppDomain.CreateDomain("EasyHook", null, new AppDomainSetup { ApplicationBase = Path.GetDirectoryName(library) });
            var injected = (Injected)domain.CreateInstanceFromAndUnwrap(typeof(Injected).Assembly.Location, typeof(Injected).FullName);
            injected.Begin(library, host, packed);   // throws what went wrong before Run()
        }

        static void Park()
        {
            Native.Message message;
            while (Native.GetMessageW(out message, IntPtr.Zero, 0, 0) > 0) Native.DispatchMessageW(ref message);
            Thread.Sleep(Timeout.Infinite);
        }

        // A jump at the start of a method's compiled code, in this application domain.
        static void StopsHere(MethodInfo from, MethodInfo to)
        {
            try
            {
                // Mono puts a short method's body into its callers unless the method says not to
                // (MonoMethod begins with two 16-bit fields, the second the implementation flags).
                IntPtr method = from.MethodHandle.Value;
                Marshal.WriteInt16(method, 2, (short)(Marshal.ReadInt16(method, 2) | (short)MethodImplAttributes.NoInlining));
                RuntimeHelpers.PrepareMethod(from.MethodHandle);
                RuntimeHelpers.PrepareMethod(to.MethodHandle);
                IntPtr at = from.MethodHandle.GetFunctionPointer(), target = to.MethodHandle.GetFunctionPointer();
                var jump = new byte[12] { 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0 };
                BitConverter.GetBytes(target.ToInt64()).CopyTo(jump, 2);
                uint old;
                if (!Native.VirtualProtect(at, (IntPtr)jump.Length, 0x40, out old)) throw new InvalidOperationException("its code can't be written");
                Marshal.Copy(jump, 0, at, jump.Length);
            }
            catch (Exception e) { Native.Say("note: " + from.DeclaringType.Name + "." + from.Name + " isn't held back: " + e.Message); }
        }
    }

    // RPH's own windows. On the console the game's picture covers them and the controller doesn't
    // reach them, so what each one says goes to the log, and the questions of a first start that
    // have one sensible answer get it. Its disclaimer is the player's to accept: only with
    // AcceptDisclaimer=1 in rph_inside.ini. PressButtons=0 leaves every window alone. Anything not
    // known here (an error, a version RPH doesn't support) is only logged.
    internal static class Screens
    {
        static readonly string[][] known =
        {
            new[] { "Please read this disclaimer", "Accept" },
            new[] { "Elevated privileges detected", "OK" },
            new[] { "a check couldn't be performed", "No" },
            new[] { "Most of these settings are stored in", "Save and launch" },
            new[] { "This settings dialog can be shown again", "OK" },
        };
        static readonly System.Collections.Generic.Dictionary<IntPtr, string> said = new System.Collections.Generic.Dictionary<IntPtr, string>();
        static volatile bool left;
        static string script;            // Startup.rphs, what RPH runs in the game
        static byte[] scriptWas;

        // RPH's settings write Startup.rphs anew and leave out what they don't know: the player's comes back.
        static void KeepScript()
        {
            try
            {
                if (scriptWas == null || (File.Exists(script) && new FileInfo(script).Length > 0)) return;
                File.WriteAllBytes(script, scriptWas);
                Native.Say("RPH's settings emptied Startup.rphs: it's as you had it again");
            }
            catch (Exception e) { Native.Say("ERROR: RPH's settings emptied Startup.rphs, and it can't be written: " + e.Message); }
        }
        static bool press, accept, asked;

        internal static System.Collections.Generic.List<IntPtr> Own()
        {
            var found = new System.Collections.Generic.List<IntPtr>();
            uint me = (uint)Process.GetCurrentProcess().Id;
            Native.EnumWindows((window, unused) =>
            {
                uint process;
                var name = new System.Text.StringBuilder(80);
                Native.GetWindowThreadProcessId(window, out process);
                if (process == me && Native.IsWindowVisible(window) && Native.GetClassName(window, name, name.Capacity) > 0 &&
                    name.ToString().StartsWith("HwndWrapper[RAGEPluginHook", StringComparison.OrdinalIgnoreCase)) found.Add(window);
                return true;
            }, IntPtr.Zero);
            return found;
        }

        internal static void Watch(string ini)
        {
            press = Native.Setting("Inside", "PressButtons", 1, ini) != 0;
            accept = Native.Setting("Inside", "AcceptDisclaimer", 0, ini) == 1;
            script = Path.Combine(Path.GetDirectoryName(ini), "Startup.rphs");
            try
            {
                if (File.Exists(script) && new FileInfo(script).Length > 0) scriptWas = File.ReadAllBytes(script);
                // RPH takes a line break at the end for one more argument of the last command, and refuses that command.
                int length = scriptWas == null ? 0 : scriptWas.Length;
                while (length > 0 && (scriptWas[length - 1] == '\n' || scriptWas[length - 1] == '\r' || scriptWas[length - 1] == ' ')) length--;
                if (scriptWas != null && length > 0 && length < scriptWas.Length)
                {
                    Array.Resize(ref scriptWas, length);
                    File.WriteAllBytes(script, scriptWas);
                    Native.Say("the line break at the end of Startup.rphs is taken out: RPH can't read it");
                }
                if (length > 0) Native.Say("Startup.rphs: " + System.Text.Encoding.UTF8.GetString(scriptWas).Replace("\r", "").Replace("\n", " / "));
            }
            catch (Exception e) { Native.Say("note: Startup.rphs: " + e.Message); }
            while (!left)
            {
                Thread.Sleep(1000);
                try { foreach (IntPtr window in Own()) Look(window); }
                catch (Exception e) { Native.Say("note: RPH's windows can't be read: " + e.Message); return; }
            }
        }

        static void Look(IntPtr window)
        {
            var source = System.Windows.Interop.HwndSource.FromHwnd(window);
            if (source == null || source.Dispatcher == null) return;
            source.Dispatcher.BeginInvoke(new Action(() =>
            {
                try { Read(window, source.RootVisual); } catch (Exception e) { Native.Say("note: a window of RPH's can't be read: " + e.Message); }
            }));
        }

        static void Read(IntPtr window, System.Windows.Media.Visual root)
        {
            if (root == null) return;
            var words = new System.Collections.Generic.List<string>();
            var buttons = new System.Collections.Generic.List<System.Windows.Controls.Primitives.ButtonBase>();
            Gather(root, words, buttons);
            string text = string.Join(" | ", words), before;
            lock (said)
            {
                if (said.TryGetValue(window, out before) && before == text) return;
                said[window] = text;
            }
            if (text.Length == 0) return;
            for (int at = 0; at < text.Length; at += 1000)   // all of it: its disclaimer is long, and to be read
                Native.Say("RPH SAYS: " + (at > 0 ? "..." : "") + text.Substring(at, Math.Min(1000, text.Length - at)) + (at + 1000 < text.Length ? "..." : ""));
            foreach (string[] question in known)
            {
                if (text.IndexOf(question[0], StringComparison.OrdinalIgnoreCase) < 0) continue;
                if (!press) return;
                if (question[1] == "Accept" && !accept)
                {
                    if (!asked) Native.Say("WAITING: RPH's disclaimer is yours to accept: in RPH's window, or with AcceptDisclaimer=1 under [Inside] in rph_inside.ini");
                    asked = true;
                    return;
                }
                foreach (var button in buttons)
                {
                    var label = new System.Collections.Generic.List<string>();
                    Gather(button, label, null);
                    if (string.Join(" ", label).Trim() != question[1] || !button.IsEnabled || !button.IsVisible) continue;
                    Native.Say("pressed: " + question[1]);
                    KeepScript();
                    typeof(System.Windows.Controls.Primitives.ButtonBase).GetMethod("OnClick", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(button, null);
                    return;
                }
                return;   /* not yet: RPH counts down before it can be pressed */
            }
        }

        static void Gather(System.Windows.DependencyObject from, System.Collections.Generic.List<string> words,
                           System.Collections.Generic.List<System.Windows.Controls.Primitives.ButtonBase> buttons)
        {
            var element = from as System.Windows.UIElement;
            if (element != null && element.Visibility != System.Windows.Visibility.Visible) return;
            var block = from as System.Windows.Controls.TextBlock;
            var button = from as System.Windows.Controls.Primitives.ButtonBase;
            string text = null;
            if (block != null) text = new System.Windows.Documents.TextRange(block.ContentStart, block.ContentEnd).Text;
            var box = from as System.Windows.Controls.TextBox;
            var rich = from as System.Windows.Controls.RichTextBox;
            if (box != null) text = box.Text;
            if (rich != null) text = new System.Windows.Documents.TextRange(rich.Document.ContentStart, rich.Document.ContentEnd).Text;
            if (button != null && buttons != null) buttons.Add(button);
            if (!string.IsNullOrWhiteSpace(text)) words.Add(text.Replace("\r", "").Replace("\n", " ").Trim());
            if (box != null || rich != null) return;
            int count = System.Windows.Media.VisualTreeHelper.GetChildrenCount(from);
            for (int i = 0; i < count; i++) Gather(System.Windows.Media.VisualTreeHelper.GetChild(from, i), words, buttons);
        }

        // RPH's launcher is done: its windows go, as they would with its process, and the game is in front again.
        internal static void Leave()
        {
            left = true;
            KeepScript();
            try
            {
                foreach (IntPtr window in Own()) Native.ShowWindowAsync(window, 0);
                IntPtr game = Native.FindWindow("grcWindow", null);
                if (game == IntPtr.Zero) return;
                if (Native.IsIconic(game)) Native.ShowWindowAsync(game, 9);
                Native.SetForegroundWindow(game);
            }
            catch (Exception e) { Native.Say("note: RPH's windows stay: " + e.Message); }
        }
    }

    // The injected library's side, in its own domain.
    public class Injected : MarshalByRefObject
    {
        public override object InitializeLifetimeService() { return null; }

        public void Begin(string library, int host, byte[][] packed)
        {
            AppDomain domain = AppDomain.CurrentDomain;
            int seen = 0;
            domain.AssemblyLoad += (s, e) => { try { Native.Say("LOADED (game side) " + e.LoadedAssembly.GetName().Name + " " + e.LoadedAssembly.GetName().Version); } catch { } };
            domain.UnhandledException += (s, e) => Native.Say("UNHANDLED (game side) " + e.ExceptionObject);
            domain.FirstChanceException += (s, e) =>
            {
                if (Interlocked.Increment(ref seen) <= 80) Native.Say("EXCEPTION (game side) " + e.Exception.GetType().FullName + ": " + e.Exception.Message);
            };
            Assembly user = Assembly.LoadFrom(library);
            domain.AssemblyResolve += (s, e) => new AssemblyName(e.Name).Name == user.GetName().Name ? user : null;
            Type entry = null;
            foreach (Type type in user.GetExportedTypes())
                if (type.GetInterface("EasyHook.IEntryPoint") != null) { entry = type; break; }
            if (entry == null) throw new EntryPointNotFoundException("no public class with EasyHook.IEntryPoint in " + library);
            Assembly easyhook = entry.GetInterface("EasyHook.IEntryPoint").Assembly;
            Type contextType = easyhook.GetType("EasyHook.InjectionLoader", true).GetNestedType("REMOTE_ENTRY_INFO", BindingFlags.NonPublic | BindingFlags.Public);
            object context = Activator.CreateInstance(contextType, true);
            contextType.GetField("m_HostPID").SetValue(context, host);
            var arguments = new object[packed.Length + 1];
            arguments[0] = context;
            for (int i = 0; i < packed.Length; i++)
                using (var stream = new MemoryStream(packed[i])) arguments[i + 1] = new BinaryFormatter().Deserialize(stream);
            object instance = Activator.CreateInstance(entry, arguments);
            var thread = new Thread(() =>
            {
                try
                {
                    Native.Say("INJECTED: " + entry.FullName + ".Run runs");
                    entry.InvokeMember("Run", BindingFlags.Public | BindingFlags.Instance | BindingFlags.InvokeMethod, null, instance, arguments);
                    Native.Say("INJECTED: Run ended");
                }
                catch (Exception e) { Native.Say("ERROR: the injected library failed: " + (e.InnerException ?? e)); }
            }) { Name = "RPH in the game" };
            thread.Start();
        }
    }
}
