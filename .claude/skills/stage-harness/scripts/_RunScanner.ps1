# Shared helper (dot-source it): compiles a small C# scanner that reads text files in FULL, line by line,
# without keeping the file in memory (traces reach 700+ MB). Used by Get-RunSummary.ps1 and Update-KnownEvents.ps1.
# Read-only. PowerShell 5.1 / .NET Framework C# 5.
if (-not ('StageHarness.FileScan' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace StageHarness {
    public class FileScanResult {
        public string Path;
        public long Bytes;
        public long Lines;
        public Dictionary<string, int> Events = new Dictionary<string, int>();
        public int StatusError;
        public List<string> TraceEnd = new List<string>();
        public List<string> LoggerShutdown = new List<string>();
    }

    public static class FileScan {
        // Reads the whole file. When text==false the bytes are only streamed (counted), not parsed.
        public static FileScanResult Scan(string path, bool text) {
            FileScanResult r = new FileScanResult();
            r.Path = path;
            using (FileStream fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite, 1 << 20)) {
                if (!text) {
                    byte[] buf = new byte[1 << 20];
                    int n;
                    while ((n = fs.Read(buf, 0, buf.Length)) > 0) r.Bytes += n;
                    return r;
                }
                // Latin1: 1 byte = 1 char, never fails on odd bytes, and char count == byte count.
                using (StreamReader sr = new StreamReader(fs, Encoding.GetEncoding(28591), false, 1 << 20)) {
                    string line;
                    while ((line = sr.ReadLine()) != null) {
                        r.Lines++;
                        int pos = 0;
                        while (true) {
                            int i = line.IndexOf("event=", pos, StringComparison.Ordinal);
                            if (i < 0) break;
                            int s = i + 6, e = s;
                            while (e < line.Length) {
                                char c = line[e];
                                if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') e++; else break;
                            }
                            if (e > s) {
                                string name = line.Substring(s, e - s);
                                int cnt;
                                r.Events.TryGetValue(name, out cnt);
                                r.Events[name] = cnt + 1;
                                if (name == "trace_end") r.TraceEnd.Add(line);
                                else if (name == "logger_shutdown") r.LoggerShutdown.Add(line);
                            }
                            pos = (e > i + 6) ? e : i + 6;
                        }
                        int k = 0;
                        while (true) {
                            int j = line.IndexOf("status=error", k, StringComparison.Ordinal);
                            if (j < 0) break;
                            int after = j + 12;
                            char ac = after < line.Length ? line[after] : ' ';
                            bool word = (ac >= 'a' && ac <= 'z') || (ac >= 'A' && ac <= 'Z') || (ac >= '0' && ac <= '9') || ac == '_';
                            if (!word) r.StatusError++;
                            k = j + 12;
                        }
                    }
                    r.Bytes = fs.Length;
                }
            }
            return r;
        }
    }
}
'@
}
