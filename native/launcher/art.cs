// The pictures of the launcher. There are none in the download: everything one sees is Dynasty Warriors 4's own, read from the player's disc of Xtreme Legends each time the
// launcher opens (half a second, beside the window). Without the disc the launcher is plain. Compiled by launcher.ps1 with discs.cs (C# 5). The disc is only read.
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace Dw4
{
    // A picture as it is worked on: blue, green, red, alpha
    public class Sheet
    {
        public int W, H;
        public byte[] P;
        public Sheet(int w, int h) { W = w; H = h; P = new byte[w * h * 4]; }

        public Sheet Cut(int x, int y, int w, int h)
        {
            Sheet s = new Sheet(w, h);
            for (int j = 0; j < h; ++j) Buffer.BlockCopy(P, ((y + j) * W + x) * 4, s.P, j * w * 4, w * 4);
            return s;
        }
        public BitmapSource Picture()
        {
            BitmapSource b = BitmapSource.Create(W, H, 96, 96, PixelFormats.Bgra32, null, P, W * 4);
            b.Freeze();
            return b;
        }
    }

    public class Art
    {
        public BitmapSource Logo, Spear, Blade, Map, RodTop, RodBottom, Paper, BarLeft, BarMiddle, BarRight, BarFill, Star, NoStar, Cross, Icon;
        public byte[][] Fire;  // blue, green, red, nothing
        public int FireWide, FireHigh;
        public string FontFolder;
        Sheet words;

        FileStream disc;
        byte[] index;
        long start;

        public static Task<Art> LoadLater(string iso, string folder)
        {
            return Task.Factory.StartNew(delegate { Art a = new Art(); a.Load(iso, folder); return a; });
        }

        void Load(string iso, string folder)
        {
            using (disc = new FileStream(iso, FileMode.Open, FileAccess.Read, FileShare.ReadWrite, 1 << 16))
            {
                byte[] root = Raw(16 * 2048 + 156, 34);
                byte[] list = Raw(BitConverter.ToUInt32(root, 2) * 2048L, BitConverter.ToInt32(root, 10));
                long at; int size;
                Find(list, "LINKDATA.BIN", out start, out size);
                Find(list, "LINKDATA.IDX", out at, out size);
                index = Raw(at, size);
                Find(list, "SLUS_208.12", out at, out size);
                byte[] program = Raw(at, size);

                byte[] title = Unpack(File(19));
                byte[] sheet = Unpack(File(2)), scroll = Unpack(File(17)), map = Unpack(File(37));
                Task fire = Task.Factory.StartNew(delegate { Movie(title, 0x1A0); });
                Sheet logo = Tim(title, 0x78EB0, 0);
                Logo = logo.Picture();
                Sheet four = logo.Cut(425, 192, 88, 88);  // the 4 in its red square, which stands on its corner
                for (int i = 0; i < 88 * 88; ++i) if (Math.Abs(i % 88 - 43) + Math.Abs(i / 88 - 44) > 43) four.P[4 * i + 3] = 0;
                Icon = four.Picture();
                Spear = Tim(title, 0xAA690, 0).Picture();
                Blade = Tim(title, 0xC2AD0, 0).Picture();
                words = Tim(title, 0xD2F10, 0);
                Map = Tim(map, 0x17F0, 0).Picture();
                Sheet s = Tim(scroll, 0x11720, 0);  // the scroll of the password: its two rods, and what is between them without the words
                RodTop = s.Cut(0, 0, s.W, 16).Picture();
                RodBottom = s.Cut(0, s.H - 16, s.W, 16).Picture();
                Paper = s.Cut(16, 16, 8, s.H - 32).Picture();
                Sheet bar = Tim(sheet, 0, 12);  // the life bar's frame, and the metal it is filled with
                BarLeft = bar.Cut(104, 152, 24, 24).Picture();
                BarMiddle = bar.Cut(132, 152, 16, 24).Picture();
                BarRight = bar.Cut(152, 152, 24, 24).Picture();
                Sheet life = Tim(sheet, 0, 9).Cut(249, 129, 6, 14);
                for (int i = 0; i < 6 * 14; ++i)  // times the red the game gives an enemy's
                {
                    life.P[4 * i] = (byte)(life.P[4 * i] * 48 / 128); life.P[4 * i + 1] = (byte)(life.P[4 * i + 1] * 40 / 128); life.P[4 * i + 2] = (byte)(life.P[4 * i + 2] * 114 / 128); life.P[4 * i + 3] = 255;
                }
                BarFill = life.Picture();
                Star = Tim(sheet, 0, 21).Cut(248, 152, 8, 8).Picture();  // the stars of an army's morale
                NoStar = Tim(sheet, 0, 12).Cut(248, 152, 8, 8).Picture();
                Cross = Tim(sheet, 0, 6).Cut(1000, 96, 18, 18).Picture();
                fire.Wait();
                try { Font(program, folder); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            }
        }

        // ---- the disc
        byte[] Raw(long at, int size)
        {
            byte[] b = new byte[size];
            disc.Position = at;
            for (int have = 0; have < size; )
            {
                int n = disc.Read(b, have, size - have);
                if (n == 0) throw new EndOfStreamException();
                have += n;
            }
            return b;
        }
        static void Find(byte[] list, string name, out long at, out int size)
        {
            for (int i = 0; i + 33 < list.Length; )
            {
                if (list[i] == 0) { i = (i / 2048 + 1) * 2048; continue; }
                if (Encoding.ASCII.GetString(list, i + 33, list[i + 32]).StartsWith(name, StringComparison.Ordinal))
                {
                    at = BitConverter.ToUInt32(list, i + 2) * 2048L;
                    size = BitConverter.ToInt32(list, i + 10);
                    return;
                }
                i += list[i];
            }
            throw new FileNotFoundException(name);
        }
        byte[] File(int number)
        {
            return Raw(start + BitConverter.ToUInt32(index, number * 16) * 2048L, BitConverter.ToInt32(index, number * 16 + 8));
        }
        static byte[] Unpack(byte[] b)
        {
            if (b[0] != 'L' || b[1] != 'Z' || b[2] != 'P' || b[3] != '2') return b;
            List<byte> o = new List<byte>(b.Length * 2);
            for (int i = 16; b[i] != 0; )
            {
                int c = b[i++];
                if (c < 0x40) for (; c > 0; --c) o.Add(b[i++]);
                else if (c < 0x80)
                {
                    int n = (c & 63) * 256 + b[i] + 4;
                    byte v = b[i + 1];
                    i += 2;
                    for (; n > 0; --n) o.Add(v);
                }
                else
                {
                    int back = ((c & 7) << 8 | b[i++]) + 1;
                    for (int n = ((c & 0x78) >> 3) + 3; n > 0; --n) o.Add(o[o.Count - back]);
                }
            }
            return o.ToArray();
        }
        // A picture (TIM2, 16 or 256 colours); of 16 there can be many palettes
        static Sheet Tim(byte[] b, int at, int palette)
        {
            if (b[at] != 'T' || b[at + 1] != 'I' || b[at + 2] != 'M' || b[at + 3] != '2') throw new InvalidDataException("picture");
            int pixels = at + 16 + BitConverter.ToUInt16(b, at + 28), colours = pixels + BitConverter.ToInt32(b, at + 24);
            bool small = b[at + 35] == 4;
            Sheet s = new Sheet(BitConverter.ToUInt16(b, at + 36), BitConverter.ToUInt16(b, at + 38));
            for (int i = 0; i < s.W * s.H; ++i)
            {
                int v = small ? b[pixels + i / 2] >> (i & 1) * 4 & 15 : b[pixels + i];
                int c = colours + 4 * (small ? palette * 16 + v : (v & 0xE7) | (v & 8) << 1 | (v & 16) >> 1);
                s.P[4 * i] = b[c + 2]; s.P[4 * i + 1] = b[c + 1]; s.P[4 * i + 2] = b[c];
                s.P[4 * i + 3] = (byte)Math.Min(255, b[c + 3] * 2);
            }
            return s;
        }

        // ---- the lettering of the main menu: its words are cut into letters, and those make other words
        // letter, row of the picture, from and to in a row pushed upright, the letters' top and bottom in that row
        static readonly int[][] Letters = {
            new int[] { 'M', 0, 7, 49, 25, 59 }, new int[] { 'U', 0, 54, 85, 25, 59 }, new int[] { 'S', 0, 92, 118, 25, 59 }, new int[] { 'O', 0, 121, 157, 25, 59 },
            new int[] { 'D', 0, 297, 332, 25, 59 }, new int[] { 'E', 0, 336, 364, 25, 59 }, new int[] { 'F', 1, 37, 63, 25, 59 }, new int[] { 'R', 1, 67, 99, 25, 59 },
            new int[] { 'V', 2, 2, 32, 25, 59 }, new int[] { 'I', 4, 115, 124, 25, 59 }, new int[] { 'T', 4, 129, 159, 25, 59 }, new int[] { 'P', 6, 125, 154, 25, 59 },
            new int[] { 'N', 6, 251, 282, 25, 59 }, new int[] { 'C', 7, 49, 81, 25, 59 }, new int[] { 'L', 8, 6, 31, 31, 60 }, new int[] { 'A', 5, 336, 363, 28, 58 },
            new int[] { 'G', 8, 225, 256, 31, 60 }, new int[] { 'X', 10, 8, 38, 29, 60 }, new int[] { 'Y', 5, 101, 124, 28, 58 }, new int[] { 'H', 3, 34, 59, 31, 57 } };
        const double Slant = 0.19;
        const int Cap = 35, Around = 9;  // how high the letters are, and the room for the dark line around them

        // How bright and which colour the sheet is between its dots; nothing where it is only the dark line
        double At(double x, double y, double[] rgb)
        {
            int x0 = (int)Math.Floor(x), y0 = (int)Math.Floor(y);
            double all = 0;
            rgb[0] = rgb[1] = rgb[2] = 0;
            for (int k = 0; k < 4; ++k)
            {
                int px = x0 + (k & 1), py = y0 + (k >> 1);
                if (px < 0 || py < 0 || px >= words.W || py >= words.H) continue;
                double part = ((k & 1) == 1 ? x - x0 : 1 - x + x0) * (k > 1 ? y - y0 : 1 - y + y0);
                int i = 4 * (py * words.W + px);
                if (words.P[i + 3] < 128) continue;
                double a = Math.Max(0, Math.Min(1, (Math.Max(words.P[i], Math.Max(words.P[i + 1], words.P[i + 2])) - 75) / 60.0)) * part;
                for (int c = 0; c < 3; ++c) rgb[c] += words.P[i + c] * a;
                all += a;
            }
            if (all > 0) for (int c = 0; c < 3; ++c) rgb[c] /= all;
            return all;
        }

        // A word of capital letters (no B, J, K, Q, W or Z: the menu has none), in the menu's own colours times `red`, `green`, `blue`
        public BitmapSource Word(string text, double red, double green, double blue)
        {
            List<KeyValuePair<int[], double>> places = new List<KeyValuePair<int[], double>>();
            double x = Around;
            char last = ' ';
            foreach (char c in text)
            {
                if (c == ' ') { x += 13; last = c; continue; }
                int[] l = Array.Find(Letters, delegate(int[] v) { return v[0] == c; });
                if (l == null) throw new ArgumentException(text);
                string pair = "" + last + c;
                if (pair == "AY" || pair == "LY" || pair == "LT" || pair == "TA" || pair == "AV" || pair == "RT" || pair == "AT" || pair == "FA") x -= 5;
                places.Add(new KeyValuePair<int[], double>(l, x));
                x += (l[3] - l[2]) * (double)Cap / (l[5] - l[4] + 1) + 5;
                last = c;
            }
            int lean = (int)Math.Ceiling(Cap * Slant), w = (int)Math.Ceiling(x) + lean + Around, h = Cap + 2 * Around;
            double[] fill = new double[w * h], rgb = new double[3];
            byte[] colour = new byte[w * h * 3];
            foreach (KeyValuePair<int[], double> p in places)
            {
                int[] l = p.Key;
                double size = (double)Cap / (l[5] - l[4] + 1);
                for (int y = -2; y < Cap + 2; ++y)
                    for (int tx = 0; tx < w; ++tx)
                    {
                        double u = tx - p.Value - (Cap - y) * Slant;  // the rows lean: one further up stands further right
                        if (u < -2 || u > (l[3] - l[2]) * size + 1) continue;
                        double sy = l[4] + (y + 0.5) / size - 0.5, su = l[2] + (u + 0.5) / size - 0.5, a = At(su + (79 - sy) * Slant, l[1] * 80 + sy, rgb);
                        int i = (y + Around) * w + tx;
                        if (a <= fill[i]) continue;
                        fill[i] = a;
                        for (int c = 0; c < 3; ++c) colour[3 * i + c] = (byte)Math.Min(255, rgb[c] * (c == 0 ? blue : c == 1 ? green : red));
                    }
            }
            Sheet s = new Sheet(w, h);
            for (int y = 0; y < h; ++y)
                for (int c = 0; c < w; ++c)
                {
                    int i = y * w + c;
                    double near = 99, shade = 99;
                    for (int dy = -7; dy <= 7; ++dy)
                        for (int dx = -7; dx <= 7; ++dx)
                        {
                            int px = c + dx, py = y + dy;
                            if (px < 0 || py < 0 || px >= w || py >= h || fill[py * w + px] < 0.5) continue;
                            near = Math.Min(near, Math.Sqrt(dx * dx + dy * dy));
                            shade = Math.Min(shade, Math.Sqrt((dx + 2) * (dx + 2) + (dy + 2) * (dy + 2)));  // its shadow, to the lower right
                        }
                    double line = Math.Max(0, Math.Min(1, 3.9 - near)), dark = Math.Max(line, 0.55 * Math.Max(0, Math.Min(1, (6.5 - shade) / 4)));
                    double f = fill[i];
                    s.P[4 * i + 3] = (byte)(255 * Math.Max(f, dark));
                    for (int k = 0; k < 3; ++k) s.P[4 * i + k] = (byte)(colour[3 * i + k] * f + (k == 1 ? 46 : 42) * line * (1 - f));
                }
            return s.Picture();
        }

        // ---- the game's own font (0x300980: 96 letters of 16 x 20 dots; their widths at 0x300600), as a font Windows can use
        void Font(byte[] program, string folder)
        {
            int table = BitConverter.ToInt32(program, 28), move = BitConverter.ToInt32(program, table + 4) - BitConverter.ToInt32(program, table + 8);
            List<byte[]> shapes = new List<byte[]>();
            int[] wide = new int[97];
            wide[0] = 600;
            shapes.Add(new byte[0]);
            for (int n = 0; n < 96; ++n)
            {
                wide[n + 1] = (BitConverter.ToInt32(program, 0x300600 + move + 4 * (n == '\\' - ' ' ? '/' - ' ' : n)) + 1) * 100;
                double[,] v = new double[18, 22];
                for (int y = 0; y < 20; ++y)
                    for (int x = 0; x < 16; ++x)
                    {
                        bool back = n == '\\' - ' ';  // the game has another sign there; folders need this one, which is its / the other way round
                        int from = back ? '/' - ' ' : n, at = back ? BitConverter.ToInt32(program, 0x300600 + move + 4 * from) - x : x;
                        v[x + 1, y + 1] = at < 0 || at > 15 ? 0 : program[0x300980 + move + from * 0xA0 + y * 8 + at / 2] >> (at & 1) * 4 & 15;
                    }
                shapes.Add(TrueType.Outline(v));
            }
            Directory.CreateDirectory(folder);
            string file = Path.Combine(folder, "dw4.ttf");
            byte[] font = TrueType.Make(shapes, wide);
            if (!System.IO.File.Exists(file) || new FileInfo(file).Length != font.Length) System.IO.File.WriteAllBytes(file, font);
            FontFolder = folder;
            string icon = Path.Combine(folder, "dw4.ico");
            if (System.IO.File.Exists(icon)) return;
            // an .ico with one .png in it, 256 x 256
            DrawingVisual d = new DrawingVisual();
            RenderOptions.SetBitmapScalingMode(d, BitmapScalingMode.HighQuality);
            using (DrawingContext c = d.RenderOpen()) c.DrawImage(Icon, new Rect(0, 0, 256, 256));
            RenderTargetBitmap map = new RenderTargetBitmap(256, 256, 96, 96, PixelFormats.Pbgra32);
            map.Render(d);
            PngBitmapEncoder png = new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(map));
            MemoryStream m = new MemoryStream();
            png.Save(m);
            using (BinaryWriter w = new BinaryWriter(System.IO.File.Create(icon)))
            {
                w.Write(new byte[] { 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 0, 32, 0 });
                w.Write((int)m.Length); w.Write(22); w.Write(m.ToArray());
            }
        }

        // ---- the fire behind the menu: a small movie of whole pictures (MPEG-2 as the console's IPU reads it)
        void Movie(byte[] b, int at)
        {
            if (b[at] != 'i' || b[at + 1] != 'p' || b[at + 2] != 'u') throw new InvalidDataException("movie");
            FireWide = BitConverter.ToUInt16(b, at + 8);
            FireHigh = BitConverter.ToUInt16(b, at + 10);
            byte[][] all = new byte[BitConverter.ToInt32(b, at + 12)][];
            Parallel.For(0, all.Length, new ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2) },
                delegate(int n) { all[n] = new Frame(b, at + BitConverter.ToInt32(b, at + 16 + 8 * n), FireWide, FireHigh).Out; });
            Fire = all;
        }
    }

    // One picture of the movie. The tables were adapted from Play! (BSD-2-Clause), see ps2-native-recomp/runtime/src/ipu/NOTICE
    class Frame
    {
        static readonly int[] Luma = {
            0,2,1, 1,2,2, 4,3,0, 5,3,3, 6,3,4, 14,4,5, 30,5,6, 62,6,7, 126,7,8, 254,8,9, 510,9,10, 511,9,11 };
        static readonly int[] Chroma = {
            0,2,0, 1,2,1, 2,2,2, 6,3,3, 14,4,4, 30,5,5, 62,6,6, 126,7,7, 254,8,8, 510,9,9, 1022,10,10, 1023,10,11 };
        static readonly int[] Dct0 = {
            3,2,0,1, 3,3,1,1, 4,4,0,2, 5,4,2,1, 5,5,0,3, 7,5,3,1, 6,5,4,1, 6,6,1,2, 7,6,5,1, 5,6,6,1, 4,6,7,1, 1,6,255,0, 6,7,0,4, 4,7,2,2, 7,7,8,1, 5,7,9,1, 
            38,8,0,5, 33,8,0,6, 37,8,1,3, 36,8,3,2, 39,8,10,1, 35,8,11,1, 34,8,12,1, 32,8,13,1, 10,10,0,7, 12,10,1,4, 11,10,2,3, 15,10,4,2, 9,10,5,2, 14,10,14,1, 
            13,10,15,1, 8,10,16,1, 29,12,0,8, 24,12,0,9, 19,12,0,10, 16,12,0,11, 27,12,1,5, 20,12,2,4, 28,12,3,3, 18,12,4,3, 30,12,6,2, 21,12,7,2, 17,12,8,2, 
            31,12,17,1, 26,12,18,1, 25,12,19,1, 23,12,20,1, 22,12,21,1, 26,13,0,12, 25,13,0,13, 24,13,0,14, 23,13,0,15, 22,13,1,6, 21,13,1,7, 20,13,2,5, 
            19,13,3,4, 18,13,5,3, 17,13,9,2, 16,13,10,2, 31,13,22,1, 30,13,23,1, 29,13,24,1, 28,13,25,1, 27,13,26,1, 31,14,0,16, 30,14,0,17, 29,14,0,18, 
            28,14,0,19, 27,14,0,20, 26,14,0,21, 25,14,0,22, 24,14,0,23, 23,14,0,24, 22,14,0,25, 21,14,0,26, 20,14,0,27, 19,14,0,28, 18,14,0,29, 17,14,0,30, 
            16,14,0,31, 24,15,0,32, 23,15,0,33, 22,15,0,34, 21,15,0,35, 20,15,0,36, 19,15,0,37, 18,15,0,38, 17,15,0,39, 16,15,0,40, 31,15,1,8, 30,15,1,9, 
            29,15,1,10, 28,15,1,11, 27,15,1,12, 26,15,1,13, 25,15,1,14, 19,16,1,15, 18,16,1,16, 17,16,1,17, 16,16,1,18, 20,16,6,3, 26,16,11,2, 25,16,12,2, 
            24,16,13,2, 23,16,14,2, 22,16,15,2, 21,16,16,2, 31,16,27,1, 30,16,28,1, 29,16,29,1, 28,16,30,1, 27,16,31,1 };
        static readonly int[] Dct1 = {
            2,2,0,1, 2,3,1,1, 6,3,0,2, 7,4,0,3, 5,5,2,1, 7,5,3,1, 6,5,1,2, 28,5,0,4, 29,5,0,5, 6,6,4,1, 7,6,5,1, 5,6,0,6, 4,6,0,7, 1,6,255,0, 121,7,1,3, 
            122,7,10,1, 7,7,2,2, 5,7,8,1, 120,7,9,1, 6,7,6,1, 4,7,7,1, 123,7,0,8, 124,7,0,9, 38,8,3,2, 33,8,11,1, 37,8,12,1, 36,8,13,1, 39,8,1,4, 252,8,2,3, 
            253,8,4,2, 250,8,0,12, 251,8,0,13, 254,8,0,14, 255,8,0,15, 35,8,0,10, 34,8,0,11, 32,8,1,5, 4,9,5,2, 5,9,14,1, 7,9,15,1, 13,10,16,1, 12,10,2,4, 
            28,12,3,3, 18,12,4,3, 30,12,6,2, 21,12,7,2, 17,12,8,2, 31,12,17,1, 26,12,18,1, 25,12,19,1, 23,12,20,1, 22,12,21,1, 22,13,1,6, 21,13,1,7, 20,13,2,5, 
            19,13,3,4, 18,13,5,3, 17,13,9,2, 16,13,10,2, 31,13,22,1, 30,13,23,1, 29,13,24,1, 28,13,25,1, 27,13,26,1, 31,14,0,16, 30,14,0,17, 29,14,0,18, 
            28,14,0,19, 27,14,0,20, 26,14,0,21, 25,14,0,22, 24,14,0,23, 23,14,0,24, 22,14,0,25, 21,14,0,26, 20,14,0,27, 19,14,0,28, 18,14,0,29, 17,14,0,30, 
            16,14,0,31, 24,15,0,32, 23,15,0,33, 22,15,0,34, 21,15,0,35, 20,15,0,36, 19,15,0,37, 18,15,0,38, 17,15,0,39, 16,15,0,40, 31,15,1,8, 30,15,1,9, 
            29,15,1,10, 28,15,1,11, 27,15,1,12, 26,15,1,13, 25,15,1,14, 19,16,1,15, 18,16,1,16, 17,16,1,17, 16,16,1,18, 20,16,6,3, 26,16,11,2, 25,16,12,2, 
            24,16,13,2, 23,16,14,2, 22,16,15,2, 21,16,16,2, 31,16,27,1, 30,16,28,1, 29,16,29,1, 28,16,30,1, 27,16,31,1 };
        static readonly byte[] Zigzag = {
            0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 
            29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };
        static readonly byte[] Alternate = {
            0, 8, 16, 24, 1, 9, 2, 10, 17, 25, 32, 40, 48, 56, 57, 49, 41, 33, 26, 18, 3, 11, 4, 12, 19, 27, 34, 42, 50, 58, 35, 43, 51, 59, 20, 28, 5, 13, 6, 14, 
            21, 29, 36, 44, 52, 60, 37, 45, 53, 61, 22, 30, 7, 15, 23, 31, 38, 46, 54, 62, 39, 47, 55, 63 };
        static readonly byte[] Weights = { 8, 16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
            22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83 };
        static readonly byte[] Steps = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40, 44, 48, 52, 56, 64, 72, 80, 88, 96, 104, 112 };
        static readonly int[] LumaAt = Look(Luma, 3), ChromaAt = Look(Chroma, 3), Dct0At = Look(Dct0, 4), Dct1At = Look(Dct1, 4);
        static readonly float[] Cosine = Cosines();

        static int[] Look(int[] table, int each)
        {
            int[] at = new int[65536];
            for (int i = 0; i < at.Length; ++i) at[i] = -1;
            for (int i = 0; i < table.Length; i += each)
                for (int k = table[i] << 16 - table[i + 1]; k < table[i] + 1 << 16 - table[i + 1]; ++k) at[k] = i;
            return at;
        }
        static float[] Cosines()
        {
            float[] c = new float[64];
            for (int x = 0; x < 8; ++x) for (int u = 0; u < 8; ++u) c[x * 8 + u] = (float)(Math.Cos((2 * x + 1) * u * Math.PI / 16) * (u == 0 ? Math.Sqrt(0.125) : 0.5));
            return c;
        }

        readonly byte[] b;
        long bit;
        readonly int[] dc = new int[3];
        public readonly byte[] Out;

        int Peek16()
        {
            int at = (int)(bit >> 3);
            int v = (at < b.Length ? b[at] << 16 : 0) | (at + 1 < b.Length ? b[at + 1] << 8 : 0) | (at + 2 < b.Length ? b[at + 2] : 0);
            return v >> 8 - (int)(bit & 7) & 0xFFFF;
        }
        int Get(int n) { int v = Peek16() >> 16 - n; bit += n; return v; }

        public Frame(byte[] data, int at, int wide, int high)
        {
            b = data;
            bit = at * 8L;
            Out = new byte[wide * high * 4];
            int flags = Get(8), scale = 0;
            byte[] scan = (flags & 0x10) != 0 ? Alternate : Zigzag;
            bool one = (flags & 0x20) != 0, uneven = (flags & 0x40) != 0;
            for (int c = 0; c < 3; ++c) dc[c] = 128 << (flags & 3);
            float[][] blocks = new float[6][];
            for (int k = 0; k < 6; ++k) blocks[k] = new float[64];
            float[] f = new float[64], half = new float[64];
            for (int n = 0; n < (wide / 16) * (high / 16); ++n)
            {
                if (n > 0) Get(1);              // the next one
                bool newScale = Get(1) == 0;
                if (newScale) Get(1);
                bool field = (flags & 4) != 0 && Get(1) == 1;
                if (newScale) scale = Get(5);
                for (int k = 0; k < 6; ++k) Block(blocks[k], f, half, k < 4 ? 0 : k - 3, flags & 3, one, uneven ? Steps[scale] : scale * 2, scan);
                int left = n % (wide / 16) * 16, top = n / (wide / 16) * 16;
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 16; ++x)
                    {
                        int row = field ? (y & 1) * 8 + y / 2 : y, c = y / 2 * 8 + x / 2, to = ((top + y) * wide + left + x) * 4;
                        float l = 1.164f * (blocks[(row >> 3) * 2 + (x >> 3)][(row & 7) * 8 + (x & 7)] - 16), u = blocks[4][c] - 128, v = blocks[5][c] - 128;
                        Out[to] = Byte(l + 2.018f * u); Out[to + 1] = Byte(l - 0.391f * u - 0.813f * v); Out[to + 2] = Byte(l + 1.596f * v); Out[to + 3] = 255;
                    }
            }
        }
        static byte Byte(float v) { return v <= 0 ? (byte)0 : v >= 255 ? (byte)255 : (byte)(v + 0.5f); }

        void Block(float[] o, float[] f, float[] half, int channel, int precision, bool one, int step, byte[] scan)
        {
            Array.Clear(f, 0, 64);
            int[] table = channel > 0 ? Chroma : Luma, dct = one ? Dct1 : Dct0, look = one ? Dct1At : Dct0At;
            int e = (channel > 0 ? ChromaAt : LumaAt)[Peek16()];
            if (e < 0) throw new InvalidDataException("movie");
            bit += table[e + 1];
            int size = table[e + 2] & 0xFFFF;
            if (size > 0) { int v = Get(size); dc[channel] += v < 1 << size - 1 ? v + 1 - (1 << size) : v; }
            f[0] = dc[channel] * (8 >> precision);
            for (int k = 1; ; )
            {
                int p = Peek16();
                if (one ? p >> 12 == 6 : p >> 14 == 2) { bit += one ? 4 : 2; break; }
                e = look[p];
                if (e < 0) throw new InvalidDataException("movie");
                bit += dct[e + 1];
                int run = dct[e + 2], level;
                if (run == 255) { run = Get(6); level = Get(12); if (level > 2047) level -= 4096; }
                else level = Get(1) == 1 ? -dct[e + 3] : dct[e + 3];
                k += run;
                if (k > 63) throw new InvalidDataException("movie");
                int at = scan[k++];
                f[at] = level * Weights[at] * step * 2 / 32;
            }
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                {
                    float s = 0;
                    for (int u = 0; u < 8; ++u) s += f[y * 8 + u] * Cosine[x * 8 + u];
                    half[y * 8 + x] = s;
                }
            for (int x = 0; x < 8; ++x)
                for (int y = 0; y < 8; ++y)
                {
                    float s = 0;
                    for (int u = 0; u < 8; ++u) s += half[u * 8 + x] * Cosine[y * 8 + u];
                    o[y * 8 + x] = s;
                }
        }
    }

    // A small font file out of drawn letters
    static class TrueType
    {
        const int Base = 16;  // the row of the dots the letters stand on

        static void Put(List<byte> o, params int[] v) { foreach (int k in v) { o.Add((byte)(k >> 8)); o.Add((byte)k); } }
        static void Put4(List<byte> o, uint v) { o.Add((byte)(v >> 24)); o.Add((byte)(v >> 16)); o.Add((byte)(v >> 8)); o.Add((byte)v); }

        // The edge of a letter where its dots are half as bright as they can be, 100 units a dot. Every corner found is a control point, so the line between them is round
        public static byte[] Outline(double[,] v)
        {
            const double Half = 1.6;  // they have four steps, 0 to 3
            int w = v.GetLength(0) - 1, h = v.GetLength(1) - 1;
            // each square between four dots: from which side to which the edge goes, the letter on its right (0 above, 1 right, 2 below, 3 left)
            Dictionary<int, int> next = new Dictionary<int, int>();
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    int c = (v[x, y] > Half ? 1 : 0) | (v[x + 1, y] > Half ? 2 : 0) | (v[x + 1, y + 1] > Half ? 4 : 0) | (v[x, y + 1] > Half ? 8 : 0);
                    int[] s = Sides[c];
                    for (int k = 0; k < s.Length; k += 2) next[Edge(x, y, s[k])] = Edge(x, y, s[k + 1]);
                }
            List<List<int[]>> all = new List<List<int[]>>();
            while (next.Count > 0)
            {
                int first = -1;
                foreach (int k in next.Keys) { first = k; break; }
                List<int[]> line = new List<int[]>();
                for (int e = first; next.ContainsKey(e); )
                {
                    int x = e / 2 % 64, y = e / 128;
                    bool down = (e & 1) == 1;  // an edge between a dot and the one below it, else the one beside it
                    double a = v[x, y], b = down ? v[x, y + 1] : v[x + 1, y], t = (Half - a) / (b - a);
                    double px = (x - 0.5 + (down ? 0 : t)) * 100, py = (y - 0.5 + (down ? t : 0)) * 100;
                    line.Add(new int[] { (int)Math.Round(px), (int)Math.Round(Base * 100 - py) });
                    int to = next[e];
                    next.Remove(e);
                    e = to;
                }
                if (line.Count > 2) all.Add(line);
            }
            if (all.Count == 0) return new byte[0];
            int x0 = 9999, x1 = -9999, y0 = 9999, y1 = -9999, n = 0;
            foreach (List<int[]> l in all) foreach (int[] p in l) { x0 = Math.Min(x0, p[0]); x1 = Math.Max(x1, p[0]); y0 = Math.Min(y0, p[1]); y1 = Math.Max(y1, p[1]); }
            List<byte> o = new List<byte>();
            Put(o, all.Count, x0, y0, x1, y1);
            foreach (List<int[]> l in all) { n += l.Count; Put(o, n - 1); }
            Put(o, 0);
            for (int i = 0; i < n; ++i) o.Add(0);
            for (int c = 0; c < 2; ++c)
            {
                int last = 0;
                foreach (List<int[]> l in all) foreach (int[] p in l) { Put(o, p[c] - last); last = p[c]; }
            }
            while (o.Count % 4 != 0) o.Add(0);
            return o.ToArray();
        }
        static int Edge(int x, int y, int side) { return ((side == 2 ? y + 1 : y) * 64 + (side == 1 ? x + 1 : x)) * 2 + (side & 1); }
        static readonly int[][] Sides = { new int[0], new int[] { 0, 3 }, new int[] { 1, 0 }, new int[] { 1, 3 }, new int[] { 2, 1 }, new int[] { 0, 3, 2, 1 }, new int[] { 2, 0 }, new int[] { 2, 3 },
            new int[] { 3, 2 }, new int[] { 0, 2 }, new int[] { 1, 0, 3, 2 }, new int[] { 1, 2 }, new int[] { 3, 1 }, new int[] { 0, 1 }, new int[] { 3, 0 }, new int[0] };

        static uint Sum(List<byte> t)
        {
            uint s = 0;
            for (int i = 0; i < t.Count; i += 4) for (int k = 0; k < 4; ++k) s += (uint)(i + k < t.Count ? t[i + k] : 0) << 24 - 8 * k;
            return s;
        }

        public static byte[] Make(List<byte[]> shapes, int[] wide)
        {
            const string Name = "DW4";
            int n = shapes.Count;
            SortedDictionary<string, List<byte>> t = new SortedDictionary<string, List<byte>>(StringComparer.Ordinal);
            foreach (string k in new string[] { "OS/2", "cmap", "glyf", "head", "hhea", "hmtx", "loca", "maxp", "name", "post" }) t[k] = new List<byte>();
            foreach (byte[] s in shapes) { Put4(t["loca"], (uint)t["glyf"].Count); t["glyf"].AddRange(s); }
            Put4(t["loca"], (uint)t["glyf"].Count);
            for (int i = 0; i < n; ++i) Put(t["hmtx"], wide[i], shapes[i].Length > 0 ? (short)(shapes[i][2] << 8 | shapes[i][3]) : 0);
            List<byte> o = t["head"];
            Put4(o, 0x10000); Put4(o, 0x10000); Put4(o, 0); Put4(o, 0x5F0F3CF5); Put(o, 3, 2000); Put4(o, 0); Put4(o, 0); Put4(o, 0); Put4(o, 0);
            Put(o, -100, -400, 1700, 1700, 0, 8, 2, 1, 0);
            o = t["hhea"];
            Put4(o, 0x10000); Put(o, 1700, -500, 0, 1700, -100, -100, 1700, 1, 0, 0, 0, 0, 0, 0, 0, n);
            o = t["maxp"];
            Put4(o, 0x10000); Put(o, n, 400, 12, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0);
            o = t["OS/2"];
            Put(o, 3, 1100, 400, 5, 0, 1300, 1200, 0, 300, 1300, 1200, 0, 900, 100, 600, 0);
            for (int i = 0; i < 10; ++i) o.Add(0);
            Put4(o, 1); Put4(o, 0); Put4(o, 0); Put4(o, 0);
            foreach (char c in "DW4 ") o.Add((byte)c);
            Put(o, 0x40, 0x20, 0x7F, 1700, -500, 0, 1700, 500); Put4(o, 1); Put4(o, 0); Put(o, 1100, 1500, 0, 32, 1);
            o = t["post"];
            Put4(o, 0x30000); Put4(o, 0); Put(o, -200, 100); for (int i = 0; i < 5; ++i) Put4(o, 0);
            o = t["cmap"];
            Put(o, 0, 1, 3, 1); Put4(o, 12);
            Put(o, 4, 32, 0, 4, 4, 1, 0, 0x7F, 0xFFFF, 0, 0x20, 0xFFFF, 1 - 0x20, 1, 0, 0);
            string[] says = { null, Name, "Regular", Name, Name, "1", Name };
            o = t["name"];
            List<byte> text = new List<byte>();
            Put(o, 0, 6, 6 + 6 * 12);
            for (int i = 1; i < 7; ++i) { Put(o, 3, 1, 0x409, i, says[i].Length * 2, text.Count); foreach (char c in says[i]) Put(text, c); }
            o.AddRange(text);

            List<byte> file = new List<byte>(), body = new List<byte>();
            Put4(file, 0x10000); Put(file, t.Count, 128, 3, t.Count * 16 - 128);
            int head = 0;
            foreach (KeyValuePair<string, List<byte>> k in t)
            {
                int at = 12 + 16 * t.Count + body.Count;
                if (k.Key == "head") head = at;
                foreach (char c in k.Key) file.Add((byte)c);
                Put4(file, Sum(k.Value)); Put4(file, (uint)at); Put4(file, (uint)k.Value.Count);
                body.AddRange(k.Value);
                while (body.Count % 4 != 0) body.Add(0);
            }
            file.AddRange(body);
            uint whole = 0xB1B0AFBA - Sum(file);
            for (int i = 0; i < 4; ++i) file[head + 8 + i] = (byte)(whole >> 24 - 8 * i);
            return file.ToArray();
        }
    }
}
