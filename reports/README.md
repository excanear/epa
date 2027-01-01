# reports/

`report json` runs every module and writes two files to `output_dir` from `/etc/epa.conf` (default
`/var/reports/`) on the target:

- `epa-report-<UTC time>.json`
- `epa-report-<UTC time>.json.sha256`, to be checked with `sha256sum -c`

The checksum detects accidental changes. It does not prove who made the report: note the value shown
on screen separately if that matters.

## Format (version 1)

```
{
  "report":   { "format_version": 1, "epa_version": "...", "generated_at": "2026-07-28T19:42:00Z" },
  "hardware": { "cpu": {...}, "memory": {...}, "pci": {...}, "usb": {...}, "disk": {...} },
  "firmware": { "info": {...} },
  "system":   { "info": {...} }
}
```

Each module's object is what `<area> <module> --json` prints. A value, or a whole module, that could
not be read is `{"available": false, "reason": "..."}`. Times come from the machine's clock, which
may be wrong. New keys can appear at any time; `format_version` changes when existing ones do.
