// Offline only. Run from the repository root with the Windows .NET Framework
// compiler. Rasterize labels in runs: the game shares 400 sprites per frame
// across scripts, so one draw call per character would truncate the menu.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

class HudAtlas {
    // White masks, tinted by the script. Icon cells are 48px with a 24-unit view box.
    static void DrawApex(Graphics g, StringFormat fmt) {
        g.SmoothingMode=SmoothingMode.AntiAlias;
        g.TranslateTransform(16,1880);
        g.FillPolygon(Brushes.White,new[]{new Point(0,6),new Point(14,6),new Point(22,29),
            new Point(40,6),new Point(55,6),new Point(28,41),new Point(14,41)});
        using(var mint=new SolidBrush(Color.FromArgb(84,223,198)))
            g.FillPolygon(mint,new[]{new Point(58,6),new Point(70,6),new Point(43,41),new Point(31,41)});
        using(var logo=new Font("Arial Black",39,FontStyle.Italic,GraphicsUnit.Pixel))
            g.DrawString("STANCE",logo,Brushes.White,79,-5,fmt);
        g.ResetTransform();
        using(var pen=new Pen(Color.White,1.8f)) {
            pen.LineJoin=LineJoin.Round;
            pen.StartCap=pen.EndCap=LineCap.Round;
            for(int i=0;i<14;i++){
                g.ResetTransform();
                g.TranslateTransform(48*i,1800);
                g.ScaleTransform(2,2);
                Action<int,int,int,int> line=(x,y,x2,y2)=>g.DrawLine(pen,x,y,x2,y2);
                switch(i) {
                    case 0: // Height
                        line(6,3,6,21);line(3,6,6,3);line(6,3,9,6);line(3,18,6,21);line(6,21,9,18);
                        line(14,5,21,5);line(14,19,21,19);line(18,5,18,19);line(14,10,20,8);line(14,14,20,12);break;
                    case 1:
                        line(2,20,22,20);line(6,17,11,4);line(11,4,16,5);line(16,5,11,19);
                        g.DrawArc(pen,6,4,15,16,-45,35);break;
                    case 2:
                        line(3,5,3,19);line(21,5,21,19);line(7,12,17,12);
                        line(7,12,10,9);line(7,12,10,15);line(17,12,14,9);line(17,12,14,15);break;
                    case 3:
                        g.DrawEllipse(pen,3,3,18,18);g.DrawEllipse(pen,7,7,10,10);line(5,19,19,5);break;
                    case 4:
                        line(3,5,21,5);line(3,19,21,19);g.DrawRectangle(pen,5,2,14,20);
                        line(9,6,9,18);line(15,6,15,18);break;
                    case 5: case 6:
                        line(5,5,19,5);line(12,5,12,19);line(5,19,19,19);
                        foreach(int y in new[]{3,15})foreach(int x in new[]{2,16})
                            g.FillRectangle(Brushes.White,x,y,6,7);
                        g.FillEllipse(Brushes.White,9,i==5?2:16,6,6);break;
                    case 7:
                        g.DrawArc(pen,3,3,18,18,-150,285);line(3,4,3,11);line(3,11,10,11);break;
                    case 8: case 9:
                        line(5,12,19,12);if(i==9)line(12,5,12,19);break;
                    case 10:
                        line(5,5,19,19);line(5,19,19,5);break;
                    case 11:
                        line(4,4,16,4);line(16,4,20,8);line(20,8,20,20);line(20,20,4,20);line(4,20,4,4);
                        g.DrawRectangle(pen,8,4,6,6);g.DrawRectangle(pen,8,14,8,6);break;
                    case 12:
                        line(2,9,14,9);g.DrawArc(pen,8,3,6,6,-160,250);
                        line(5,13,19,13);g.DrawArc(pen,16,7,6,6,-100,190);
                        line(3,17,11,17);g.DrawArc(pen,8,17,6,6,-90,260);break;
                    case 13: g.FillEllipse(Brushes.White,0,0,24,24);break;
                }
            }
        }
        g.ResetTransform();
        using(var path=new GraphicsPath()){
            path.AddArc(704,1800,32,32,180,90);path.AddArc(736,1800,32,32,270,90);
            path.AddArc(736,1832,32,32,0,90);path.AddArc(704,1832,32,32,90,90);
            path.CloseFigure();g.FillPath(Brushes.White,path);
        }
    }

    static void Main() {
        var labels = new SortedSet<string>(StringComparer.Ordinal);
        labels.Add("\u00B0");
        for (int c=32;c<=126;c++) labels.Add(((char)c).ToString());
        foreach (var file in new[]{"ui/vi_stance.luau","src/plugin.cpp","src/airfit_runtime.inl"}) {
            foreach (var line in File.ReadLines(file)) {
                if (!file.EndsWith(".luau") && !line.Contains("feedback")) continue;
                if (line.TrimStart().StartsWith("--") || line.Contains("vise.log(")) continue;
                foreach (Match m in Regex.Matches(line, "\"([^\"\\\\]+)\"")) {
                    var value=m.Groups[1].Value.Split('#')[0].Trim();
                    if (value.Length<2 || value.Length>42 || !Regex.IsMatch(value,@"^[ -~]+$") ||
                        value.Contains("_") || value.Contains("%d") || value.Contains("%."))
                        continue;
                    if (value.Contains(" ") || Regex.IsMatch(value,@"^[A-Z]")) labels.Add(value);
                }
            }
        }
        foreach(var label in new[]{"[ ]","[x]","[selected]","empty","deg","mm","Preset","VK","Ctrl+","Shift+","Alt+",
            "Moving: Preset","Stopped: Preset","Parked: Preset","Transition:","Total transition time:","STATIC / Preset",
            "Drift mode: ON","Drift mode: OFF","FRONT","REAR","RESET","ON","OFF","- empty"})labels.Add(label);
        for(int i=-200;i<=200;i+=10)labels.Add(i+" mm");
        const int W=2048,H=2048,Row=44;
        using(var image=new Bitmap(W,H,PixelFormat.Format32bppArgb))
        using(var g=Graphics.FromImage(image))
        using(var font=new Font("Segoe UI Semibold",32,FontStyle.Regular,GraphicsUnit.Pixel))
        using(var fmt=(StringFormat)StringFormat.GenericTypographic.Clone()) {
            g.TextRenderingHint=TextRenderingHint.AntiAliasGridFit;
            fmt.FormatFlags|=StringFormatFlags.MeasureTrailingSpaces|StringFormatFlags.NoClip;
            g.FillRectangle(Brushes.White,0,0,16,16);
            int x=20,y=4;
            var map=new StringBuilder("-- Generated by tools/HudAtlas.cs. Coordinates in the 2x atlas.\nreturn {\n");
            foreach(var text in labels) {
                var w=(int)Math.Ceiling(g.MeasureString(text,font,3000,fmt).Width);
                if(x+w+8>W){x=4;y+=Row+6;}
                if(y+Row>=1796 || w>W-12)throw new Exception("Atlas full: "+text);
                g.DrawString(text,font,Brushes.White,x+2,y,fmt);
                map.AppendFormat("    [\"{0}\"]={{{1},{2},{3}}},\n",text.Replace("\\","\\\\").Replace("\"","\\\""),x,y,w);
                x+=w+9;
            }
            map.Append("}\n");
            DrawApex(g,fmt);
            // Dedicated pointer sprite. Unlike four rotated lines, it has a
            // single hotspot and doesn't depend on the game's rotation axes.
            g.TranslateTransform(4,1976);
            g.SmoothingMode=System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            var arrow=new[]{new Point(4,4),new Point(4,48),new Point(15,38),
                new Point(24,59),new Point(33,55),new Point(24,35),new Point(42,35)};
            g.FillPolygon(Brushes.White,arrow);
            using(var pen=new Pen(Color.FromArgb(10,18,28),3.2f)){
                pen.LineJoin=System.Drawing.Drawing2D.LineJoin.Round;
                g.DrawPolygon(pen,arrow);
            }
            Directory.CreateDirectory("ui/lib");
            File.WriteAllText("ui/lib/vi_stance_font.luau",map.ToString(),new UTF8Encoding(false));
            image.Save("ui/lib/vi_stance_font.png",ImageFormat.Png);
            Console.WriteLine("{0} text runs, {1}px high",labels.Count,y+Row);
        }
    }
}
