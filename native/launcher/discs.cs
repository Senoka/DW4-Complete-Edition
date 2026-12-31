// What launcher.ps1 needs before anything is downloaded: which disc an image is. The same rules and words as native/discs.py, which looks
// again when the game is built. Compiled by launcher.ps1 with Add-Type (Windows PowerShell 5.1, so C# 5 only). Images are only read.
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;

namespace Dw4
{
    public class Answer
    {
        public string Path, Key = "", Text;  // Key: XL, EMPIRES, DW2, SW1, or nothing when the image cannot be used
        public bool Named;                   // the player chose this very file, so it gets an answer in any case
    }

    public static class Discs
    {
        class Game { public string Key, Title, Program, Sha1; public long Size; }
        static readonly Game[] Games = {
            new Game { Key = "XL", Title = "Dynasty Warriors 4: Xtreme Legends", Program = "SLUS_208.12", Sha1 = "0369de24020b3eec441ac3e4d2e642a00ea886d7", Size = 3620831232 },
            new Game { Key = "EMPIRES", Title = "Dynasty Warriors 4: Empires", Program = "SLUS_209.38", Sha1 = "5ff7ba1071543719a64708776b044dd3d846dbbb", Size = 3740958720 },
            new Game { Key = "DW2", Title = "Dynasty Warriors 2", Program = "SLUS_200.79", Sha1 = "f81c15fecd8a4bb7771640bc633734949b13dac7", Size = 566812672 },  // a CD, as far as its last file with data
            new Game { Key = "SW1", Title = "Samurai Warriors: Xtreme Legends", Program = "SLUS_210.80", Sha1 = "a654ecb4d3028eefc901541d44de94fc61c14b9f", Size = 4697882624 } };
        // A .chd is packed; native/discs.py can look into it (launcher.ps1 says where that is)
        public static string Python, Script;
        const string Packed = ".cso.zso.zip.7z.rar.gz.img.nrg.mdf.";

        // A CD can lie there with 2,352 bytes a sector: how many of them come before the data, 0 for an .iso
        static int Head(FileStream file)
        {
            byte[] b = Read(file, 0, 16, 0);
            for (int i = 0; i < 12; ++i) if (b[i] != (i == 0 || i == 11 ? 0 : 255)) return 0;
            return b[15] == 2 ? 24 : 16;
        }

        static byte[] Read(FileStream file, long at, int size, int head)
        {
            if (head > 0)
            {
                byte[] all = new byte[size];
                for (int have = 0; have < size; )
                {
                    int start = (int)((at + have) % 2048), n = Math.Min(2048 - start, size - have);
                    Read(file, (at + have) / 2048 * 2352 + head + start, n, 0).CopyTo(all, have);
                    have += n;
                }
                return all;
            }
            byte[] data = new byte[size];
            file.Position = at;
            for (int have = 0; have < size; )
            {
                int n = file.Read(data, have, size - have);
                if (n == 0) throw new EndOfStreamException();
                have += n;
            }
            return data;
        }

        // A file in the disc's first folder, or null.
        static byte[] Entry(FileStream file, byte[] folder, string name, int head)
        {
            for (int sector = 0; sector < folder.Length; sector += 2048)
                for (int at = sector; at < sector + 2048 && at + 33 < folder.Length && folder[at] != 0; at += folder[at])
                {
                    string found = Encoding.ASCII.GetString(folder, at + 33, Math.Min(folder[at + 32], folder.Length - at - 33)).Split(';')[0];
                    if (string.Equals(found, name, StringComparison.OrdinalIgnoreCase))
                    {
                        int size = BitConverter.ToInt32(folder, at + 10);
                        if (size < 0 || size > 64 << 20) return null;
                        return Read(file, BitConverter.ToUInt32(folder, at + 2) * 2048L, size, head);
                    }
                }
            return null;
        }

        public static Answer Look(string path)
        {
            Answer a = new Answer { Path = path };
            if (Path.GetExtension(path).ToLowerInvariant() == ".cue")
            {
                try
                {
                    Match named = Regex.Match(File.ReadAllText(path), "FILE\\s+\"?(.+?)\"?\\s+BINARY", RegexOptions.IgnoreCase);
                    if (named.Success) path = Path.Combine(Path.GetDirectoryName(path), named.Groups[1].Value);
                    if (!named.Success || !File.Exists(path)) { a.Text = "the file it names is not beside it"; return a; }
                    a.Path = path;
                }
                catch (Exception e) { a.Text = "cannot be read (" + e.Message + ")"; return a; }
            }
            if (Packed.Contains(Path.GetExtension(path).ToLowerInvariant() + ".")) { a.Text = "packed, or in another form. Turn it into an .iso file first"; return a; }
            if (Path.GetExtension(path).ToLowerInvariant() == ".chd") return LookInside(a);
            try
            {
                using (FileStream file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
                {
                    if (file.Length < 17 * 2352) { a.Text = "not a disc image"; return a; }
                    int head = Head(file);
                    long length = head > 0 ? file.Length / 2352 * 2048 : file.Length;
                    byte[] volume = Read(file, 16 * 2048, 2048, head);
                    if (Encoding.ASCII.GetString(volume, 1, 5) != "CD001") { a.Text = "not a PlayStation 2 disc image, or a damaged one"; return a; }
                    long whole = BitConverter.ToUInt32(volume, 80) * 2048L;
                    byte[] folder = Read(file, BitConverter.ToUInt32(volume, 158) * 2048L, Math.Min(BitConverter.ToInt32(volume, 166), 1 << 20), head);
                    byte[] start = Entry(file, folder, "SYSTEM.CNF", head);
                    Match boot = Regex.Match(start == null ? "" : Encoding.ASCII.GetString(start), @"BOOT2\s*=\s*cdrom0?:\\*([^;\s]+)", RegexOptions.IgnoreCase);
                    if (!boot.Success) { a.Text = "not a PlayStation 2 game disc"; return a; }
                    string name = boot.Groups[1].Value.ToUpperInvariant();
                    if (length < whole && name != "SLUS_200.79") { a.Text = Cut(length, whole); return a; }  // (the music of a CD is in files of its own)
                    if (name == "SLUS_206.53") { a.Text = "Dynasty Warriors 4 itself is not needed, all of it is on the disc of Xtreme Legends too"; return a; }
                    if (name == "SLUS_208.78") { a.Text = "Samurai Warriors itself cannot be used, its Xtreme Legends has all of its characters: that disc is needed"; return a; }
                    foreach (Game g in Games)
                    {
                        if (g.Program != name) continue;
                        if (length < g.Size) { a.Text = g.Title + ": " + Cut(length, g.Size); return a; }
                        byte[] program = Entry(file, folder, name, head);
                        string sha1 = "";
                        if (program != null) using (SHA1 h = SHA1.Create()) sha1 = BitConverter.ToString(h.ComputeHash(program)).Replace("-", "").ToLowerInvariant();
                        if (sha1 == g.Sha1) { a.Key = g.Key; a.Text = g.Title; }
                        else a.Text = g.Title + ": this copy was changed (patched, or another edition). An unchanged copy of the USA disc is needed";
                        return a;
                    }
                    string region = "SLES SCES".Contains(name.Substring(0, 4)) ? "European" : "SLPM SLPS SCPS".Contains(name.Substring(0, 4)) ? "Japanese"
                                  : "SLKA SCKA".Contains(name.Substring(0, 4)) ? "Korean" : "SLAJ SCAJ".Contains(name.Substring(0, 4)) ? "Asian" : null;
                    a.Text = region == null ? "another game (" + name + ")" : "the " + region + " version of a game (" + name + "). Only the USA versions work";
                }
            }
            catch (EndOfStreamException) { a.Text = "the image is not complete. Copy the disc again"; }
            catch (Exception e) { a.Text = "cannot be read (" + e.Message + ")"; }
            return a;
        }

        static Answer LookInside(Answer a)
        {
            if (!File.Exists(Python)) { a.Text = "packed. Turn it into an .iso file first"; return a; }  // the source code alone
            try
            {
                System.Diagnostics.ProcessStartInfo how = new System.Diagnostics.ProcessStartInfo(Python, "-I -X utf8 \"" + Script + "\" look \"" + a.Path + "\"");
                how.UseShellExecute = false; how.CreateNoWindow = true; how.RedirectStandardOutput = true; how.StandardOutputEncoding = Encoding.UTF8;
                using (System.Diagnostics.Process p = System.Diagnostics.Process.Start(how))
                {
                    string[] said = p.StandardOutput.ReadToEnd().Trim().Split(new[] { '|' }, 2);
                    p.WaitForExit();
                    if (said.Length == 2) { a.Key = said[0]; a.Text = said[1]; } else a.Text = "cannot be read";
                }
            }
            catch (Exception e) { a.Text = "cannot be read (" + e.Message + ")"; }
            return a;
        }

        static string Cut(long have, long whole)
        {
            return string.Format(System.Globalization.CultureInfo.InvariantCulture, "the image is not complete: {0:0.00} of {1:0.00} GB. Copy the disc again", have / 1e9, whole / 1e9);
        }

        static void Walk(string folder, int depth, List<string> found)
        {
            try
            {
                foreach (string file in Directory.GetFiles(folder))
                {
                    string kind = Path.GetExtension(file).ToLowerInvariant();
                    if (kind == ".iso" || (kind == ".chd" && Regex.IsMatch(Path.GetFileName(file), @"dynasty.*(4|iv\b)|samurai.*(xtreme|xl\b)", RegexOptions.IgnoreCase)) || (kind != "" && Packed.Contains(kind + ".") && Regex.IsMatch(Path.GetFileName(file), @"dynasty.*(4|iv\b)", RegexOptions.IgnoreCase))
                        || (".cue.bin.chd.".Contains(kind + ".") && kind != "" && Regex.IsMatch(Path.GetFileName(file), @"dynasty.*(2|ii\b)", RegexOptions.IgnoreCase) && !Regex.IsMatch(Path.GetFileName(file), @"track 0*([2-9]|1\d)", RegexOptions.IgnoreCase))) found.Add(file);
                }
                if (depth < 2) foreach (string inner in Directory.GetDirectories(folder)) Walk(inner, depth + 1, found);
            }
            catch (UnauthorizedAccessException) { }
            catch (IOException) { }
        }

        public static Answer[] Find(string[] places)
        {
            List<Answer> answers = new List<Answer>();
            foreach (string place in places)
            {
                List<string> files = new List<string>();
                bool named = !Directory.Exists(place);
                if (named) files.Add(place); else Walk(place, 0, files);
                foreach (string file in files) { Answer a = Look(file); a.Named = named; answers.Add(a); }
            }
            return answers.ToArray();
        }

        public static Task<Answer[]> FindLater(string[] places) { return Task.Run(() => Find(places)); }
    }

    public static class Awake
    {
        [DllImport("kernel32.dll")] static extern uint SetThreadExecutionState(uint flags);
        // The PC does not go to sleep while the game is being built.
        public static void Set(bool on) { SetThreadExecutionState(on ? 0x80000001u : 0x80000000u); }
    }

    // The build and everything it starts, so that all of it can be ended together. "taskkill /T" is not enough: the scripts of Git Bash
    // leave the family of the process that started them. Windows ends the group as well when the launcher is gone.
    public class Group : IDisposable
    {
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateJobObject(IntPtr security, string name);
        [DllImport("kernel32.dll")] static extern bool SetInformationJobObject(IntPtr job, int kind, IntPtr info, uint size);
        [DllImport("kernel32.dll")] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
        [DllImport("kernel32.dll")] static extern bool TerminateJobObject(IntPtr job, uint code);
        [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
        IntPtr job = CreateJobObject(IntPtr.Zero, null);

        public Group(IntPtr process)
        {
            // JOBOBJECT_EXTENDED_LIMIT_INFORMATION (144 bytes in a 64-bit program), all zero but LimitFlags: end everything when the group closes
            IntPtr info = Marshal.AllocHGlobal(144);
            for (int i = 0; i < 144; i += 8) Marshal.WriteInt64(info, i, 0);
            Marshal.WriteInt32(info, 16, 0x2000);
            SetInformationJobObject(job, 9, info, 144);
            Marshal.FreeHGlobal(info);
            AssignProcessToJobObject(job, process);
        }

        public void End() { TerminateJobObject(job, 1); }
        public void Dispose() { if (job != IntPtr.Zero) CloseHandle(job); job = IntPtr.Zero; }
    }

    // What the main screen can be set to, the largest first, without what is smaller than 640 x 480 (launcher.ps1, exclusive full screen)
    public static class Screen {
        [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential, CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        struct Mode {
            [System.Runtime.InteropServices.MarshalAs(System.Runtime.InteropServices.UnmanagedType.ByValTStr, SizeConst = 32)] public string Device;
            public ushort Spec, Driver, Size, Extra; public uint Fields; public int X, Y; public uint Turn, Fixed; public short Color, Duplex, YRes, TT, Collate;
            [System.Runtime.InteropServices.MarshalAs(System.Runtime.InteropServices.UnmanagedType.ByValTStr, SizeConst = 32)] public string Form;
            public ushort LogPixels; public uint Bits, Width, Height, Flags, Hertz, A, B, C, D, E, F, G, H;
        }
        [System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern bool EnumDisplaySettingsW(string device, int number, ref Mode mode);
        public static int[][] Modes() {
            var all = new System.Collections.Generic.List<int[]>();
            var m = new Mode();
            m.Size = (ushort)System.Runtime.InteropServices.Marshal.SizeOf(typeof(Mode));
            for (int i = 0; EnumDisplaySettingsW(null, i, ref m); ++i) {
                int w = (int)m.Width, h = (int)m.Height, hz = (int)m.Hertz;
                if (m.Bits == 32 && w >= 640 && h >= 480 && hz >= 50 && !all.Exists(delegate(int[] o) { return o[0] == w && o[1] == h && o[2] == hz; })) all.Add(new int[] { w, h, hz });
            }
            all.Sort(delegate(int[] a, int[] b) { return a[0] != b[0] ? b[0] - a[0] : a[1] != b[1] ? b[1] - a[1] : b[2] - a[2]; });
            return all.ToArray();
        }
    }
}
