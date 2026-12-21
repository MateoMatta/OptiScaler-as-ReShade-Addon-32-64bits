# Shared helper (dot-source it): C# line scanner for events-schema.json (learn field types / validate lines). Read-only.
# Used by Update-EventsSchema.ps1 (learn) and Test-LogSchema.ps1 (validate). PowerShell 5.1 / .NET Framework C# 5.
# Value classes: int, float, hex (0x.. or >=8 hex digits with a letter), word (anything else), empty (no value, matches any type).
# Schema types accept: int<-int ; float<-int,float ; hex<-int,hex ; word<-everything.
if (-not ('StageHarness.SchemaScan' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace StageHarness {
    public class KeyStat { public long Count; public int Mask; }
    public class EventStat { public long Count; public Dictionary<string, KeyStat> Keys = new Dictionary<string, KeyStat>(); }
    public class SchemaField { public bool Required; public string Type; }
    public class SchemaEvent { public bool Observed; public Dictionary<string, SchemaField> Fields = new Dictionary<string, SchemaField>(); }
    public class Issue { public string Kind; public string Event; public string Key; public long Count; public string Example; }

    public static class SchemaScan {
        public const int INT = 1, FLOAT = 2, HEX = 4, WORD = 8;

        static bool IsDigit(char c) { return c >= '0' && c <= '9'; }
        static bool IsHexChar(char c) { return IsDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

        // returns 0 for empty, else INT/FLOAT/HEX/WORD
        public static int Classify(string v) {
            int n = v.Length;
            if (n == 0) return 0;
            int i = 0;
            if (v[0] == '-' || v[0] == '+') i = 1;
            if (n >= 6 && i == 0) {
                // pointers / hashes first: all hex chars with at least one letter (e.g. 0000016E42526160 would otherwise look like 16e42526160 = float)
                bool allHex = true; bool anyLetter = false;
                for (int q = 0; q < n; q++) { if (!IsHexChar(v[q])) { allHex = false; break; } if (!IsDigit(v[q])) anyLetter = true; }
                if (allHex && anyLetter) return HEX;
            }
            if (i < n) {
                int j = i; while (j < n && IsDigit(v[j])) j++;
                if (j == n) return INT;
                // float: digits [. digits] [e[+-]digits]  or  .digits
                int k = i; int digits = 0;
                while (k < n && IsDigit(v[k])) { k++; digits++; }
                if (k < n && v[k] == '.') { k++; while (k < n && IsDigit(v[k])) { k++; digits++; } }
                if (digits > 0 && k < n && (v[k] == 'e' || v[k] == 'E')) {
                    int m = k + 1; if (m < n && (v[m] == '-' || v[m] == '+')) m++;
                    int ed = 0; while (m < n && IsDigit(v[m])) { m++; ed++; }
                    if (ed > 0) k = m; else k = -1;
                }
                if (digits > 0 && k == n) return FLOAT;
            }
            if (n > 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) {
                bool ok = true; for (int q = 2; q < n; q++) if (!IsHexChar(v[q])) { ok = false; break; }
                if (ok) return HEX;
            }
            if (n >= 8) {
                bool ok2 = true; bool letter = false;
                for (int q = 0; q < n; q++) { if (!IsHexChar(v[q])) { ok2 = false; break; } if (!IsDigit(v[q])) letter = true; }
                if (ok2 && letter) return HEX;
            }
            return WORD;
        }

        public static string TypeFromMask(int mask) {
            if ((mask & WORD) != 0) return "word";
            if ((mask & HEX) != 0) return ((mask & FLOAT) != 0) ? "word" : "hex";
            if ((mask & FLOAT) != 0) return "float";
            if ((mask & INT) != 0) return "int";
            return "any";
        }

        public static bool Accepts(string type, int cls) {
            if (cls == 0) return true;
            switch (type) {
                case "int": return cls == INT;
                case "float": return cls == INT || cls == FLOAT;
                case "hex": return cls == INT || cls == HEX;
                default: return true; // word / any
            }
        }

        // Parses the key=value tokens that follow the first "event=" of the line. Returns event name or null.
        public static string ParseLine(string line, List<string> keys, List<string> values) {
            int i = line.IndexOf("event=", StringComparison.Ordinal);
            if (i < 0) return null;
            if (i > 0) { char p = line[i - 1]; if (!(p == ' ' || p == '\t' || p == ']' || p == '[')) { /* embedded in a word: still an event token */ } }
            int s = i + 6, e = s;
            while (e < line.Length) {
                char c = line[e];
                if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') e++; else break;
            }
            if (e == s) return null;
            string name = line.Substring(s, e - s);
            int pos = e;
            int len = line.Length;
            while (pos < len) {
                while (pos < len && (line[pos] == ' ' || line[pos] == '\t')) pos++;
                int ts = pos;
                while (pos < len && line[pos] != ' ' && line[pos] != '\t') pos++;
                if (pos == ts) break;
                int eq = -1;
                for (int q = ts; q < pos; q++) { char c = line[q]; if (c == '=') { eq = q; break; } if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) break; }
                if (eq <= ts) continue;
                keys.Add(line.Substring(ts, eq - ts));
                values.Add(line.Substring(eq + 1, pos - eq - 1));
            }
            return name;
        }

        public static long Learn(string path, Dictionary<string, EventStat> stats) {
            long lines = 0;
            List<string> keys = new List<string>(); List<string> vals = new List<string>();
            using (FileStream fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite, 1 << 20))
            using (StreamReader sr = new StreamReader(fs, Encoding.GetEncoding(28591), false, 1 << 20)) {
                string line;
                while ((line = sr.ReadLine()) != null) {
                    lines++;
                    if (line.IndexOf("event=", StringComparison.Ordinal) < 0) continue;
                    keys.Clear(); vals.Clear();
                    string name = ParseLine(line, keys, vals);
                    if (name == null) continue;
                    EventStat es;
                    if (!stats.TryGetValue(name, out es)) { es = new EventStat(); stats[name] = es; }
                    es.Count++;
                    HashSet<string> seen = new HashSet<string>();
                    for (int k = 0; k < keys.Count; k++) {
                        if (!seen.Add(keys[k])) continue;
                        KeyStat ks;
                        if (!es.Keys.TryGetValue(keys[k], out ks)) { ks = new KeyStat(); es.Keys[keys[k]] = ks; }
                        ks.Count++;
                        int cls = Classify(vals[k]);
                        if (cls != 0) ks.Mask |= cls;
                    }
                }
            }
            return lines;
        }

        static void AddIssue(Dictionary<string, Issue> issues, string kind, string ev, string key, string example) {
            string id = kind + "|" + ev + "|" + key;
            Issue it;
            if (!issues.TryGetValue(id, out it)) { it = new Issue(); it.Kind = kind; it.Event = ev; it.Key = key; it.Example = example; issues[id] = it; }
            it.Count++;
        }

        // Validates one file. Returns number of event lines checked; fills issues (aggregated by kind|event|key).
        public static long Validate(string path, string label, Dictionary<string, SchemaEvent> schema, Dictionary<string, Issue> issues, out long totalLines) {
            long checkedLines = 0; totalLines = 0;
            List<string> keys = new List<string>(); List<string> vals = new List<string>();
            using (FileStream fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite, 1 << 20))
            using (StreamReader sr = new StreamReader(fs, Encoding.GetEncoding(28591), false, 1 << 20)) {
                string line;
                while ((line = sr.ReadLine()) != null) {
                    totalLines++;
                    if (line.IndexOf("event=", StringComparison.Ordinal) < 0) continue;
                    keys.Clear(); vals.Clear();
                    string name = ParseLine(line, keys, vals);
                    if (name == null) continue;
                    checkedLines++;
                    string ex = label + ":" + totalLines + " " + (line.Length > 220 ? line.Substring(0, 220) + "..." : line);
                    SchemaEvent se;
                    if (!schema.TryGetValue(name, out se)) { AddIssue(issues, "unknown_event", name, "", ex); continue; }
                    if (!se.Observed && se.Fields.Count == 0) continue; // name known, fields not described yet
                    HashSet<string> present = new HashSet<string>();
                    for (int k = 0; k < keys.Count; k++) {
                        present.Add(keys[k]);
                        SchemaField f;
                        if (!se.Fields.TryGetValue(keys[k], out f)) continue; // extra field: informational only
                        int cls = Classify(vals[k]);
                        if (!Accepts(f.Type, cls)) AddIssue(issues, "bad_type", name, keys[k] + " expected=" + f.Type + " got=" + (cls == INT ? "int" : cls == FLOAT ? "float" : cls == HEX ? "hex" : "word"), ex + " [value=" + (vals[k].Length > 40 ? vals[k].Substring(0, 40) : vals[k]) + "]");
                    }
                    foreach (KeyValuePair<string, SchemaField> kv in se.Fields)
                        if (kv.Value.Required && !present.Contains(kv.Key)) AddIssue(issues, "missing_field", name, kv.Key, ex);
                }
            }
            return checkedLines;
        }
    }
}
'@
}
